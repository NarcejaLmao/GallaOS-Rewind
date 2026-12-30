#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
[ -f "$ROOT/board/miniloong-pocket1/rootfs-overlay/init" ]
[ -x "$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/sbin/galla-suspend" ]
[ -x "$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/sbin/galla-performance" ]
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
