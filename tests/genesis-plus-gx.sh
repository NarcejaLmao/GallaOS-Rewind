#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
PKG="$ROOT/package/emulators/libretro/libretro-genesis-plus-gx"
UI="$ROOT/package/xenon-rewind/src/xenon-ui.c"
RUN="$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/bin/rungame"

[ -f "$PKG/Config.in" ]
[ -f "$PKG/libretro-genesis-plus-gx.mk" ]
grep -q 'libretro-genesis-plus-gx/Config.in' "$ROOT/Config.in"
grep -q '^BR2_PACKAGE_LIBRETRO_GENESIS_PLUS_GX=y$' "$ROOT/configs/gallaos_rewind_miniloong_defconfig"
grep -q 'genesis_plus_gx_libretro.so' "$PKG/libretro-genesis-plus-gx.mk"

# All Genesis Plus GX-supported content families have a launcher system and
# are routed to the same installed core. Mark III is grouped with Master System.
for system in MegaDrive SegaCD MasterSystem GameGear SG1000 PICO; do
	grep -q "{ \"$system\"" "$UI"
	grep -q "^$system) sys=$system core=genesis_plus_gx ;;$" "$RUN"
done
for extension in mdx sms gg sg 68k; do
	grep -q "\"$extension\"" "$UI"
done
for extension in cue chd iso m3u; do
	grep -q "\"$extension\"" "$UI"
done
sh -n "$RUN"
