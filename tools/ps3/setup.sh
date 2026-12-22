#!/usr/bin/env bash
# Fetches and builds what the PS3 target (docs/ps3-target.md) needs, at pinned
# commits:
#   ps3toolchain - GCC 13 and newlib for the PS3's processor (open source)
#   PSL1GHT      - the open-source PS3 library, its Cg compiler included;
#                  NEVER Sony's SDK
#   ps2sdk       - headers only: the engine's own headers name a few PS2 types
#   libpng, zlib - sources, built with the engine
#
#   tools/ps3/setup.sh [install-dir]   (default ~/.config/tyra-editor/toolchain/ps3)
#
# An hour or two the first time: it compiles two GCCs. A kit that is already
# there is used as it is: export PS3DEV (and PSL1GHT) before running.
# Host needs: see the list in ps3toolchain's README. Linux (and WSL) only.
set -euo pipefail

ROOT=${1:-${TYRAX_PS3:-"${XDG_CONFIG_HOME:-$HOME/.config}/tyra-editor/toolchain/ps3"}}
TOOLCHAIN_COMMIT=2b1016d70abbac8e0e5b41e8f7faca28bd7ff623
PSL1GHT_COMMIT=fa567eca3c96464c29aecdf19424994776d5c419
PS2SDK_COMMIT=f59ffda0353e847c113978693cf4bce13bf6c22b
PNG_COMMIT=cd952f49f95bb27154ae77dbb103032d95f6e580
ZLIB_COMMIT=99623ef7097352da7993ba614161fd6a311e046e

for t in git make cmake python3; do
  command -v "$t" >/dev/null || { echo "[ps3] missing host tool: $t" >&2; exit 1; }
done
mkdir -p "$ROOT"

fetch() {  # url commit dir
  if [ -d "$3/.git" ] && [ "$(git -C "$3" rev-parse HEAD)" = "$2" ]; then
    echo "[ps3] $3 already at ${2:0:8}"; return
  fi
  rm -rf "$3"
  git init -q "$3"
  git -C "$3" fetch -q --depth 1 "$1" "$2"
  git -C "$3" checkout -q FETCH_HEAD
  echo "[ps3] fetched $3 at ${2:0:8}"
}

fetch https://github.com/ps2dev/ps2sdk.git "$PS2SDK_COMMIT" "$ROOT/ps2sdk"
fetch https://github.com/pnggroup/libpng.git "$PNG_COMMIT" "$ROOT/libpng"
fetch https://github.com/madler/zlib.git "$ZLIB_COMMIT" "$ROOT/zlib"

export PS3DEV=${PS3DEV:-$ROOT/ps3dev}
export PSL1GHT=${PSL1GHT:-$PS3DEV}
export PATH=$PS3DEV/bin:$PS3DEV/ppu/bin:$PS3DEV/spu/bin:$PATH
if [ ! -x "$PS3DEV/ppu/bin/powerpc64-ps3-elf-g++" ]; then
  fetch https://github.com/ps3dev/ps3toolchain.git "$TOOLCHAIN_COMMIT" "$ROOT/ps3toolchain"
  # Binutils and GCC for the main processor, their short names, and the same
  # for the small ones (some of PSL1GHT's libraries want those).
  for s in 1 2 4 5 6; do (cd "$ROOT/ps3toolchain" && ./toolchain.sh "$s"); done
fi
if [ ! -x "$PSL1GHT/bin/rsx-cgc" ]; then
  fetch https://github.com/ps3dev/PSL1GHT.git "$PSL1GHT_COMMIT" "$ROOT/psl1ght"
  make -C "$ROOT/psl1ght" install-ctrl
  make -C "$ROOT/psl1ght"
  make -C "$ROOT/psl1ght" install
fi

cat <<MSG

[ps3] ready. Build the samples (cube, party, hello) with:

  export PS3DEV=$PS3DEV PSL1GHT=$PSL1GHT
  cmake -S vendor/tyra/ps3 -B build-ps3 \\
        -DCMAKE_TOOLCHAIN_FILE=\$PWD/vendor/tyra/ps3/ps3.toolchain.cmake \\
        -DTYRA_PS2SDK_SRC=$ROOT/ps2sdk \\
        -DTYRA_PS3_PNG=$ROOT/libpng -DTYRA_PS3_ZLIB=$ROOT/zlib
  cmake --build build-ps3 -j

Each program is a folder, such as build-ps3/omni-ps3-cube-ps3: RPCS3 runs the
.self in it (File > Boot (S)ELF).
MSG
