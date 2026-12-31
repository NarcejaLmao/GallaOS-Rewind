#!/bin/sh
# Render test for the launcher (needs gcc and the SDL2 development files).
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
gcc -std=gnu11 -O1 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function render.c \
	-o "$out/render" $(sdl2-config --cflags --libs) -lm
mkdir -p "$out/roms/NES" "$out/roms/GB" "$out/roms/GBC" "$out/roms/GBA" "$out/roms/SNES" "$out/roms/MegaDrive" "$out/roms/SegaCD" "$out/roms/MasterSystem" "$out/roms/GameGear" "$out/roms/SG1000" "$out/roms/PICO" "$out/roms/VB" "$out/roms/PSX" "$out/roms/ColecoVision" "$out/roms/NeoGeo" "$out/roms/Arcade"
touch "$out/roms/NES/Test Game (USA).nes" "$out/roms/NES/another.NES" "$out/roms/NES/._junk.nes" "$out/roms/NES/notes.txt"
touch "$out/roms/GB/Mono.gb" "$out/roms/GB/Dual.GBC" "$out/roms/GB/wrong.nes" "$out/roms/GBC/Color.gbc" "$out/roms/GBA/Advance.gba" "$out/roms/GBA/wrong.gb" "$out/roms/SNES/Super.sfc" "$out/roms/SNES/wrong.nes" "$out/roms/VB/Red.vb" "$out/roms/VB/wrong.gba" "$out/roms/PSX/Disc.cue" "$out/roms/PSX/Disc.bin" "$out/roms/MegaDrive/Sonic.md" "$out/roms/SegaCD/Sonic.cue" "$out/roms/MasterSystem/Alex.sms" "$out/roms/GameGear/Sonic.gg" "$out/roms/SG1000/Game.sg" "$out/roms/PICO/Story.68k" "$out/roms/ColecoVision/Game.col" "$out/roms/NeoGeo/mslug.zip" "$out/roms/NeoGeo/neogeo.zip" "$out/roms/Arcade/sf2.zip" "$out/roms/Arcade/neogeo.zip" "$out/roms/Arcade/pgm.zip"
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
# Trace each child test as well; otherwise `bash -x run.sh` only shows the
# child script invocation and hides the assertion/compile command that failed.
run_test() {
	test_name=$1
	test_script=$2
	echo "=== Running ${test_name} ==="
	if sh -x "$test_script"; then
		echo "=== PASS: ${test_name} ==="
	else
		status=$?
		echo "=== FAIL: ${test_name} (exit ${status}) ===" >&2
		exit "$status"
	fi
}

run_test "mkshare" "./mkshare.sh"
run_test "mountcard" "./mountcard.sh"
run_test "volume" "./volume.sh"
run_test "volumed" "./volumed.sh"
run_test "bootlog" "./bootlog.sh"
run_test "logs" "./logs.sh"
run_test "system-layout" "./system-layout.sh"
run_test "genesis-plus-gx" "./genesis-plus-gx.sh"
run_test "picodrive-32x" "./picodrive-32x.sh"
run_test "bluemsx-msx" "./bluemsx-msx.sh"
run_test "fbneo" "./fbneo.sh"
run_test "vice-c64" "./vice-c64.sh"
run_test "puae-amiga" "./puae-amiga.sh"
run_test "power-timeouts" "./power-timeouts.sh"
run_test "date-time" "./date-time.sh"
run_test "joystick-leds" "./joystick-leds.sh"
run_test "power-efficiency" "./power-efficiency.sh"
run_test "display-present" "./display-present.sh"
run_test "color-scheme" "./color-scheme.sh"
