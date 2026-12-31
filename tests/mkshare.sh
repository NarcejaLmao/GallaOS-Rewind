#!/bin/sh
# Runs mkshare against a pretend card. Filesystems are recorded by start sector,
# so they outlive the partition table, as on a real card.
set -e
cd "$(dirname "$0")"
script=$PWD/../board/miniloong-pocket1/rootfs-overlay/usr/bin/mkshare
T=$(mktemp -d)
export T SYS="$T/sys" DEV="$T/dev" MNT="$T/mnt" USERDATA="$T/userdata" TMPB="$T/boot" LOG="$T/mkshare.log"
mkdir "$T/bin"
stub() { { echo '#!/bin/sh'; cat; } > "$T/bin/$1"; chmod +x "$T/bin/$1"; }
# Like the real card, which the system is running from: sfdisk refuses to touch
# it without --no-reread, and a new partition only shows up once partx adds it.
stub sfdisk <<'X'
case " $* " in
*" --disk-id "*) echo 0x52455744 ;;
*" --append "*)
	case " $* " in *" --no-reread "*) ;; *) echo "This disk is currently in use" >&2; exit 1 ;; esac
	cat >"$T/pending" ;;
esac
X
stub partx <<'X'
[ -f "$T/pending" ] || exit 1
read -r line <"$T/pending"
n=3
start=$(echo "$line" | sed 's/start=\([0-9]*\).*/\1/')
size=$(echo "$line" | sed -n 's/.*size=\([0-9]*\).*/\1/p')
mkdir "$SYS/mmcblk0p$n"; touch "$DEV/mmcblk0p$n"
echo "$start" > "$SYS/mmcblk0p$n/start"; echo "${size:-9000000}" > "$SYS/mmcblk0p$n/size"
rm "$T/pending"
X
stub blkid <<'X'
all=$*
off=
while [ $# -gt 1 ]; do [ "$1" = -O ] && off=$2; shift; done
if [ -n "$off" ]; then start=$((off / 512)); else start=$(cat "$SYS/${1##*/}/start"); fi
if [ -n "$off" ]; then
	[ -f "$T/fs.$start" ] || exit 2
	cat "$T/fs.$start"
	exit 0
fi
# like the real one on a partition: table details and success even when blank
case $all in *value*) [ ! -f "$T/fs.$start" ] || cat "$T/fs.$start" ;;
*) echo PART_ENTRY_TYPE=0x83
   [ ! -f "$T/fs.$start" ] || echo "TYPE=$(cat "$T/fs.$start")" ;;
esac
X
for fs in exfat; do
	stub mkfs.$fs <<X
for last; do :; done
echo $fs > "\$T/fs.\$(cat "\$SYS/\${last##*/}/start")"
echo $fs >> "\$T/formatted"
X
done
stub mount <<'X'
case "$*" in *vfat*) [ -e "$T/marker" ] && touch "$TMPB/format-userdata.txt" ;; esac
echo "$*" >> "$T/mounts"
X
stub umount <<'X'
rm -f "$TMPB"/*
X
stub wipefs <<'X'
for a; do last=$a; done
rm -f "$T/fs.$(cat "$SYS/${last##*/}/start")"
X
for c in splash sync fsck.exfat sleep; do echo : | stub $c; done

# a freshly flashed card: only the boot and system partitions are in the table
flash() {
	rm -rf "$SYS" "$DEV" "$T/mounts" "$T/formatted"
	mkdir -p "$SYS/mmcblk0p1" "$SYS/mmcblk0p2" "$DEV"
	touch "$DEV/mmcblk0" "$DEV/mmcblk0p1" "$DEV/mmcblk0p2" "$T/formatted"
	echo 32768 > "$SYS/mmcblk0p1/start"; echo 262144 > "$SYS/mmcblk0p1/size"
	echo 294912 > "$SYS/mmcblk0p2/start"; echo 1048576 > "$SYS/mmcblk0p2/size"
}
run() { PATH="$T/bin:$PATH" sh "$script" >"$T/log"; }
formatted() { [ "$(tr '\n' ' ' < "$T/formatted")" = "$1" ] || { echo "formatted: $(cat "$T/formatted")"; exit 1; }; }
share=1343488        # end of the 512 MiB system partition
old=2392064          # where an earlier layout had SHARE
start() { cat "$SYS/mmcblk0p3/start"; }

flash; run; formatted "exfat "
[ "$(start)" = $share ] && [ "$(cat "$T/fs.$share")" = exfat ]
grep -q "bind $MNT/Galla $USERDATA" "$T/mounts"
[ -d "$MNT/Galla" ]
for sys in NES GB GBC GBA SNES MegaDrive Sega32X SegaCD MasterSystem GameGear SG1000 PICO C64 C128 Amiga MSX MSX2 ColecoVision Arcade NeoGeo VB PSX; do
	[ -d "$MNT/Roms/$sys" ]
	[ -d "$MNT/Artwork/$sys" ]
	[ -d "$MNT/Saves/$sys" ]
	[ -d "$MNT/States/$sys" ]
done
: > "$T/formatted"; run; formatted ""            # second boot
flash; run; formatted ""                         # reflash keeps it

# a card from an earlier layout keeps its games where they are
rm "$T"/fs.*; echo exfat > "$T/fs.$old"
flash; run; formatted ""; [ "$(start)" = $old ]
# ... unless there is also a SHARE at the new place, which wins
echo exfat > "$T/fs.$share"; flash; run; [ "$(start)" = $share ]

# leftovers from another use of the card: kept until the user asks
rm "$T"/fs.*; echo junk > "$T/fs.$share"
flash; run; formatted ""; [ "$(cat "$T/fs.$share")" = junk ]
touch "$T/marker"; run; [ "$(cat "$T/fs.$share")" = exfat ]
: > "$T/formatted"; run; formatted ""
echo "mkshare ok"
