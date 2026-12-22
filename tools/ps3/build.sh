#!/usr/bin/env bash
# Builds one editor project for the PlayStation 3 (docs/ps3-target.md).
#
#   tools/ps3/build.sh PROJECT NAME [KIT] [REBUILD]
#
# PROJECT is a project folder whose generated code and bin/ are up to date;
# `tyrax-editor --build-ps3` (Build > Build for PS3) prepares both and then
# calls this. KIT is what tools/ps3/setup.sh installed. The result is
# PROJECT/ps3/NAME/: NAME.self with the game's files beside it, and
# PROJECT/ps3/NAME.pkg, the same as a package that installs.
set -euo pipefail

if [ "$#" -lt 2 ]; then
  echo "usage: build.sh PROJECT NAME [KIT] [REBUILD]" >&2; exit 2
fi
PROJECT=$(cd "$1" && pwd)
NAME=$2
KIT=${3:-${TYRAX_PS3:-"${XDG_CONFIG_HOME:-$HOME/.config}/tyra-editor/toolchain/ps3"}}
REBUILD=${4:-0}
ENGINE=$(cd "$(dirname "$0")/../../vendor/tyra/ps3" && pwd)

export PS3DEV=${PS3DEV:-$KIT/ps3dev}
export PSL1GHT=${PSL1GHT:-$PS3DEV}
if [ ! -x "$PS3DEV/ppu/bin/powerpc64-ps3-elf-g++" ] || [ ! -x "$PSL1GHT/bin/rsx-cgc" ] ||
   [ ! -d "$KIT/ps2sdk" ] || [ ! -d "$KIT/libpng" ] || [ ! -d "$KIT/zlib" ]; then
  echo "[ps3] The PS3 kit is not installed. Run this once in a terminal (it takes" >&2
  echo "[ps3] an hour or two, and is free and open source):" >&2
  echo "[ps3]   $(cd "$(dirname "$0")" && pwd)/setup.sh" >&2
  exit 1
fi
for t in cmake make rsync; do
  command -v "$t" >/dev/null || { echo "[ps3] missing host tool: $t" >&2; exit 1; }
done
export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:$PATH"

# One build folder per engine checkout: the engine is compiled once and shared
# by every game, and a game's objects are kept by the path of their sources.
BUILD="$KIT/build/$(printf '%s' "$ENGINE" | cksum | cut -d' ' -f1)"
[ "$REBUILD" != 1 ] || rm -rf "$BUILD"
mkdir -p "$BUILD"
if command -v flock >/dev/null; then
  exec 9>"$BUILD/.lock"
  flock -n 9 || { echo "[ps3] another PS3 build is running - waiting for it"; flock 9; }
fi

echo "[ps3] Compiling for PlayStation 3 (the first time also the engine)..."
rm -f "$BUILD/omni-ps3-game" "$BUILD/omni-ps3-game-ps3/omni-ps3-game.self"
cmake -S "$ENGINE" -B "$BUILD" \
  -DCMAKE_TOOLCHAIN_FILE="$ENGINE/ps3.toolchain.cmake" \
  -DTYRA_PS2SDK_SRC="$KIT/ps2sdk" -DTYRA_PS3_PNG="$KIT/libpng" \
  -DTYRA_PS3_ZLIB="$KIT/zlib" -DTYRA_PS3_GAME="$PROJECT" \
  -DTYRA_PS3_GAME_FILES=OFF > "$BUILD/configure.log" 2>&1 ||
  { cat "$BUILD/configure.log" >&2; exit 1; }
make -C "$BUILD" --no-print-directory -j"$(getconf _NPROCESSORS_ONLN)" omni-ps3-game

# The game's folder: bin/ without the PS2 program and without the files the
# editor and a running game leave there. Its own saves stay.
OUT="$PROJECT/ps3/$NAME"
mkdir -p "$OUT"
printf '*\n' > "$PROJECT/ps3/.gitignore"
game_files() {  # destination, and what else to leave alone there
  rsync -rt --delete --exclude='*.elf' --exclude='*.elf.sym' --exclude='/live*' \
    --exclude='/replay.*' --exclude='/log.txt' --exclude='/crash.txt' \
    --exclude='/launch.scene' --exclude='/ps2link.run' --exclude='/vucap.bin' \
    --exclude='/.gitignore' --exclude='*.tmp' --exclude='/pc-memcard' \
    --exclude="/$2" "$PROJECT/bin/" "$1/"
}
game_files "$OUT" "$NAME.self"
cp "$BUILD/omni-ps3-game-ps3/omni-ps3-game.self" "$OUT/$NAME.self"

# The package: the files again, with the program as EBOOT.BIN, its title and
# its picture. The title id is made from the name, so that a new build
# replaces the old one and two games do not replace each other.
PACKAGE="$BUILD/package"
PKG="$PROJECT/ps3/$NAME.pkg"
ID="OMNI$(printf '%05d' $(($(printf '%s' "$NAME" | cksum | cut -d' ' -f1) % 100000)))"
CONTENT="UP0001-${ID}_00-0000000000000000"
rm -rf "$PACKAGE" "$PKG"
mkdir -p "$PACKAGE/USRDIR"
if cp "$ENGINE/package/ICON0.PNG" "$PACKAGE/ICON0.PNG" &&
   game_files "$PACKAGE/USRDIR" EBOOT.BIN &&
   make_self_npdrm "$BUILD/omni-ps3-game.stripped.elf" "$PACKAGE/USRDIR/EBOOT.BIN" "$CONTENT" > "$BUILD/package.log" 2>&1 &&
   sfo --title "$NAME" --appid "$ID" -f "$PS3DEV/bin/sfo.xml" "$PACKAGE/PARAM.SFO" >> "$BUILD/package.log" 2>&1 &&
   pkg --contentid "$CONTENT" "$PACKAGE/" "$PKG" >> "$BUILD/package.log" 2>&1 &&
   package_finalize "$PKG" >> "$BUILD/package.log" 2>&1; then
  echo "[ps3] Package: $PKG"
else
  rm -f "$PKG"
  echo "[ps3] No package was made (see $BUILD/package.log); the .self is fine." >&2
fi
rm -rf "$PACKAGE"
echo "[ps3] PlayStation 3 build complete: $OUT/$NAME.self"
