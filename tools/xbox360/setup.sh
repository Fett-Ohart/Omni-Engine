#!/usr/bin/env bash
# Fetches and builds what the Xbox 360 target (docs/xbox360-target.md) needs,
# at pinned commits:
#   xsdk         - the open-source Xbox 360 homebrew kit (MIT), its GCC 15 and
#                  its shader compiler included; NEVER Microsoft's SDK
#   ps2sdk       - headers only: the engine's own headers name a few PS2 types
#   libpng, zlib - sources, built with the engine
#
#   tools/xbox360/setup.sh [install-dir]
#       (default ~/.config/tyra-editor/toolchain/xbox360)
#
# About an hour the first time: it compiles GCC twice. xsdk's compiler goes
# where xsdk puts it, ~/xsdk-gcc. Host needs (Debian's and Ubuntu's names):
# build-essential bison flex texinfo libgmp-dev libmpfr-dev libmpc-dev curl
# xz-utils patch python3 cmake ninja-build git rsync glslang-tools.
# Linux (and WSL) only.
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=${1:-${TYRAX_XBOX360:-"${XDG_CONFIG_HOME:-$HOME/.config}/tyra-editor/toolchain/xbox360"}}
XSDK_COMMIT=9e6de98f6b5d737bce0fecd2864edae94bdd2637
PS2SDK_COMMIT=f59ffda0353e847c113978693cf4bce13bf6c22b
PNG_COMMIT=cd952f49f95bb27154ae77dbb103032d95f6e580
ZLIB_COMMIT=99623ef7097352da7993ba614161fd6a311e046e

for t in git make cmake ninja python3 curl patch bison flex makeinfo; do
  command -v "$t" >/dev/null || { echo "[xbox360] missing host tool: $t" >&2; exit 1; }
done
GLSLANG=$(command -v glslang || command -v glslangValidator || true)
[ -n "$GLSLANG" ] || { echo "[xbox360] missing host tool: glslang (package glslang-tools)" >&2; exit 1; }
mkdir -p "$ROOT"

fetch() {  # url commit dir
  if [ -d "$3/.git" ] && [ "$(git -C "$3" rev-parse HEAD)" = "$2" ]; then
    echo "[xbox360] $3 already at ${2:0:8}"; return
  fi
  rm -rf "$3"
  git init -q "$3"
  git -C "$3" fetch -q --depth 1 "$1" "$2"
  git -C "$3" checkout -q FETCH_HEAD
  echo "[xbox360] fetched $3 at ${2:0:8}"
}

fetch https://github.com/ps2dev/ps2sdk.git "$PS2SDK_COMMIT" "$ROOT/ps2sdk"
fetch https://github.com/pnggroup/libpng.git "$PNG_COMMIT" "$ROOT/libpng"
fetch https://github.com/madler/zlib.git "$ZLIB_COMMIT" "$ROOT/zlib"
fetch https://github.com/xenosworks/xsdk.git "$XSDK_COMMIT" "$ROOT/xsdk"
git -C "$ROOT/xsdk" submodule update --init --depth 1 xenos-toolchain

# xsdk-show-in-xenia: Xenia has no display controller, which xsdk asks for;
#   without one, show the frames through the system's swap alone. A console is
#   not affected.
# xsdk-shader-lanes: two faults of its shader compiler. pow() of one number left
#   its result in x alone, though lerp(a, b, pow(x, y)) reads y and z too; and
#   length(), distance(), normalize(), reflect() and refract() of a float2 added
#   up all four lanes, whatever the other two held.
# xsdk-once-by-itself: pthread_once() held one lock for the whole program while
#   the routine ran. std::async runs its function in one, so a worker waiting
#   for the game kept everybody else out of std::call_once, for good.
for p in xsdk-show-in-xenia xsdk-shader-lanes xsdk-once-by-itself; do
  if git -C "$ROOT/xsdk" apply --check "$HERE/$p.patch" 2>/dev/null; then
    git -C "$ROOT/xsdk" apply "$HERE/$p.patch"
  fi
done

if [ ! -x "$HOME/xsdk-gcc/bin/powerpc-xsdk-elf-g++" ]; then
  bash "$ROOT/xsdk/tools/toolchain/build.sh"
fi
[ -x "$HOME/xsdk-gcc/bin/glslang" ] || cp "$GLSLANG" "$HOME/xsdk-gcc/bin/glslang"
make -C "$ROOT/xsdk" build/libxsdk.a build/host/libxsc.so

cat <<MSG

[xbox360] ready. Build > Build for Xbox 360 in the editor makes a game; the
samples (basics, hello) build with:

  cmake -G Ninja -S vendor/tyra/xbox360 -B build-xbox360 \\
        -DCMAKE_TOOLCHAIN_FILE=$ROOT/xsdk/cmake/xsdk.cmake \\
        -DTYRA_PS2SDK_SRC=$ROOT/ps2sdk \\
        -DTYRA_X360_PNG=$ROOT/libpng -DTYRA_X360_ZLIB=$ROOT/zlib
  cmake --build build-xbox360

Each program is a folder, such as build-xbox360/omni-360-hello-360: Xenia
runs the default.xex in it (File > Open).
MSG
