#!/usr/bin/env bash
# Runs the built ELF in PCSX2, outside the editor. Set PCSX2 below (or export
# PCSX2=/path/to/pcsx2) when yours is not on PATH / not a flatpak.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"

PCSX2="${PCSX2:-}"
if [ -z "$PCSX2" ]; then
    for c in pcsx2-qt pcsx2; do
        command -v "$c" >/dev/null 2>&1 && PCSX2="$c" && break
    done
fi
if [ -z "$PCSX2" ] && command -v flatpak >/dev/null 2>&1 &&
   flatpak info net.pcsx2.PCSX2 >/dev/null 2>&1; then
    PCSX2="flatpak run net.pcsx2.PCSX2"
fi
if [ -z "$PCSX2" ]; then
    # macOS: the upstream app bundle.
    for c in /Applications/PCSX2.app "$HOME"/Applications/PCSX2.app \
             /Applications/PCSX2*.app "$HOME"/Applications/PCSX2*.app; do
        [ -x "$c/Contents/MacOS/PCSX2" ] && PCSX2="$c/Contents/MacOS/PCSX2" && break
    done
fi
if [ -z "$PCSX2" ]; then
    for c in "$HOME"/Applications/*.AppImage "$HOME"/Downloads/*.AppImage; do
        case "$(basename "$c")" in [Pp][Cc][Ss][Xx]2*) PCSX2="$c"; break;; esac
    done
fi
if [ -z "$PCSX2" ]; then
    echo "PCSX2 not found - install it or set PCSX2=/path/to/pcsx2" >&2
    exit 1
fi

ELF="bin/$(grep -oE '[^ ]*\.elf' Makefile | head -1)"
[ -f "$ELF" ] || { echo "$ELF not found - build the project first." >&2; exit 1; }

# Mouse look needs XWayland. PCSX2's relative-mouse mode warps the cursor back
# to the window centre after every motion event and reports how far it had
# moved from there; Wayland does not let a client move the pointer, so the warp
# is a silent no-op and the emulated USB mouse gets the distance from the
# centre instead of the movement - the camera slams into the pitch limit and
# spins. Only for a keyboard/mouse project (src/main.cpp is regenerated on
# every build, so this reads the LIVE preference); export QT_QPA_PLATFORM
# yourself to opt out.
if grep -qs 'loadUsbKbdMouse = true' src/main.cpp && [ -n "${WAYLAND_DISPLAY:-}" ] &&
   [ -n "${DISPLAY:-}" ] && [ -z "${QT_QPA_PLATFORM:-}" ]; then
    export QT_QPA_PLATFORM=xcb
fi

# Close only the PCSX2 running THIS project's ELF (the editor's rule,
# Runner::killEmulatorsFor): several emulators run at once, one per project or
# worktree, and pkill by name ends somebody else's. ps -o args= reads the
# command line on Linux and macOS alike.
for pid in $(pgrep -x pcsx2-qt 2>/dev/null; pgrep -x pcsx2 2>/dev/null; pgrep -x PCSX2 2>/dev/null); do
    if ps -o args= -p "$pid" 2>/dev/null | grep -qF -- "$PWD/$ELF"; then
        kill "$pid" 2>/dev/null || true
    fi
done
exec $PCSX2 -elf "$PWD/$ELF"
