#!/bin/sh
# Runs the volume script with a pretend sound card and mixer.
set -e
cd "$(dirname "$0")"
script=$PWD/../board/miniloong-pocket1/rootfs-overlay/usr/bin/volume
T=$(mktemp -d)
export T VOLUME_FILE="$T/volume" CARDS="$T/cards"
echo ' 1 [rk817ext       ]: simple-card' > "$CARDS"
printf '#!/bin/sh\ncase "$*" in *sset*) echo "$*" >"$T/mixer" ;; esac\n' > "$T/amixer"
chmod +x "$T/amixer"
check() {
	PATH="$T:$PATH" sh "$script" "$1"
	grep -q "c 1 sset Master $2% unmute" "$T/mixer" || { echo "volume $1: $(cat "$T/mixer")"; exit 1; }
}
check apply 70; [ ! -e "$VOLUME_FILE" ]
check up 80; check up 90; check up 100; check up 100
check apply 100
echo 5 > "$VOLUME_FILE"; check down 0; check down 0
echo junk > "$VOLUME_FILE"; check apply 70
echo "volume ok"
