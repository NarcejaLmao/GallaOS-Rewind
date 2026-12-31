#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
PKG="$ROOT/package/emulators/libretro/libretro-bluemsx"
UI="$ROOT/package/xenon-rewind/src/xenon-ui.c"
RUN="$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/bin/rungame"
DEF="$ROOT/configs/gallaos_rewind_miniloong_defconfig"

[ -f "$PKG/Config.in" ]
[ -f "$PKG/libretro-bluemsx.mk" ]
grep -q 'libretro-bluemsx/Config.in' "$ROOT/Config.in"
grep -q '^BR2_PACKAGE_LIBRETRO_BLUEMSX=y$' "$DEF"
grep -q 'bluemsx_libretro.so' "$PKG/libretro-bluemsx.mk"
grep -q '\$(INSTALL) -d \$(TARGET_DIR)/usr/lib/libretro' "$PKG/libretro-bluemsx.mk"
grep -q '^LIBRETRO_BLUEMSX_VERSION = [0-9a-f]\{40\}$' "$PKG/libretro-bluemsx.mk"
! grep -q '^LIBRETRO_BLUEMSX_VERSION = master$' "$PKG/libretro-bluemsx.mk"
grep -q 'Makefile.libretro' "$PKG/libretro-bluemsx.mk"
grep -q 'system/bluemsx/Machines' "$PKG/libretro-bluemsx.mk"
grep -q 'system/bluemsx/Databases' "$PKG/libretro-bluemsx.mk"
grep -q '{ "MSX"' "$UI"
for extension in rom ri mx1 mx2 dsk cas m3u; do
	grep -q "\\\"$extension\\\"" "$UI"
done
grep -q '^MSX) sys=MSX core=bluemsx ;;$' "$RUN"
grep -q 'Machines Databases' "$RUN"
grep -q '{ "MSX2"' "$UI"
grep -q '^MSX2) sys=MSX2 core=bluemsx ;;$' "$RUN"
grep -q 'bluemsx_msxtype = "MSX2"' "$RUN"
sh -n "$RUN"
echo 'blueMSX Microsoft MSX integration: OK'
