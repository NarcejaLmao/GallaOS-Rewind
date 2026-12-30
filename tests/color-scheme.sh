#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
UI="$ROOT/package/xenon-rewind/src/xenon-ui.c"
grep -q '"Crimson", "Ocean", "Emerald", "Violet", "Amber", "Monochrome"' "$UI"
grep -q '#define COLOR_SCHEME_FILE "/userdata/color-scheme"' "$UI"
grep -q 'load_color_scheme();' "$UI"
grep -q 'save_color_scheme();' "$UI"
grep -q '"Color Scheme", SCHEME_NAME\[color_scheme\]' "$UI"
grep -q 'apply_color_scheme();' "$UI"
echo 'color scheme settings: OK'
