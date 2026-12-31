#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
PKG="$ROOT/package/emulators/libretro/libretro-puae"
RUN="$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/bin/rungame"

grep -q 'libretro-puae/Config.in' "$ROOT/Config.in"
grep -q '^BR2_PACKAGE_LIBRETRO_PUAE=y$' "$ROOT/configs/gallaos_rewind_miniloong_defconfig"
grep -q '^LIBRETRO_PUAE_VERSION = [0-9a-f]\{40\}$' "$PKG/libretro-puae.mk"
grep -q 'puae_libretro.so' "$PKG/libretro-puae.mk"
grep -q '{ "Amiga"' "$ROOT/package/xenon-rewind/src/xenon-ui.c"
grep -q '^Amiga) sys=Amiga core=puae ;;$' "$RUN"
grep -q 'retroarch-amiga.cfg' "$RUN"
sh -n "$RUN"
echo 'PUAE Commodore Amiga integration: OK'
