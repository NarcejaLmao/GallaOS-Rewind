#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
UI="$ROOT/package/xenon-rewind/src/xenon-ui.c"
HELPER="$ROOT/board/miniloong-pocket1/rootfs-overlay/usr/sbin/galla-setdatetime"
[ -x "$HELPER" ]
sh -n "$HELPER"
grep -q 'setting_row(4, 6, "Date"' "$UI"
grep -q 'setting_row(5, 6, "Time"' "$UI"
grep -q 'adjust_system_clock(set_row, d)' "$UI"
grep -q 'galla-setdatetime' "$UI"
echo 'date/time settings: OK'
