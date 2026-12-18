# DOSBox 0.74-3 on Pandory DX

Build (autotools tree, out of tree):

    sh ports/pandory/build.sh <pandorydx-toolchain> <sdl12-compat release-1.2.64 checkout> [build folder]

Result: `<build>/bin/dosbox` (stripped) and `dosbox.unstripped` (keep it for crash addresses).

What differs from upstream (all under `PANDORY_DX`, except the cache flush):
* `src/gui/pandory.cpp`, `pandory_logic.h`: game list, cabinet mapping, menu, on-screen keyboard.
* hooks in `sdlmain.cpp`, `sdl_mapper.cpp`, `mixer.cpp`; Makefile.am/.in list the new files.
* `build.sh` switches on the recompiling CPU core (`C_DYNREC`, `ARMV4LE`), which upstream's configure
  only enables on x86; `--enable-core-inline`.
* `risc_armv4le-common.h`: the instruction cache is flushed with `__builtin___clear_cache`.

Test: `ports/pandory/tests/logic_test.cpp` (Start filter, DOS names).

## Profile-guided build (PGO)

The release binary is built with the profile of five DOS games (Beneath a Steel Sky, Doom, Duke Nukem 3D, Tyrian, Quake:
free or shareware, not in the repo). Steps, all in the same build path (`/opt/pandorydx/ports/dosbox/build`), because the
profile files are named after the object files' paths:

    PGO=generate PGO_DIR=<folder> sh ports/pandory/build.sh <toolchain> <sdl12-compat> <build>
    sh ports/pandory/pgo/train.sh <build>/bin/dosbox.unstripped <games folder> <work folder> 240
    rm -rf <build>; PGO=use PGO_DIR=<folder> sh ports/pandory/build.sh <toolchain> <sdl12-compat> <build>

`train.sh` runs each game's title and demo screens under qemu and ends it with SIGTERM, which the instrumented build
(`-DPANDORY_PGO_TRAIN`) turns into a normal exit so the profile is written. Without `PGO=` the build is the plain one.
The speed gain is not measured (qemu cannot show it); the device's `profile:` lines will.

## Recompiler back end

`build.sh` builds the recompiling CPU core (used in protected mode) with the ARM-mode back end `risc_armv4le-o3.h`
(`DYNREC=o3`, the default) instead of upstream's Thumb one (`DYNREC=thumb`). Under qemu, with fixed cycles, Doom ran about
25% and Quake about 35% faster with it; Duke the same. One run of BASS stopped with `Exit to error: INT:Gate Selector points
to illegal descriptor` (once in about 8 runs, not seen again): if a game stops like that, rebuild with `DYNREC=thumb` and compare.
The PGO profile must be made with the same back end as the build that uses it.
