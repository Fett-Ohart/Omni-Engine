#!/usr/bin/env python3
# TyraX Omni - compares the PC and PCSX2 pictures and cameras that
# tools/pc-parity.sh collected (docs/pc-target.md, "PC and PS2 side by side").
# Licensed under Apache License 2.0
#
#   tools/pc-parity-compare.py <outDir>
#
# Reads ps2.tga / pc.tga (the game's own screenshots, the same frame) and
# ps2-state.txt / pc-state.txt (the PARITY line: frame + view-projection).
# Writes side-by-side.png and diff.png, prints the numbers, and exits 1 when
# the run is outside the limits below. PARITY_IGNORE="x0,y0,x1,y1;..." leaves
# rectangles (frame buffer pixels) out of the numbers - the debug HUD, whose
# FPS / MEM / FRAME lines measure the platform rather than the game.
import os
import sys
from pathlib import Path

from PIL import Image, ImageChops

# What "the same picture" means, measured on matching scenes: the two GPUs
# filter and round differently, so a few levels of mean difference are noise.
MEAN_LIMIT = 6.0        # mean absolute difference, 0..255
FAR_LIMIT = 3.0         # % of pixels that differ by more than 48 levels
CAMERA_LIMIT = 1e-3     # largest view-projection element difference


def state(path):
    try:
        parts = path.read_text().split()
    except OSError:
        return None
    if len(parts) < 20 or parts[0] != "PARITY":
        return None
    return int(parts[2]), [float(v) for v in parts[4:20]]


def main():
    out = Path(sys.argv[1])
    ps2 = Image.open(out / "ps2.tga").convert("RGB")
    pc = Image.open(out / "pc.tga").convert("RGB")
    if pc.size != ps2.size:
        pc = pc.resize(ps2.size, Image.BILINEAR)
    diff = ImageChops.difference(ps2, pc)
    ignored = 0
    for rect in filter(None, os.environ.get("PARITY_IGNORE", "").split(";")):
        x0, y0, x1, y1 = (int(v) for v in rect.split(","))
        diff.paste((0, 0, 0), (x0, y0, x1, y1))
        ignored += (x1 - x0) * (y1 - y0)
    grey = diff.convert("L")
    hist = grey.histogram()
    total = max(1, ps2.size[0] * ps2.size[1] - ignored)
    hist[0] -= ignored
    mean = sum(i * n for i, n in enumerate(hist)) / total
    far = 100.0 * sum(hist[49:]) / total

    w, h = ps2.size
    side = Image.new("RGB", (w * 3, h))
    side.paste(ps2, (0, 0))
    side.paste(pc, (w, 0))
    side.paste(diff.point(lambda v: min(255, v * 4)), (w * 2, 0))
    side.save(out / "side-by-side.png")
    diff.save(out / "diff.png")

    ok = mean <= MEAN_LIMIT and far <= FAR_LIMIT
    print(f"picture: {w}x{h}, mean difference {mean:.2f}/255, "
          f"{far:.2f}% of pixels differ by more than 48")
    s2, sp = state(out / "ps2-state.txt"), state(out / "pc-state.txt")
    if s2 and sp:
        cam = max(abs(a - b) for a, b in zip(s2[1], sp[1]))
        print(f"camera: frame {s2[0]} vs {sp[0]}, largest view-projection "
              f"difference {cam:.5f}")
        ok = ok and s2[0] == sp[0] and cam <= CAMERA_LIMIT
    else:
        print("camera: missing PARITY line (ps2-state.txt / pc-state.txt)")
        ok = False
    print("PARITY OK" if ok else "PARITY DIFFERS - see side-by-side.png")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
