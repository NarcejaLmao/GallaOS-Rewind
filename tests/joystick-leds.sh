#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
UI="$ROOT/package/xenon-rewind/src/xenon-ui.c"
DAEMON="$ROOT/package/galla-display/src/galla-displayd.c"
# The settings UI and hardware daemon must share the exact same preference file.
grep -q 'led_file = "/userdata/leds"' "$UI"
grep -q '#define LED_CONFIG "/userdata/leds"' "$DAEMON"
# Failed sysfs writes must not be cached as successfully applied.
grep -q 'if (write_value(path, mode))' "$DAEMON"
grep -q 'if (applied) dim_sent = dim;' "$DAEMON"
# The daemon must enumerate available AWINIC devices for dimming.
grep -q 'strncmp(e->d_name, "awinic", 6)' "$DAEMON"
echo 'joystick LEDs: OK'
