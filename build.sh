#!/usr/bin/env bash
# Build the flashable GallaOS-Rewind image for the MiniLoong Pocket 1.
#
#   ./build.sh                 build output/images/gallaos-rewind-pocket1.img
#   ./build.sh <make target>   run a Buildroot target (menuconfig, clean, ...)
#
# Environment:
#   BUILDROOT_DIR  Buildroot tree to use (default: ./.buildroot, cloned if missing)
#   BR2_DL_DIR     download cache (default: ./dl)
#   BR2_CCACHE_DIR compiler cache (default: ./.ccache)
#   GALLAOS_VERSION version shown under Settings > Information (default: dev)
set -euo pipefail

BUILDROOT_VERSION=2026.08.3
DEFCONFIG=gallaos_rewind_miniloong_defconfig

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
BUILDROOT_DIR=${BUILDROOT_DIR:-$ROOT/.buildroot}
OUTPUT=$ROOT/output
IMAGE=$OUTPUT/images/gallaos-rewind-pocket1.img
export BR2_DL_DIR=${BR2_DL_DIR:-$ROOT/dl}
export BR2_CCACHE_DIR=${BR2_CCACHE_DIR:-$ROOT/.ccache}

die() { echo "build.sh: $*" >&2; exit 1; }

export GALLAOS_VERSION=${GALLAOS_VERSION:-dev}
case $GALLAOS_VERSION in *[!A-Za-z0-9._-]*) die "bad GALLAOS_VERSION: $GALLAOS_VERSION" ;; esac

# A new random ID for every run, to tell builds of the same version apart
id=$(head -c 256 /dev/urandom | LC_ALL=C tr -dc a-z0-9)
export GALLAOS_BUILD_ID=${id:0:8}

[ "$(uname -sm)" = "Linux x86_64" ] || die "needs Linux x86-64"
case $ROOT in *[[:space:]]*) die "Buildroot cannot build in a path with spaces: $ROOT" ;; esac

missing=()
for tool in which sed make gcc g++ bash patch gzip bzip2 perl tar cpio unzip rsync \
	file bc find awk diff ld wget git sha256sum; do
	command -v "$tool" >/dev/null || missing+=("$tool")
done
[ ${#missing[@]} -eq 0 ] || die "missing tools: ${missing[*]}"

if [ ! -f "$BUILDROOT_DIR/Makefile" ]; then
	git clone --depth 1 -b "$BUILDROOT_VERSION" \
		https://github.com/buildroot/buildroot "$BUILDROOT_DIR"
fi

br() { make -C "$BUILDROOT_DIR" BR2_EXTERNAL="$ROOT" O="$OUTPUT" "$@"; }

if [ $# -gt 0 ]; then
	[ -f "$OUTPUT/.config" ] || br "$DEFCONFIG"
	br "$@"
	exit
fi

br "$DEFCONFIG"

# Buildroot does not notice edits to files in this repository, so redo the
# parts that come from here. Both are no-ops on a first build.
# nor that an option was added to a package it has already built
if compgen -G "$OUTPUT/build/util-linux-*/.stamp_built" >/dev/null &&
	[ ! -e "$OUTPUT/target/usr/sbin/partx" ] && [ ! -e "$OUTPUT/target/usr/bin/partx" ]; then
	br util-linux-dirclean
fi
if compgen -G "$OUTPUT/build/libretro-vice-*/.stamp_built" >/dev/null &&
	[ ! -e "$OUTPUT/target/usr/lib/libretro/vice_x128_libretro.so" ]; then
	br libretro-vice-dirclean
fi
if compgen -G "$OUTPUT/build/xenon-rewind-*" >/dev/null; then
	br xenon-rewind-dirclean
fi
if compgen -G "$OUTPUT/build/aurknix-boot-*/.stamp_images_installed" >/dev/null; then
	br aurknix-boot-reinstall
fi

if compgen -G "$OUTPUT/build/retroarch-*/.stamp_built" >/dev/null; then
	cp "$ROOT/package/emulators/standalone/retroarch/galla_gfx.c" "$OUTPUT"/build/retroarch-*/gfx/drivers/
	br retroarch-rebuild
fi

br

[ -f "$IMAGE" ] || die "build finished but $IMAGE is missing"
gzip -9 -n -c "$IMAGE" > "$IMAGE.gz"
(cd "$OUTPUT/images" && sha256sum "${IMAGE##*/}" "${IMAGE##*/}.gz" > "${IMAGE##*/}.sha256")

echo
echo "Build ID:        $GALLAOS_BUILD_ID"
echo "Flashable image: $IMAGE"
echo "Compressed:      $IMAGE.gz"
