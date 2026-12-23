#!/usr/bin/env bash
# Lays a game's PS3 folder out as a disc:
#
#   tools/ps3/make-disc.sh <folder with a .self> <output folder> <title> <title id>
#
# The output folder holds PS3_DISC.SFB and PS3_GAME/. RPCS3 starts it as a disc
# (File > Boot Game), and so does a console with a disc loader; on a disc of its
# own it is what the disc holds. The title id is four letters and five digits.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ENGINE="$HERE/../../vendor/tyra/ps3"
export PS3DEV="${PS3DEV:-/usr/local/ps3dev}"
export PATH="$PATH:$PS3DEV/bin"
FROM="${1:?a folder with a .self}" OUT="${2:?an output folder}" TITLE="${3:?a title}" ID="${4:?a title id}"
[[ "$ID" =~ ^[A-Z]{4}[0-9]{5}$ ]] || { echo "The title id is four capital letters and five digits: OMNI00001" >&2; exit 1; }
SELF="$(find "$FROM" -maxdepth 1 -name '*.self' | head -n 1)"
[ -n "$SELF" ] || { echo "No .self in $FROM" >&2; exit 1; }
[ ! -e "$OUT" ] || [ -e "$OUT/PS3_DISC.SFB" ] || { echo "$OUT is there already and is no disc" >&2; exit 1; }
rm -rf "$OUT"
mkdir -p "$OUT/PS3_GAME/USRDIR"
cp -r "$FROM/." "$OUT/PS3_GAME/USRDIR/"
rm "$OUT/PS3_GAME/USRDIR/$(basename "$SELF")"
cp "$SELF" "$OUT/PS3_GAME/USRDIR/EBOOT.BIN"
cp "$ENGINE/package/ICON0.PNG" "$OUT/PS3_GAME/ICON0.PNG"
XML="$(mktemp)"
trap 'rm -f "$XML"' EXIT
sed 's/^\t\tHG$/\t\tDG/' "$PS3DEV/bin/sfo.xml" > "$XML"  # a disc's game, not a hard drive's
sfo --title "$TITLE" --appid "$ID" -f "$XML" "$OUT/PS3_GAME/PARAM.SFO"
# What tells the console that this is a PS3 disc: a head, then two texts whose
# names, places and lengths stand in front.
python3 - "$OUT/PS3_DISC.SFB" "${ID:0:4}-${ID:4}" <<'PY'
import struct, sys
def entry(name, at, size): return name.encode().ljust(16, b"\0") + struct.pack(">II", at, size) + bytes(8)
title = sys.argv[2].encode()
sfb = b".SFB" + struct.pack(">I", 0x10000) + bytes(24) + entry("HYBRID_FLAG", 0x200, 0x20) + entry("TITLE_ID", 0x220, 0x10)
sfb = sfb.ljust(0x200, b"\0") + b"g".ljust(0x20, b"\0") + title.ljust(0x10, b"\0")
open(sys.argv[1], "wb").write(sfb.ljust(0x600, b"\0"))
PY
echo "[ps3] Disc: $OUT"
