#!/bin/sh
# Cross-build DOSBox 0.74-3 for the Pandory DX.
#   sh ports/pandory/build.sh <pandorydx-toolchain> <sdl12-compat-1.2.64 source> [build folder]
set -e
SDK=$(cd "$1" && pwd) || exit 1
S12=$(cd "$2" && pwd) || exit 1
SRC=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${3:-$SRC/build/pandory}
TC=$SDK/existing_toolchain_gcc_6.3.1_linaro/bin/arm-linux-gnueabihf
LIBS_DEV=$SDK/libraries_from_pandoradx
mkdir -p "$OUT/link" "$OUT/tools"
ln -sf "$SDK/precompiles_sdl1_with_gl4es/libSDL-1.2.so.0" "$OUT/link/libSDL.so"
cat > "$OUT/tools/sdl-config" <<CFG
#!/bin/sh
for a in "\$@"; do case "\$a" in
  --version) echo 1.2.15;;
  --cflags) echo "-I$S12/include/SDL -D_GNU_SOURCE=1 -D_REENTRANT";;
  --libs) echo "-L$OUT/link -lSDL -lpthread";;
esac; done
CFG
chmod +x "$OUT/tools/sdl-config"
ARCH="-mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard"
COMMON="$ARCH -O3 -fsigned-char -fno-strict-aliasing -DPANDORY_DX=1"
# Profile-guided build (see README.md): PGO=generate PGO_DIR=<folder>, then PGO=use PGO_DIR=<folder> in a build folder
# with the same path (the profile files are named after the object files' paths).
case "${PGO:-}" in
  generate) PGOF="-fprofile-generate=$PGO_DIR -DPANDORY_PGO_TRAIN";;
  use) PGOF="-fprofile-use=$PGO_DIR -fprofile-correction -Wno-error=coverage-mismatch -Wno-coverage-mismatch";;
  *) PGOF="";;
esac
# DYNREC=o3 (default: ARM-mode code from the recompiling CPU core), s3, or thumb (upstream's Thumb back end)
case "${DYNREC:-o3}" in o3) PGOF="$PGOF -DPANDORY_DYNREC_O3";; s3) PGOF="$PGOF -DPANDORY_DYNREC_S3";; esac
COMMON="$COMMON $PGOF"
cd "$OUT"
# configure through a relative link, so no build-machine path ends up in the binary (assert's __FILE__)
ln -sfn "$SRC" srcdir
if [ ! -f Makefile ]; then
  SDL_CONFIG="$OUT/tools/sdl-config" PATH="$OUT/tools:$PATH" ./srcdir/configure --host=arm-linux-gnueabihf --build=x86_64-pc-linux-gnu \
    --disable-sdltest --disable-alsatest --disable-opengl --disable-debug \
    CC="$TC-gcc" CXX="$TC-g++" RANLIB="$TC-ranlib" AR="$TC-ar" STRIP="$TC-strip" \
    CFLAGS="$COMMON" CXXFLAGS="$COMMON" \
    LDFLAGS="$PGOF -L$LIBS_DEV -Wl,-rpath-link,$LIBS_DEV -Wl,--allow-shlib-undefined" \
    ac_cv_header_png_h=no ac_cv_lib_png_png_get_io_ptr=no ac_cv_header_SDL_net_h=no ac_cv_header_SDL_sound_h=no \
    ac_cv_header_alsa_asoundlib_h=no ac_cv_lib_X11_main=no
  # Upstream only enables the recompiling CPU core on x86; the ARM back end is in the tree.
  sed -i -e 's|^.*C_TARGETCPU.*$|#define C_TARGETCPU ARMV4LE|' \
         -e 's|^.*[ ]C_DYNREC.*$|#define C_DYNREC 1|' \
         -e 's|^.*[ ]C_UNALIGNED_MEMORY.*$|#define C_UNALIGNED_MEMORY 1|' config.h
fi
make -j"$(nproc)"
mkdir -p "$OUT/bin"
cp src/dosbox "$OUT/bin/dosbox.unstripped"
"$TC-strip" -o "$OUT/bin/dosbox" src/dosbox
ls -l "$OUT/bin"
