#!/bin/sh
# Render test for the launcher (needs gcc and the SDL2 development files).
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
gcc -std=gnu11 -O1 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function render.c \
	-o "$out/render" $(sdl2-config --cflags --libs) -lm
"$out/render" "$out/menu.ppm" "$out/confirm.ppm"
echo "screens written to $out"
# The boot logo must build without SDL.
gcc -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-unused-const-variable \
	-Wno-unused-variable ../package/xenon-rewind/src/splash.c -o "$out/splash"
