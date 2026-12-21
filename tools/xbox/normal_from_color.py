#!/usr/bin/env python3
"""Make Xbox normal maps (`<name>.nrm.png`, docs/xbox-target.md "Bump
mapping") from colour textures, reading brightness as height.

Good for textures whose relief is painted in (carved panels baked into a
texture, plaster, stone, planks); a real normal map from the material's
source (e.g. a CC0 set's `_nor_gl` file) is better where one exists: copy
that to `xbox-res/<path>.nrm.png` instead.

    normal_from_color.py <project> <path under bin/> [...] [--strength 2.0]
        [--size 512] [--invert]

Writes `<project>/xbox-res/<path without .png>.nrm.png`. --size scales the
result (power of two; the colour stays as the PS2 has it). --invert reads
dark as high (e.g. grout lines that should sink are already dark, so the
default suits them; use it for dark raised detail).
"""
import argparse
import os
import sys

import numpy as np
from PIL import Image, ImageFilter


def normal_map(img, strength, size, invert):
    rgb = img.convert("RGB")
    if size:
        rgb = rgb.resize((size, size), Image.LANCZOS)
    # Brightness, slightly blurred so texture noise does not read as bumps.
    h = np.asarray(rgb.convert("L").filter(ImageFilter.GaussianBlur(0.8)),
                   dtype=np.float32) / 255.0
    if invert:
        h = 1.0 - h
    # Central differences with wrap-around (tiling textures stay seamless).
    dx = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * 0.5
    dy = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * 0.5
    scale = strength * h.shape[1] / 64.0
    nx = -dx * scale
    ny = dy * scale  # image rows go down, +Y (OpenGL style) goes up
    nz = np.ones_like(h)
    length = np.sqrt(nx * nx + ny * ny + nz * nz)
    out = np.stack([nx, ny, nz], axis=-1) / length[..., None]
    return Image.fromarray(((out * 0.5 + 0.5) * 255.0 + 0.5).astype(np.uint8))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("project")
    ap.add_argument("paths", nargs="+")
    ap.add_argument("--strength", type=float, default=2.0)
    ap.add_argument("--size", type=int, default=0)
    ap.add_argument("--invert", action="store_true")
    a = ap.parse_args()
    if a.size and (a.size & (a.size - 1) or not 4 <= a.size <= 2048):
        sys.exit("--size must be a power of two from 4 to 2048")
    for rel in a.paths:
        src = os.path.join(a.project, "bin", rel)
        if not os.path.exists(src):
            src = os.path.join(a.project, "res", rel)
        base, _ = os.path.splitext(rel)
        dst = os.path.join(a.project, "xbox-res", base + ".nrm.png")
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        normal_map(Image.open(src), a.strength, a.size, a.invert).save(dst)
        print(dst)


if __name__ == "__main__":
    main()
