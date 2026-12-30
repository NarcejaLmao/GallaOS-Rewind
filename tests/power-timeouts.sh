#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
# The system daemon must build cleanly without any SDL/frontend dependency.
gcc -std=gnu11 -Wall -Wextra -Werror package/galla-power/src/galla-powerd.c -o "$out/galla-powerd"
# UI owns only the settings controls; the system daemon consumes the same file.
grep -q 'Display idle dim' package/xenon-rewind/src/xenon-ui.c
grep -q 'Auto suspend' package/xenon-rewind/src/xenon-ui.c
grep -q 'POWER_SETTINGS_FILE "/userdata/power-settings"' package/xenon-rewind/src/xenon-ui.c
grep -q '#define SETTINGS    "/userdata/power-settings"' package/galla-power/src/galla-powerd.c
grep -q 'suspend_seconds > 0 && idle >= suspend_seconds' package/galla-power/src/galla-powerd.c
grep -q 'dim_seconds > 0 && idle >= dim_seconds' package/galla-power/src/galla-powerd.c
! grep -q 'DIM_MS\|OFF_MS\|pressed' package/xenon-rewind/src/xenon-ui.c
echo 'power timeout tests passed'
