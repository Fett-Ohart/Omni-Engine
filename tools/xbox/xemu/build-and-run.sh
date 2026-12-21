#!/bin/bash
# Rebuild an Xbox game build with extra #defines prepended to
# xbox_platform.cpp (restored afterwards), boot it in xemu, print the last
# "N fps" log line. The way most Xbox features were checked and bisected.
# usage: build-and-run.sh <build dir> <name> ['#define X 1' ...]
# Writes ~/xboxrun/<name>.iso and /tmp/<name>.png.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../../.." && pwd)
SRC=$REPO/vendor/tyra/xbox/src/xbox_platform.cpp
BUILD=$1; NAME=$2; shift 2
cp "$SRC" /tmp/xbox_platform.keep.cpp
trap 'cp /tmp/xbox_platform.keep.cpp "$SRC"' EXIT
for d in "$@"; do sed -i "1i $d" "$SRC"; done
: "${NXDK_DIR:?set NXDK_DIR (tools/xbox/setup.sh prints it)}"
export PATH=$NXDK_DIR/bin:$PATH
(cd "$BUILD" && rm -f ./*.exe && ninja 2>&1 | grep -E " error|FAILED" || true)
cp /tmp/xbox_platform.keep.cpp "$SRC"
cp "$BUILD/tyra-xbox-game.iso" ~/xboxrun/"$NAME".iso
timeout 150 "$HERE/runxemu.sh" ~/xboxrun/"$NAME".iso "${XEMU_SECONDS:-75}" /tmp/"$NAME".png >/dev/null 2>&1 || true
python3 "$HERE/rawlog.py" ~/xboxrun/xbox_hdd.img | grep "TyraX Xbox: [0-9]" | tail -1
