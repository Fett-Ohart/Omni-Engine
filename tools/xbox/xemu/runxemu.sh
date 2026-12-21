#!/bin/bash
# Boot an ISO in xemu without a screen, wait, screenshot the window.
# usage: runxemu.sh <iso under ~/xboxrun> <seconds> <out.png>
# Needs: flatpak app.xemu.xemu, Xvfb on $XEMU_DISPLAY (default :77),
# ImageMagick `import`, and mkhdd built next to this script (see README).
# KEEP=1 keeps the previous hard-disk image (default: a fresh 8 GB one).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
DISP=${XEMU_DISPLAY:-:77}
pkill -x xemu || true; sleep 2
if [ "$KEEP" != 1 ]; then
  rm -f ~/xboxrun/xbox_hdd.img; truncate -s 8G ~/xboxrun/xbox_hdd.img
  "$HERE/mkhdd" ~/xboxrun/xbox_hdd.img >/dev/null
fi
D=~/.var/app/app.xemu.xemu/data/xemu/xemu
sed -i "s#^dvd_path = .*#dvd_path = '$1'#" $D/xemu.toml
cd ~/xboxrun
(DISPLAY=$DISP LIBGL_ALWAYS_SOFTWARE=1 SDL_AUDIODRIVER=dummy dbus-run-session -- flatpak run app.xemu.xemu -s > ~/xboxrun/xemu.log 2>&1 &)
sleep "$2"
W=$(DISPLAY=$DISP xwininfo -root -tree | grep '"xemu | ' | awk '{print $1}')
DISPLAY=$DISP import -window "$W" "$3"
