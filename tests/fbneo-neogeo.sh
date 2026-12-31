#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
PKG="$ROOT/package/emulators/libretro/libretro-fbneo-neogeo"
RUN="$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/bin/rungame"

grep -q 'libretro-fbneo-neogeo/Config.in' "$ROOT/Config.in"
grep -q '^BR2_PACKAGE_LIBRETRO_FBNEO_NEOGEO=y$' "$ROOT/configs/gallaos_rewind_miniloong_defconfig"
grep -q '^LIBRETRO_FBNEO_NEOGEO_VERSION = [0-9a-f]\{40\}$' "$PKG/libretro-fbneo-neogeo.mk"
grep -q 'generate-files' "$PKG/libretro-fbneo-neogeo.mk"
grep -q '{ "NeoGeo"' "$ROOT/package/xenon-rewind/src/xenon-ui.c"
grep -q '^NeoGeo) sys=NeoGeo core=fbneo_neogeo ;;$' "$RUN"
sh -n "$RUN"
echo 'FBNeo Neo Geo integration: OK'
