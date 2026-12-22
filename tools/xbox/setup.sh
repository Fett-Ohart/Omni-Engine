#!/usr/bin/env bash
# Fetches and builds what the Xbox target (docs/xbox-target.md) needs, at
# pinned commits:
#   nxdk   - the open-source original-Xbox toolchain (clang + lld based;
#            NEVER Microsoft's XDK) with its libc, libc++, SDL2, pbkit, libpng
#   pbGL   - OpenGL 1.x over nxdk's pbkit (MIT)
#   ps2sdk - headers only: the engine's own headers name a few PS2 types
#
#   tools/xbox/setup.sh [install-dir]      (default ~/.config/tyra-editor/toolchain/xbox)
#
# Host needs: git, make, cmake, clang, lld, llvm (llvm-ar), bison, flex, python3.
# Then build with the lines it prints at the end. Linux (and WSL) only for now.
set -euo pipefail

ROOT=${1:-${TYRAX_XBOX:-"${XDG_CONFIG_HOME:-$HOME/.config}/tyra-editor/toolchain/xbox"}}
NXDK_COMMIT=112f0f4a52076a6db1f8f67c6ca7b118cc9341e9
PBGL_COMMIT=017ab17c4530bf3e2ad446a50de9b18ea6011548
PS2SDK_COMMIT=f59ffda0353e847c113978693cf4bce13bf6c22b

for t in git make cmake clang lld llvm-ar bison flex python3; do
  command -v "$t" >/dev/null || { echo "[xbox] missing host tool: $t" >&2; exit 1; }
done
mkdir -p "$ROOT"

fetch() {  # url commit dir [recursive]
  if [ -d "$3/.git" ] && [ "$(git -C "$3" rev-parse HEAD)" = "$2" ]; then
    echo "[xbox] $3 already at ${2:0:8}"; return
  fi
  rm -rf "$3"
  git init -q "$3"
  git -C "$3" fetch -q --depth 1 "$1" "$2"
  git -C "$3" checkout -q FETCH_HEAD
  if [ "${4:-}" = recursive ]; then
    git -C "$3" submodule update -q --init --recursive --depth 1
  fi
  echo "[xbox] fetched $3 at ${2:0:8}"
}

fetch https://github.com/XboxDev/nxdk.git "$NXDK_COMMIT" "$ROOT/nxdk" recursive
fetch https://github.com/fgsfdsfgs/pbgl.git "$PBGL_COMMIT" "$ROOT/pbgl"
fetch https://github.com/ps2dev/ps2sdk.git "$PS2SDK_COMMIT" "$ROOT/ps2sdk"

# nxdk's libc only stubs strtod/strtof/strtold with assert(0) (reading any
# float from text reboots the console). The engine brings real ones
# (vendor/tyra/xbox/src/xbox_strtod.cpp); mark the stubs weak so the engine's
# win at link time (and nxdk's own samples still link). Done once.
EXT="$ROOT/nxdk/lib/xboxrt/libc_extensions/stdlib_ext_.c"
if ! grep -q TYRAX_WEAK_STRTOD "$EXT"; then
  sed -i -e 's/^double strtod(/__attribute__((weak)) &/' \
         -e 's/^float strtof(/__attribute__((weak)) &/' \
         -e 's/^long double strtold(/__attribute__((weak)) &/' "$EXT"
  echo '/* TYRAX_WEAK_STRTOD: tyrax overrides the stubs above */' >> "$EXT"
  echo "[xbox] made nxdk's strtod/strtof/strtold stubs weak"
fi

# PDCLib's printf family parses %f/%e/%g but prints nothing for them and
# leaves the double on the argument list (every later argument is then read
# from the wrong place). Splice in a float formatter (tools/xbox/pdclib_float.c).
python3 "$(dirname "$0")/pdclib_float.py" "$ROOT/nxdk"

# pbkit only draws into its own screen-sized buffers. Anti-aliasing draws the
# frame into a bigger multisampled surface first: add pb_target_surface
# (tools/xbox/pbkit_surface.c) to point the GPU at any surface.
python3 "$(dirname "$0")/pbkit_surface.py" "$ROOT/nxdk"

# nxdk builds its libraries (and cxbe / extract-xiso) the first time a sample
# is built: hello++ brings libc++, sdl brings SDL2, libpng and zlib. They take
# the sample's CFLAGS, and nxdk sets no optimisation level of its own: built
# plainly, libc, libc++, SDL and pbkit are all -O0. Pass -O2.
export NXDK_DIR="$ROOT/nxdk"
export PATH="$NXDK_DIR/bin:$PATH"
for s in hello++ sdl; do
  echo "[xbox] building nxdk libraries ($s sample)..."
  make -C "$NXDK_DIR/samples/$s" -j"$(nproc)" CFLAGS=-O2 CXXFLAGS=-O2 >/dev/null
done
# The engine's NV2A vertex programs need nxdk's assembler, which neither sample
# uses, so the two builds above do not make it.
make -C "$NXDK_DIR/tools/vp20compiler" >/dev/null

cat <<MSG
[xbox] ready: $ROOT
Build the hello sample (ISO in build-xbox/tyra-xbox-hello.iso):
  export NXDK_DIR=$NXDK_DIR PATH=$NXDK_DIR/bin:\$PATH
  cmake -S vendor/tyra/xbox -B build-xbox \\
        -DCMAKE_TOOLCHAIN_FILE=\$NXDK_DIR/share/toolchain-nxdk.cmake \\
        -DTYRA_PS2SDK_SRC=$ROOT/ps2sdk -DTYRA_PBGL=$ROOT/pbgl
  cmake --build build-xbox -j
MSG
