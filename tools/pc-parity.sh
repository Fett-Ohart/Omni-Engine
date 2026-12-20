#!/usr/bin/env bash
# TyraX Omni - PC and PS2 side by side (docs/pc-target.md).
# Licensed under Apache License 2.0
#
# Builds one project twice with TYRAX_PARITY_FRAME=<frame> (every frame is
# exactly one nominal step, and the game photographs frame <frame> of itself
# through its own screenshot path), runs it in PCSX2 and as the PC build,
# and compares the two pictures and the cameras they were drawn from.
#
#   tools/pc-parity.sh <projectDir> [frame] [outDir]
#
# Needs: build/tyrax-editor (./build.sh), a debug-profile project with the
# Live Debugger on (the screenshot lives there), PCSX2 with Host filesystem
# on, the PC target's cmake deps (docs/pc-target.md), python3 with Pillow.
# Environment:
#   PCSX2          command that runs PCSX2 (default: pcsx2-qt)
#   PCSX2_LOG      its emulog.txt (default: ~/.config/PCSX2/logs/emulog.txt)
#   PS2SDK         an installed ps2sdk (headers for the PC build), or
#   PS2SDK_SRC     a ps2sdk source checkout instead (TYRA_PS2SDK_SRC)
#   PARITY_TIMEOUT seconds to wait for each picture (default 180)
set -euo pipefail

proj=$(cd "${1:?usage: tools/pc-parity.sh <projectDir> [frame] [outDir]}" && pwd)
frame=${2:-600}
out=${3:-$proj/parity}
repo=$(cd "$(dirname "$0")/.." && pwd)
editor=$repo/build/tyrax-editor
pcsx2=${PCSX2:-pcsx2-qt}
log=${PCSX2_LOG:-$HOME/.config/PCSX2/logs/emulog.txt}
timeout=${PARITY_TIMEOUT:-180}
mkdir -p "$out"

# 1. The PS2 build, with the parity define through the project's user.mk.
usermk=$proj/user.mk
backup=""
if [ -f "$usermk" ]; then backup=$(mktemp); cp "$usermk" "$backup"; fi
restore() { if [ -n "$backup" ]; then mv "$backup" "$usermk"; else rm -f "$usermk"; fi; }
trap restore EXIT
printf '\n# tools/pc-parity.sh (temporary)\nCFLAGS += -DTYRAX_PARITY_FRAME=%s\n' "$frame" >> "$usermk"
echo "== PS2 build (frame $frame)"
"$editor" --build "$proj" > "$out/ps2-build.log" 2>&1 || { tail -20 "$out/ps2-build.log"; exit 1; }
restore; trap - EXIT
# The next normal build must not keep parity objects.
touch "$proj"/src/*.cpp 2>/dev/null || true

elf=$(ls "$proj"/bin/*.elf | head -1)

# Waits for bin/frame.tga to be complete (18 + w*h*4 bytes, size settled).
wait_shot() {
  local f=$proj/bin/frame.tga t=0 last=-1
  while [ $t -lt "$timeout" ]; do
    if [ -f "$f" ]; then
      local size; size=$(stat -c %s "$f")
      if [ "$size" -gt 18 ] && [ "$size" = "$last" ]; then return 0; fi
      last=$size
    fi
    sleep 1; t=$((t + 1))
  done
  return 1
}

# 2. PCSX2.
echo "== PCSX2"
rm -f "$proj/bin/frame.tga"
: > "$log" 2>/dev/null || true
(cd "$proj/bin" && $pcsx2 -batch -nogui -- "$elf" > "$out/pcsx2.log" 2>&1 &)
if ! wait_shot; then echo "PCSX2: no frame.tga after ${timeout}s"; pkill -x pcsx2-qt || true; exit 1; fi
pkill -x pcsx2-qt || true
mv "$proj/bin/frame.tga" "$out/ps2.tga"
grep -ao "PARITY.*" "$log" | tail -1 > "$out/ps2-state.txt" || true

# 3. The PC build of the same sources.
echo "== PC build"
sdk=(-DTYRA_PS2SDK="${PS2SDK:-}")
[ -n "${PS2SDK_SRC:-}" ] && sdk=(-DTYRA_PS2SDK_SRC="$PS2SDK_SRC")
cmake -S "$repo/vendor/tyra/pc" -B "$out/build-pc" "${sdk[@]}" \
  -DTYRA_PC_GAME="$proj" -DTYRA_PC_GAME_DEFINES="TYRAX_PARITY_FRAME=$frame" \
  > "$out/pc-build.log" 2>&1
cmake --build "$out/build-pc" -j"$(nproc)" >> "$out/pc-build.log" 2>&1 \
  || { tail -20 "$out/pc-build.log"; exit 1; }
echo "== PC run"
run=(env TYRA_PC_WIDTH=640 TYRA_PC_HEIGHT=480 "$out/build-pc/tyra-pc-game")
if [ -z "${DISPLAY:-}" ] && command -v xvfb-run > /dev/null; then
  run=(xvfb-run -a -s '-screen 0 640x480x24' "${run[@]}")
fi
(cd "$proj/bin" && "${run[@]}" > "$out/pc-run.log" 2>&1 &)
if ! wait_shot; then echo "PC: no frame.tga after ${timeout}s"; pkill -f "$out/build-pc/tyra-pc-game" || true; exit 1; fi
pkill -f "$out/build-pc/tyra-pc-game" || true
mv "$proj/bin/frame.tga" "$out/pc.tga"
grep -ao "PARITY.*" "$out/pc-run.log" | tail -1 > "$out/pc-state.txt" || true

# 4. Compare.
python3 "$repo/tools/pc-parity-compare.py" "$out"
