#!/usr/bin/env python3
"""Draws resources/icon.png and icon.ico: the ring of the TyraX Omni boot logo.

Same ring, dots and colours as resources/boot-logo/ (banner:
docs/img/omni-banner.png), on a dark tile so it shows on light desktops too.
Needs Pillow. Run from the repository root.
"""
import math

from PIL import Image, ImageDraw

SIZE, SS = 256, 4
n = SIZE * SS
im = Image.new("RGBA", (n, n), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
d.rounded_rectangle([4 * SS, 4 * SS, n - 4 * SS, n - 4 * SS], 52 * SS, fill=(17, 18, 28, 255))
c, r, thick = n / 2, 78 * SS, 20 * SS
d.ellipse([c - r - thick / 2] * 2 + [c + r + thick / 2] * 2, outline=(255, 255, 255, 255), width=thick)
for angle, colour in ((-54, (255, 172, 64)), (186, (96, 240, 112)), (66, (84, 142, 255))):
    x, y = c + r * math.cos(math.radians(angle)), c + r * math.sin(math.radians(angle))
    q = 23 * SS
    d.ellipse([x - q - 6 * SS, y - q - 6 * SS, x + q + 6 * SS, y + q + 6 * SS], fill=(17, 18, 28, 255))
    d.ellipse([x - q, y - q, x + q, y + q], fill=(*colour, 255))
im = im.resize((SIZE, SIZE), Image.LANCZOS)
im.save("resources/icon.png")
im.save("resources/icon.ico", sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
