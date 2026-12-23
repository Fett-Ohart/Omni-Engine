#!/usr/bin/env bash
# Builds one editor project for the Xbox 360 (docs/xbox360-target.md).
#
#   tools/xbox360/build.sh PROJECT NAME [KIT] [REBUILD]
#
# PROJECT is a project folder whose generated code and bin/ are up to date;
# `tyrax-editor --build-xbox360` prepares both and then calls this. KIT is what
# tools/xbox360/setup.sh installed. The result is PROJECT/xbox360/NAME/:
# default.xex with the game's files beside it.
set -euo pipefail

if [ "$#" -lt 2 ]; then
  echo "usage: build.sh PROJECT NAME [KIT] [REBUILD]" >&2; exit 2
fi
PROJECT=$(cd "$1" && pwd)
NAME=$2
KIT=${3:-${TYRAX_XBOX360:-"${XDG_CONFIG_HOME:-$HOME/.config}/tyra-editor/toolchain/xbox360"}}
REBUILD=${4:-0}
ENGINE=$(cd "$(dirname "$0")/../../vendor/tyra/xbox360" && pwd)

if [ ! -x "$HOME/xsdk-gcc/bin/powerpc-xsdk-elf-g++" ] || [ ! -f "$KIT/xsdk/build/libxsdk.a" ] ||
   [ ! -d "$KIT/ps2sdk" ] || [ ! -d "$KIT/libpng" ] || [ ! -d "$KIT/zlib" ]; then
  echo "[xbox360] The Xbox 360 kit is not installed. Run this once in a terminal (it" >&2
  echo "[xbox360] takes about an hour, and is free and open source):" >&2
  echo "[xbox360]   $(cd "$(dirname "$0")" && pwd)/setup.sh" >&2
  exit 1
fi
for t in cmake ninja rsync python3 c++; do
  command -v "$t" >/dev/null || { echo "[xbox360] missing host tool: $t" >&2; exit 1; }
done

# One build folder per engine checkout: the engine is compiled once and shared
# by every game, and a game's objects are kept by the path of their sources.
BUILD="$KIT/build/$(printf '%s' "$ENGINE" | cksum | cut -d' ' -f1)"
[ "$REBUILD" != 1 ] || rm -rf "$BUILD"
mkdir -p "$BUILD"
if command -v flock >/dev/null; then
  exec 9>"$BUILD/.lock"
  flock -n 9 || { echo "[xbox360] another Xbox 360 build is running - waiting for it"; flock 9; }
fi

# The number the console files the game's saves under, made from its name.
TITLE_ID=$(printf '0x4F%06X' $(($(printf '%s' "$NAME" | cksum | cut -d' ' -f1) & 0xFFFFFF)))

echo "[xbox360] Compiling for Xbox 360 (the first time also the engine)..."
rm -f "$BUILD/omni-360-game.xex"
cmake -G Ninja -S "$ENGINE" -B "$BUILD" \
  -DCMAKE_TOOLCHAIN_FILE="$KIT/xsdk/cmake/xsdk.cmake" \
  -DTYRA_PS2SDK_SRC="$KIT/ps2sdk" -DTYRA_X360_PNG="$KIT/libpng" \
  -DTYRA_X360_ZLIB="$KIT/zlib" -DTYRA_X360_GAME="$PROJECT" \
  -DTYRA_X360_GAME_FILES=OFF -DTYRA_X360_NAME="$NAME" \
  -DTYRA_X360_TITLE_ID="$TITLE_ID" > "$BUILD/configure.log" 2>&1 ||
  { cat "$BUILD/configure.log" >&2; exit 1; }
# xsdk lists instructions older Xenias skip; they are no fault of the game.
ninja -C "$BUILD" omni-360-game | grep -v '^xenia_scan:'

# The game's folder: bin/ without the PS2 program and without the files the
# editor and a running game leave there. Its own saves stay.
OUT="$PROJECT/xbox360/$NAME"
mkdir -p "$OUT"
printf '*\n' > "$PROJECT/xbox360/.gitignore"
rsync -rt --delete --exclude='*.elf' --exclude='*.elf.sym' --exclude='/live*' \
  --exclude='/replay.*' --exclude='/log.txt' --exclude='/crash.txt' \
  --exclude='/launch.scene' --exclude='/ps2link.run' --exclude='/vucap.bin' \
  --exclude='/.gitignore' --exclude='*.tmp' --exclude='/pc-memcard' \
  --exclude=/default.xex "$PROJECT/bin/" "$OUT/"
# Pictures in the graphics chip's own packed format, smaller copies included.
# TYRAX_XBOX360_DXT=0 leaves them as they are, to compare.
if [ "${TYRAX_XBOX360_DXT:-1}" = 1 ]; then
  TOOLS=$(cd "$(dirname "$0")" && pwd)
  c++ -O2 -std=c++17 -I"$TOOLS/../../vendor/stb" "$TOOLS/pack_textures.cpp" \
    -o "$BUILD/pack_textures"
  "$BUILD/pack_textures" "$OUT"
fi
cp "$BUILD/omni-360-game.xex" "$OUT/default.xex"
echo "[xbox360] Xbox 360 build complete: $OUT/default.xex"
