#!/bin/sh
set -eu
cd "$(dirname "$0")"
out=$(mktemp)
trap 'rm -f "$out"' EXIT
gcc -std=gnu11 -Wall -Wextra -Werror ../package/xenon-rewind/src/galla-powerd.c -o "$out"
grep -q 'galla-powerd' ../board/miniloong-pocket1/rootfs-overlay/etc/inittab
grep -q 'KEY_POWER: return A_NONE' ../package/xenon-rewind/src/xenon-ui.c
grep -q 'galla-powerd.c' ../package/xenon-rewind/xenon-rewind.mk
echo 'powerd ok'
