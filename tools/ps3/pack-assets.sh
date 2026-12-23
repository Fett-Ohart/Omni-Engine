#!/usr/bin/env bash
# Makes the PS3's own version of a Modern game's files (see pack-assets.cpp):
#
#   tools/ps3/pack-assets.sh <the game's files> <output folder> [--most 1024]
#
# Needs a C++20 compiler on this computer. The program is kept in ~/.cache.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
VENDOR="$HERE/../../vendor"
CACHE="${XDG_CACHE_HOME:-$HOME/.cache}/tyrax-ps3"
TOOL="$CACHE/pack-assets"
if [ ! -x "$TOOL" ] || [ "$HERE/pack-assets.cpp" -nt "$TOOL" ]; then
  mkdir -p "$CACHE"
  "${CXX:-c++}" -std=c++20 -O2 -pthread -I"$VENDOR/stb" -I"$VENDOR/cgltf" "$HERE/pack-assets.cpp" -o "$TOOL.new"
  mv "$TOOL.new" "$TOOL"
fi
exec "$TOOL" "$@"
