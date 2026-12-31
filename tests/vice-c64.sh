#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
PKG="$ROOT/package/emulators/libretro/libretro-vice"
RUN="$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/bin/rungame"

grep -q 'libretro-vice/Config.in' "$ROOT/Config.in"
grep -q '^BR2_PACKAGE_LIBRETRO_VICE=y$' "$ROOT/configs/gallaos_rewind_miniloong_defconfig"
grep -q '^LIBRETRO_VICE_VERSION = [0-9a-f]\{40\}$' "$PKG/libretro-vice.mk"
grep -q 'EMUTYPE=x64' "$PKG/libretro-vice.mk"
grep -q 'vice_x64_libretro.so' "$PKG/libretro-vice.mk"
grep -q '{ "C64"' "$ROOT/package/xenon-rewind/src/xenon-ui.c"
grep -q '^C64) sys=C64 core=vice_x64 ;;$' "$RUN"
sh -n "$RUN"
echo 'VICE Commodore 64 integration: OK'
