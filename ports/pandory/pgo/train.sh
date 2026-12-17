#!/bin/sh
# Profile training for a PGO build: sh train.sh <instrumented dosbox> <games folder> <work folder> [seconds]
# <games folder> holds one folder per game (bass doom duke tyrian quake): shareware/freeware games, their title and
# demo screens run without any key press. Each runs under qemu; the run is ended with SIGTERM (the instrumented build
# turns that into a normal exit, so the profile data is written).
B=$(readlink -f "$1"); G=$(readlink -f "$2"); W=$(mkdir -p "$3" && readlink -f "$3"); T=${4:-240}
P=$(cd "$(dirname "$0")/.." && pwd); L=/opt/pandorydx/libraries_from_pandoradx
run() {
    n=$1; exe=$2; mkdir -p "$W/$n"
    (cd "$W/$n" && env HOME="$W/$n" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=/dev/null \
        timeout -s TERM "$T" qemu-arm-static -L /opt/pandorydx/ports/.sysroot -E LD_LIBRARY_PATH="$W/libs:$L" "$B" -conf "$P/pandory.conf" \
        -c "mount c $G/$n" -c "c:" -c "$exe" > out.log 2>&1)
    echo "$n: rc=$?"
}
mkdir -p "$W/libs" && cp /opt/pandorydx/precompiles_sdl1_with_gl4es/libSDL-1.2.so.0 "$W/libs/"
run bass SKY.EXE & run doom DOOM.EXE & run duke DUKE3D.EXE & run tyrian TYRIAN.EXE & run quake QUAKE.EXE &
wait
