#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
PKG="$ROOT/package/emulators/libretro/libretro-fbneo"
RUN="$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/bin/rungame"

grep -q 'libretro-fbneo/Config.in' "$ROOT/Config.in"
grep -q '^BR2_PACKAGE_LIBRETRO_FBNEO=y$' "$ROOT/configs/gallaos_rewind_miniloong_defconfig"
grep -q '^LIBRETRO_FBNEO_VERSION = [0-9a-f]\{40\}$' "$PKG/libretro-fbneo.mk"
grep -q 'fbneo_libretro.so' "$PKG/libretro-fbneo.mk"
for sys in Arcade NeoGeo; do
	grep -q "{ \"$sys\"" "$ROOT/package/xenon-rewind/src/xenon-ui.c"
	grep -q "^$sys) sys=$sys core=fbneo ;;$" "$RUN"
done
sh -n "$RUN"
echo 'FBNeo Arcade and Neo Geo integration: OK'
