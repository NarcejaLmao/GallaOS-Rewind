#!/bin/sh
# Render test for the launcher (needs gcc and the SDL2 development files).
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
gcc -std=gnu11 -O1 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function render.c \
	-o "$out/render" $(sdl2-config --cflags --libs) -lm
mkdir "$out/roms"
touch "$out/roms/Test Game (USA).nes" "$out/roms/another.NES" "$out/roms/._junk.nes" "$out/roms/notes.txt"
# not executable, like rungame in the repository
echo 'exit 0' > "$out/ok.sh"
echo 'exit 1' > "$out/fail.sh"
# stand-ins for a RetroArch that does not quit by itself
cp "$(command -v sleep)" "$out/fakearch"
echo "\"$out/fakearch\" 30" > "$out/hang.sh"
echo "trap '' TERM; \"$out/fakearch\" 30" > "$out/stuck.sh"
RUN_HANG="$out/hang.sh" RUN_STUCK="$out/stuck.sh" \
mkdir "$out/art"
STAMP="$out/splash.time" ART="$out/art" \
ROMS="$out/roms" RUN_OK="$out/ok.sh" RUN_FAIL="$out/fail.sh" "$out/render" "$out/menu.ppm" "$out/confirm.ppm" "$out/games.ppm"
echo "screens written to $out"
# The boot logo must build without SDL.
gcc -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-unused-const-variable \
	-Wno-unused-variable ../package/xenon-rewind/src/splash.c -o "$out/splash"
sh ./mkshare.sh
sh ./volume.sh
