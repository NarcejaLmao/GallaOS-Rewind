#!/bin/sh
# Ensures mountcard selects the GallaOS card by disk ID, not the first MMC disk.
set -eu
cd "$(dirname "$0")"
script=$PWD/../board/miniloong-pocket1/rootfs-overlay/usr/bin/mountcard
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/dev" "$T/bin" "$T/mnt"
# Regular files stand in for device nodes in this host-side test.
touch "$T/dev/mmcblk0" "$T/dev/mmcblk1" "$T/dev/mmcblk10" "$T/dev/mmcblk100"
cat >"$T/bin/sfdisk" <<'MOCK'
#!/bin/sh
case "$2" in
  *mmcblk0) echo 0x11111111 ;;
  *mmcblk100) echo 0x52455744 ;;
  *mmcblk1) echo 0x22222222 ;;
esac
MOCK
cat >"$T/bin/mount" <<'MOCK'
#!/bin/sh
echo "$5" >>"$MOUNT_LOG"
# Only the intended card has the GallaOS DTB.
[ "${5##*/}" = mmcblk100p1 ] && touch "$6/rk3566-miniloong.dtb"
exit 0
MOCK
cat >"$T/bin/umount" <<'MOCK'
#!/bin/sh
rm -f "$1/rk3566-miniloong.dtb"
MOCK
cat >"$T/bin/sleep" <<'MOCK'
#!/bin/sh
exit 0
MOCK
chmod +x "$T/bin/"*
export DEV="$T/dev" MNT="$T/mnt" MOUNT_LOG="$T/mounts" ALLOW_REGULAR_DEVICES=1
PATH="$T/bin:$PATH" DEV="$T/dev" MNT="$T/mnt" MOUNT_LOG="$T/mounts" ALLOW_REGULAR_DEVICES=1 sh "$script"
[ "$(cat "$MOUNT_LOG")" = "$DEV/mmcblk100p1" ]
[ -d "$MNT/games" ]
echo "mountcard disk selection ok"
