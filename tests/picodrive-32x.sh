#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
PKG="$ROOT/package/emulators/libretro/libretro-picodrive"
UI="$ROOT/package/xenon-rewind/src/xenon-ui.c"
RUN="$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/bin/rungame"
DEF="$ROOT/configs/gallaos_rewind_miniloong_defconfig"

[ -f "$PKG/Config.in" ]
[ -f "$PKG/libretro-picodrive.mk" ]
grep -q 'libretro-picodrive/Config.in' "$ROOT/Config.in"
grep -q '^BR2_PACKAGE_LIBRETRO_PICODRIVE=y$' "$DEF"
grep -q 'picodrive_libretro.so' "$PKG/libretro-picodrive.mk"
grep -q 'use_sh2drc=0' "$PKG/libretro-picodrive.mk"
grep -q 'USE_LIBRETRO_VFS=0' "$PKG/libretro-picodrive.mk"
grep -q '{ "Sega32X"' "$UI"
grep -q '"32x"' "$UI"
grep -q '^Sega32X) sys=Sega32X core=picodrive ;;$' "$RUN"
sh -n "$RUN"
echo 'PicoDrive Sega 32X integration: OK'
