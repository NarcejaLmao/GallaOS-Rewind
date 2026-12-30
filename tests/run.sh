#!/bin/sh
# Render test for the launcher (needs gcc and the SDL2 development files).
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
gcc -std=gnu11 -O1 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function render.c \
	-o "$out/render" $(sdl2-config --cflags --libs) -lm
mkdir -p "$out/roms/NES" "$out/roms/GB" "$out/roms/GBC" "$out/roms/GBA" "$out/roms/SNES" "$out/roms/MegaDrive" "$out/roms/SegaCD" "$out/roms/MasterSystem" "$out/roms/GameGear" "$out/roms/SG1000" "$out/roms/PICO" "$out/roms/VB" "$out/roms/PSX"
touch "$out/roms/NES/Test Game (USA).nes" "$out/roms/NES/another.NES" "$out/roms/NES/._junk.nes" "$out/roms/NES/notes.txt"
touch "$out/roms/GB/Mono.gb" "$out/roms/GB/Dual.GBC" "$out/roms/GB/wrong.nes" "$out/roms/GBC/Color.gbc" "$out/roms/GBA/Advance.gba" "$out/roms/GBA/wrong.gb" "$out/roms/SNES/Super.sfc" "$out/roms/SNES/wrong.nes" "$out/roms/VB/Red.vb" "$out/roms/VB/wrong.gba" "$out/roms/PSX/Disc.cue" "$out/roms/PSX/Disc.bin" "$out/roms/MegaDrive/Sonic.md" "$out/roms/SegaCD/Sonic.cue" "$out/roms/MasterSystem/Alex.sms" "$out/roms/GameGear/Sonic.gg" "$out/roms/SG1000/Game.sg" "$out/roms/PICO/Story.68k"
# not executable, like rungame in the repository
echo 'exit 0' > "$out/ok.sh"
echo 'exit 1' > "$out/fail.sh"
# stand-ins for a RetroArch that does not quit by itself
cp "$(command -v sleep)" "$out/fakearch"
echo "\"$out/fakearch\" 30" > "$out/hang.sh"
echo "trap '' TERM; \"$out/fakearch\" 30" > "$out/stuck.sh"
mkdir -p "$out/art/NES"
RUN_HANG="$out/hang.sh" RUN_STUCK="$out/stuck.sh" \
STAMP="$out/splash.time" ART="$out/art" \
ROMS="$out/roms" RUN_OK="$out/ok.sh" RUN_FAIL="$out/fail.sh" "$out/render" "$out/menu.ppm" "$out/confirm.ppm" "$out/games.ppm"
echo "screens written to $out"
# The boot logo must build without SDL.
gcc -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-unused-const-variable \
	-Wno-unused-variable ../package/galla-display/src/splash.c -o "$out/splash"
sh ./mkshare.sh
sh ./volume.sh
sh ./volumed.sh
sh ./bootlog.sh
sh ./logs.sh

sh ./system-layout.sh
sh ./genesis-plus-gx.sh
sh ./power-timeouts.sh
sh ./date-time.sh

sh ./power-efficiency.sh
