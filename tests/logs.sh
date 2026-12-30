#!/bin/sh
# Checks the logs that rungame and savelogs leave on SHARE.
set -e
cd "$(dirname "$0")"
bin=$PWD/../board/miniloong-pocket1/rootfs-overlay/usr/bin
T=$(mktemp -d)
mkdir "$T/bin" "$T/share" "$T/userdata"
printf '#!/bin/sh\n' >"$T/bin/sync"
printf '#!/bin/sh\necho kernel says hi\n' >"$T/bin/dmesg"
printf '#!/bin/sh\necho "out $*"; echo err >&2; exit 3\n' >"$T/bin/retroarch"
chmod +x "$T/bin/"*
export SHARE="$T/share" USERDATA="$T/userdata" MOUNTS="$T/mounts" GOV="$T/gov"
export RETROARCH="$T/bin/retroarch" SAVELOGS="$bin/savelogs" LAUNCHER_LOG="$T/xenon.log"
echo "x $SHARE exfat rw" >"$MOUNTS"; echo launcher >"$LAUNCHER_LOG"
# rungame only copies the default config when there is none
echo x >"$T/cfg"; mkdir "$USERDATA/retroarch"; cp "$T/cfg" "$USERDATA/retroarch/retroarch.cfg"
run() { s=0; PATH="$T/bin:$PATH" sh "$bin/rungame" "$1" || s=$?; [ "$s" = 3 ]; }

run "$T/Roms/GB/one.gb"
run "$T/Roms/NES/two.nes"
L=$SHARE/Logs
grep -q "gambatte .*one.gb" "$L/retroarch.prev.log"
grep -q "mesen .*two.nes" "$L/retroarch.log"
grep -q "^out " "$L/retroarch.log"; grep -q "^err" "$L/retroarch.log"
grep -q "exit status 3" "$L/retroarch.log"
grep -q launcher "$L/launcher.log"; grep -q "kernel says hi" "$L/kernel.log"

# SHARE not mounted: nothing is written under its mount point
rm -r "$L"; : >"$MOUNTS"; run "$T/Roms/GB/one.gb"
[ ! -e "$L" ]

# Virtual Boy gets its own settings file, with the stick as the right d-pad
export DEFAULTS="$bin/../../etc/retroarch.cfg"
run "$T/Roms/VB/three.vb"
vb=$USERDATA/retroarch/retroarch-vb.cfg
grep -q '^input_player1_analog_dpad_mode = "0"' "$vb"
grep -q '^input_player1_r_x_minus_axis = "-0"' "$vb"
grep -q '^input_player1_r_y_plus_axis = "+1"' "$vb"
! grep -q '^input_player1_l_[xy]_' "$vb"
cmp -s "$T/cfg" "$USERDATA/retroarch/retroarch.cfg"    # the shared one is untouched
run "$T/Roms/PSX/four.cue"
grep -q "pcsx_rearmed .*four.cue" /tmp/retroarch.log
grep -q '^input_player1_l2_btn = "6"' "$USERDATA/retroarch/retroarch-psx.cfg"
# Applications > RetroArch: its menu, with no core and no game
grep -q 'sort_savefiles_by_content_enable = "false"' /tmp/system.cfg
run --menu
echo "x $SHARE exfat rw" >"$MOUNTS"; run --menu
grep -q '^out .*--menu$' "$L/retroarch.log"; ! grep -q '^out .* -L ' "$L/retroarch.log"
grep -q "savefile_directory = \"$SHARE/Saves\"" /tmp/system.cfg
grep -q 'sort_savefiles_by_content_enable = "true"' /tmp/system.cfg
grep -q "rgui_browser_directory = \"$SHARE/Roms\"" /tmp/system.cfg
echo "logs ok"
