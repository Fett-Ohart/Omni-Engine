#!/usr/bin/env python3
"""Holds models and pictures against the painterly look's rules 4 to 7
(docs/pc-style.md). The others need eyes.

    python3 tools/pc-style-check.py <file or folder>...

Reads .glb, .png and .jpg. Needs Pillow and numpy. Ends with 1 when something
breaks a rule ("no"); "look" is only worth a look.
"""
import io
import json
import os
import re
import struct
import sys

import numpy as np
from PIL import Image

STYLE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../vendor/tyra/pc/src/pc_style.hpp")
KINDS = re.findall(r'^\s*\{"(\w+)",\s*[\d.]+F', open(STYLE, encoding="utf-8").read(), re.M)
DARK, BRIGHT = 12, 245  # rule 7
DULL = 0.5              # rule 5: smoother than this shines
SHINY = ("polish", "iron", "steel", "gold", "horn", "eye", "gem", "glaz", "glass", "wet", "water", "mirror", "brass", "coin", "brew")


def tenths(picture):
    """The mean of the darkest and of the brightest tenth, for each channel.
    Where nothing is painted (clear, or the flat black between a model's
    pieces) doesn't count."""
    a = np.asarray(picture.convert("RGBA").resize((min(picture.width, 512), min(picture.height, 512)), Image.BOX)).reshape(-1, 4)
    a = a[(a[:, 3] > 127) & (a[:, :3].max(axis=1) > 2)][:, :3]
    if len(a) < 100:
        return None
    a = np.sort(a, axis=0)
    n = len(a) // 10
    return a[:n].mean(axis=0), a[-n:].mean(axis=0)


def picture(p, name, found):
    t = tenths(p)
    if t is None:
        return
    low, high = t
    # A deep red has hardly any blue: that is a colour, not black.
    if low.max() < DARK:
        found.append(("no", name, f"rule 7: goes to black (its darkest tenth is {low.max():.0f} of 255, {DARK} is the least)"))
    if high.min() > BRIGHT:
        found.append(("no", name, f"rule 7: goes to white (its brightest tenth is {high.min():.0f} of 255, {BRIGHT} is the most)"))


def model(path, found, others):
    data = open(path, "rb").read()
    if data[:4] != b"glTF":
        return found.append(("no", path, "is not a .glb file"))
    n = struct.unpack("<I", data[12:16])[0]
    doc = json.loads(data[20:20 + n])
    body = data[28 + n:]
    colours = set()
    for k, m in enumerate(doc.get("materials", [])):
        name = f"{path}: {m.get('name', f'material {k}')}"
        pbr = m.get("pbrMetallicRoughness", {})
        if "baseColorTexture" in pbr:
            colours.add(doc["textures"][pbr["baseColorTexture"]["index"]].get("source"))
        words = [w for w in re.split(r"[^a-z]+", m.get("name", "").lower()) if w]  # "dark wood", "iron_2"
        if "metallicRoughnessTexture" in pbr:
            continue  # its pictures decide, and one number can't be held against them
        metal, rough = pbr.get("metallicFactor", 1.0), pbr.get("roughnessFactor", 1.0)
        if 0.02 < metal < 0.88:
            found.append(("no", name, f"rule 6: half metal ({metal:.2f}); it is 0, or 0.9 and up"))
        if rough < DULL and metal < 0.88 and not any(w.startswith(SHINY) for w in words):
            found.append(("look", name, f"rule 5: shines (roughness {rough:.2f}) and is no metal, water, glass, gem or eye"))
        if words and not any(w in KINDS for w in words):
            others.setdefault(m["name"], set()).add(path)
    for k, i in enumerate(doc.get("images", [])):
        if k in colours and "bufferView" in i:
            v = doc["bufferViews"][i["bufferView"]]
            at = v.get("byteOffset", 0)
            picture(Image.open(io.BytesIO(body[at:at + v["byteLength"]])), f"{path}: picture {i.get('name', k)}", found)


def main():
    files = []
    for a in sys.argv[1:]:
        if os.path.isdir(a):
            files += [os.path.join(d, f) for d, _, names in os.walk(a) for f in names]
        else:
            files.append(a)
    files = sorted(f for f in files if f.lower().endswith((".glb", ".png", ".jpg", ".jpeg")))
    if not files:
        sys.exit(__doc__)
    found, others = [], {}
    for f in files:
        if f.lower().endswith(".glb"):
            model(f, found, others)
        elif not re.search(r"(normal|nor|rough|arm|mask|height|disp)[^/]*$", f.lower()):
            p = Image.open(f)
            if p.mode not in ("1", "L"):  # a mask, not a painting
                picture(p, f, found)
    for how, what, why in found:
        print(f"{how:5} {what}\n      {why}")
    if others:
        print("rule 4: named after no kind on the list, so say in the game which one each is made of:\n      "
              + ", ".join(f"{n} ({len(w)})" for n, w in sorted(others.items(), key=lambda o: -len(o[1]))))
    wrong = sum(h == "no" for h, _, _ in found)
    print(f"{len(files)} files: {wrong} against the rules, {len(found) - wrong} worth a look")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
