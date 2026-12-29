#!/bin/sh
# Feeds recorded button events to volumed and checks what it runs.
set -e
cd "$(dirname "$0")"
T=$(mktemp -d)
export T
${CC:-cc} -Wall -Wextra -Werror -D_GNU_SOURCE ../package/xenon-rewind/src/volumed.c -o "$T/volumed"
cat >"$T/events.c" <<'C'
#include <linux/input.h>
#include <stdio.h>
int main(void)
{
	/* side up, held; side down; d-pad alone; Menu + d-pad; d-pad after release */
	int k[][2] = { {KEY_VOLUMEUP,1}, {KEY_VOLUMEUP,2}, {KEY_VOLUMEUP,0},
		{KEY_VOLUMEDOWN,1}, {BTN_DPAD_UP,1}, {BTN_MODE,1}, {BTN_DPAD_UP,1},
		{BTN_DPAD_DOWN,1}, {BTN_MODE,0}, {BTN_DPAD_DOWN,1} };
	for (unsigned i = 0; i < sizeof(k) / sizeof(*k); i++) {
		struct input_event e = { .type = EV_KEY, .code = k[i][0], .value = k[i][1] };
		fwrite(&e, sizeof(e), 1, stdout);
	}
	return 0;
}
C
${CC:-cc} "$T/events.c" -o "$T/events"
"$T/events" >"$T/in"
printf 'echo "$1" >>"$T/ran"\n' >"$T/cmd"
VOLUME_CMD="sh $T/cmd" "$T/volumed" "$T/in" 2>/dev/null
[ "$(tr '\n' ' ' <"$T/ran")" = "up up down up down " ] || { echo "volumed ran: $(cat "$T/ran")"; exit 1; }
rm -rf "$T"
echo "volumed ok"
