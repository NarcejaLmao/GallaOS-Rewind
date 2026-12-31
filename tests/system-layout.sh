#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
[ -f "$ROOT/board/miniloong-pocket1/rootfs-overlay/init" ]
[ -f "$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/sbin/galla-suspend" ]
[ -f "$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/sbin/galla-performance" ]
[ -x "$ROOT/board/miniloong-pocket1/post-build.sh" ]
grep -q "#define INFO_SHOWN 7" "$ROOT/package/xenon-rewind/src/xenon-ui.c"
grep -q "const int pitch = 22" "$ROOT/package/xenon-rewind/src/xenon-ui.c"
grep -q "Keep every settings screen compact and consistent" "$ROOT/package/xenon-rewind/src/xenon-ui.c"
grep -q 'BR2_ROOTFS_POST_BUILD_SCRIPT=.*post-build.sh' "$ROOT/configs/gallaos_rewind_miniloong_defconfig"
grep -q 'galla-powerd' "$ROOT/board/miniloong-pocket1/rootfs-overlay/etc/inittab"
grep -q 'galla-displayd' "$ROOT/board/miniloong-pocket1/rootfs-overlay/etc/inittab"
grep -q 'volumed' "$ROOT/board/miniloong-pocket1/rootfs-overlay/etc/inittab"
! grep -q 'volumed.c\|splash.c\|/init' "$ROOT/package/xenon-rewind/xenon-rewind.mk"
! grep -q 'KEY_POWER: return A_POWER' "$ROOT/package/xenon-rewind/src/xenon-ui.c"
! grep -Eq '/sys/class/(leds|backlight)|scaling_governor' "$ROOT/package/xenon-rewind/src/xenon-ui.c"
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror "$ROOT/package/galla-power/src/galla-powerd.c" -o /tmp/galla-powerd-test
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror "$ROOT/package/galla-display/src/galla-displayd.c" -o /tmp/galla-displayd-test
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror "$ROOT/package/galla-audio/src/volumed.c" -o /tmp/galla-volumed-test
sh -n "$ROOT/board/miniloong-pocket1/rootfs-overlay/init"
sh -n "$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/sbin/galla-suspend"
sh -n "$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/sbin/galla-performance"
sh -n "$ROOT/board/miniloong-pocket1/post-build.sh"
# Verify the Buildroot hook applies executable mode in the staged target tree.
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/usr/sbin" "$T/usr/bin"
: >"$T/init"
for f in galla-suspend galla-performance galla-setdatetime; do : >"$T/usr/sbin/$f"; done
for f in rungame volume mkshare bootlog savelogs; do : >"$T/usr/bin/$f"; done
sh "$ROOT/board/miniloong-pocket1/post-build.sh" "$T"
[ -x "$T/init" ]
[ -x "$T/usr/sbin/galla-suspend" ]
[ -x "$T/usr/sbin/galla-performance" ]
[ -x "$T/usr/bin/rungame" ]
