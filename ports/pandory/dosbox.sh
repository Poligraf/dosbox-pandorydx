#!/bin/sh
# DOSBox launcher for Pandory DX. Lives in <card>/roms_pandory/scripts/; DOSBox is in <card>/pandory/dosbox/.
# Games go in <card>/pandory/dosbox/games/<name>/ and are picked from a list on screen.
BIN_NAME="dosbox"
GAME_DIR=""
for DIR in \
    "/media/usb0/pandory/dosbox" \
    "/media/sdcard/pandory/dosbox" \
    "/mnt/sdcard/pandory/dosbox" \
    "/media/mmcblk1p1/pandory/dosbox"
do
    if [ -x "${DIR}/${BIN_NAME}" ]; then GAME_DIR="$DIR"; break; fi
done
if [ -z "$GAME_DIR" ]; then echo "ERROR: Could not find ${BIN_NAME}" >&2; exit 1; fi
cd "$GAME_DIR" || exit 1
mkdir -p "$GAME_DIR/games"
for GOV in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do
    echo performance > "$GOV" 2>/dev/null
done
# Test build: a log with a speed line every 5 seconds. An empty file named nolog in the game folder stops it.
LOG="${GAME_DIR}/dosbox.log"
[ -e "${GAME_DIR}/nolog" ] && LOG=/dev/null
echo "governor: $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null)" > "$LOG"
echo "stack limit: $(ulimit -s), $(grep -E 'MemFree' /proc/meminfo 2>/dev/null | head -1)" >> "$LOG"
# The mixer is usually at its maximum here, so DOSBox starts at 10% (change it in the menu).
echo "volume: mixer at $(amixer cget name='Master Playback Volume' 2>/dev/null | sed -n 's/.*: values=//p')" >> "$LOG"
export LD_LIBRARY_PATH="$GAME_DIR/libs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-kmsdrm}"
# A file named vsync makes DOSBox wait for the screen (try it if you see tearing; games may slow down).
[ -e "${GAME_DIR}/vsync" ] && export SDL12COMPAT_SYNC_TO_VBLANK=1
# The GPU stretches the picture: hard pixels, so a 2x stretch is exact. A file named smooth makes it filtered.
[ -e "${GAME_DIR}/smooth" ] || export SDL12COMPAT_SCALE_METHOD=nearest
set -- ./"$BIN_NAME" "$@"
# DOSBox exits with 42 when a game ends and the game list should come back.
while :; do
    HOME="$GAME_DIR" \
    PANDORY_DIR="$GAME_DIR" \
    PANDORY_PROFILE=1 \
        "$@" >> "$LOG" 2>&1
    EXIT_CODE=$?
    [ "$EXIT_CODE" -eq 42 ] || break
done
echo "${BIN_NAME} exit code: $EXIT_CODE (128 + n: killed by signal n)" >> "$LOG"
exit "$EXIT_CODE"
