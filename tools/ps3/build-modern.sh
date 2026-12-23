#!/usr/bin/env bash
# "Build for PS3" for a Modern game that has a CMakeLists.txt of its own
# (docs/ps3-target.md, "A whole Modern game"):
#
#   tools/ps3/build-modern.sh SOURCES PROGRAM FILES OUT [options]
#
#   SOURCES  the folder with the game's CMakeLists.txt; it links tyra_pc
#   PROGRAM  the program's name there, for which it calls ps3_program()
#   FILES    the game's files. They stay as they are: OUT gets smaller copies
#   OUT      a new folder, or one this made before: PROGRAM.self and its files
#   --most DOTS       pictures larger than this get smaller (as large as they are)
#   --simpler FOLDER  shapes for far away, from a PC run with TYRA_PC_SIMPLER
#   --addon FOLDER    an add-on for the engine (TYRA_PS3_ADDON)
#   --disc "TITLE" ID lay it out as a disc too, in OUT-disc
#
# The kit is what tools/ps3/setup.sh installed, or $TYRAX_PS3.
set -euo pipefail
[ "$#" -ge 4 ] || { sed -n '2,17s/^# \{0,1\}//p' "$0" >&2; exit 2; }
HERE="$(cd "$(dirname "$0")" && pwd)"
SOURCES="$(cd "$1" && pwd)" PROGRAM="$2" FILES="$(cd "$3" && pwd)" OUT="$4"
shift 4
PACK=() ADDON="" SIMPLER="" TITLE="" ID=""
while [ "$#" -gt 0 ]; do
  case "$1" in
    --most) PACK+=(--most "${2:?--most needs a number}"); shift 2 ;;
    --simpler) SIMPLER="$(cd "${2:?--simpler needs a folder}" && pwd)"; shift 2 ;;
    --addon) ADDON="$(cd "${2:?--addon needs a folder}" && pwd)"; shift 2 ;;
    --disc) TITLE="${2:?--disc needs a title}" ID="${3:?--disc needs a title id}"; shift 3 ;;
    *) echo "[ps3] unknown option: $1" >&2; exit 2 ;;
  esac
done
MARK=".omni-ps3-build"  # so that nobody's own folder is emptied
if [ -e "$OUT" ] && [ ! -e "$OUT/$MARK" ] && [ -n "$(ls -A "$OUT" 2>/dev/null)" ]; then
  echo "[ps3] $OUT holds something this script didn't make" >&2; exit 1
fi
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
case "$OUT/" in "$FILES"/*) echo "[ps3] OUT must not lie inside FILES" >&2; exit 1 ;; esac
touch "$OUT/$MARK"

KIT="${TYRAX_PS3:-"${XDG_CONFIG_HOME:-$HOME/.config}/tyra-editor/toolchain/ps3"}"
ENGINE="$(cd "$HERE/../../vendor/tyra/ps3" && pwd)"
export PS3DEV="${PS3DEV:-$KIT/ps3dev}"
export PSL1GHT="${PSL1GHT:-$PS3DEV}"
[ -x "$PS3DEV/ppu/bin/powerpc64-ps3-elf-g++" ] || { echo "[ps3] The PS3 kit is not installed: run $HERE/setup.sh once" >&2; exit 1; }
export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:$PATH"

echo "[ps3] 1. The program..."
BUILD="$KIT/build/$(printf '%s' "$ENGINE $SOURCES $ADDON" | cksum | cut -d' ' -f1)"
mkdir -p "$BUILD"
cmake -S "$ENGINE" -B "$BUILD" -DCMAKE_TOOLCHAIN_FILE="$ENGINE/ps3.toolchain.cmake" \
  -DTYRA_PS2SDK_SRC="$KIT/ps2sdk" -DTYRA_PS3_PNG="$KIT/libpng" -DTYRA_PS3_ZLIB="$KIT/zlib" \
  -DTYRA_PS3_APP="$SOURCES" -DTYRA_PS3_ADDON="$ADDON" > "$BUILD/configure.log" 2>&1 || { cat "$BUILD/configure.log" >&2; exit 1; }
make -C "$BUILD" --no-print-directory -j"$(getconf _NPROCESSORS_ONLN)" "$PROGRAM"

echo "[ps3] 2. The files..."
"$HERE/pack-assets.sh" "$FILES" "$OUT" "${PACK[@]}"
if [ -n "$SIMPLER" ]; then mkdir -p "$OUT/simpler" && cp -r "$SIMPLER/." "$OUT/simpler/"; fi
cp "$BUILD/$PROGRAM-ps3/$PROGRAM.self" "$OUT/$PROGRAM.self"

if [ -n "$TITLE" ]; then
  echo "[ps3] 3. The disc..."
  "$HERE/make-disc.sh" "$OUT" "$OUT-disc" "$TITLE" "$ID"
  rm -f "$OUT-disc/PS3_GAME/USRDIR/$MARK"
fi
echo "[ps3] Done: $OUT/$PROGRAM.self, $(du -sm "$OUT" | cut -f1) MB with its files"
