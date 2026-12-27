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
stub sfdisk <<'X'
case $1 in
--disk-id) echo 0x52455744 ;;
--delete) rm -r "$SYS/mmcblk0p$3" "$DEV/mmcblk0p$3" ;;
--append)
	read -r line
	n=2; [ -e "$SYS/mmcblk0p2" ] && n=3
	start=$(echo "$line" | sed 's/start=\([0-9]*\).*/\1/')
	size=$(echo "$line" | sed -n 's/.*size=\([0-9]*\).*/\1/p')
	mkdir "$SYS/mmcblk0p$n"; touch "$DEV/mmcblk0p$n"
	echo "$start" > "$SYS/mmcblk0p$n/start"; echo "${size:-9000000}" > "$SYS/mmcblk0p$n/size" ;;
esac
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
for fs in ext4 exfat; do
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
for c in splash sync e2fsck sleep; do echo : | stub $c; done

# a freshly flashed card: only the boot partition is in the table
flash() {
	rm -rf "$SYS" "$DEV" "$T/mounts" "$T/formatted"
	mkdir -p "$SYS/mmcblk0p1" "$DEV"
	touch "$DEV/mmcblk0" "$DEV/mmcblk0p1" "$T/formatted"
	echo 32768 > "$SYS/mmcblk0p1/start"; echo 262144 > "$SYS/mmcblk0p1/size"
}
run() { PATH="$T/bin:$PATH" sh "$script" >"$T/log"; }
formatted() { [ "$(tr '\n' ' ' < "$T/formatted")" = "$1" ] || { echo "formatted: $(cat "$T/formatted")"; exit 1; }; }
data=294912          # end of the boot partition
share=2392064        # 1 GiB later

flash; run; formatted "ext4 exfat "
[ "$(cat "$T/fs.$data")" = ext4 ] && [ "$(cat "$T/fs.$share")" = exfat ]
: > "$T/formatted"; run; formatted ""            # second boot
flash; run; formatted ""                         # reflash keeps both

# a card from an earlier build is left alone
rm "$T"/fs.*; echo exfat > "$T/fs.$data"
flash; run; formatted ""
[ ! -e "$SYS/mmcblk0p3" ]; grep -q "bind $MNT $USERDATA" "$T/mounts"
run; formatted ""

# ... until the user asks for it to be erased
touch "$T/marker"; run; formatted "ext4 exfat "
[ -e "$SYS/mmcblk0p3" ]; [ "$(cat "$T/fs.$data")" = ext4 ]
: > "$T/formatted"; run; formatted ""            # a leftover request erases nothing
# leftovers from another use of the card: kept until the user asks
for at in $data $share; do
	rm -f "$T"/fs.* "$T/marker"; echo junk > "$T/fs.$at"
	flash; run
	[ -e "$SYS/mmcblk0p3" ]; [ "$(cat "$T/fs.$at")" = junk ]
	touch "$T/marker"; run
	[ "$(cat "$T/fs.$data")" = ext4 ]; [ "$(cat "$T/fs.$share")" = exfat ]
	: > "$T/formatted"; run; formatted ""
done
echo "mkshare ok"
