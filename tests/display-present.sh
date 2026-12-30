#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
FB="$ROOT/package/xenon-rewind/src/xenon-fb.h"
UI="$ROOT/package/xenon-rewind/src/xenon-ui.c"
grep -q 'v.yres_virtual >= v.yres \* 2' "$FB"
grep -q 'FBIOPAN_DISPLAY' "$UI"
grep -q 'FB_ACTIVATE_VBL' "$UI"
grep -q 'FBIO_WAITFORVSYNC' "$UI"
echo 'display presentation: OK'
