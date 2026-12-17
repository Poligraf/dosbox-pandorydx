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
