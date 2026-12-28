#!/bin/sh
# Checks where bootlog writes, with and without SHARE mounted.
set -e
cd "$(dirname "$0")"
script=$PWD/../board/miniloong-pocket1/rootfs-overlay/usr/bin/bootlog
T=$(mktemp -d)
export SHARE="$T/share" BOOT="$T/boot" DEV="$T/dev" MOUNTS="$T/mounts"
mkdir "$T/bin" "$SHARE" "$BOOT" "$DEV"
touch "$DEV/mmcblk0p1" "$BOOT/rk3566-miniloong.dtb"
for c in mount umount sync sleep sfdisk blkid dmesg ps; do
	printf '#!/bin/sh\n' >"$T/bin/$c"; chmod +x "$T/bin/$c"
done
run() { PATH="$T/bin:$PATH" sh "$script"; }

# no SHARE: fall back to GALLA
: >"$MOUNTS"; run
grep -q "after 15 s" "$BOOT/boot.log"; [ ! -e "$SHARE/Logs" ]

# SHARE mounted: the log goes there and the old one is moved off GALLA
echo old >"$BOOT/boot.log"; echo "x $SHARE exfat rw" >"$MOUNTS"; run
grep -q "after 15 s" "$SHARE/Logs/boot.log"
[ "$(cat "$SHARE/Logs/boot-galla.log")" = old ]; [ ! -e "$BOOT/boot.log" ]
echo "bootlog ok"
