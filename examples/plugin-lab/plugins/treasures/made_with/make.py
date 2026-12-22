#!/usr/bin/env python3
"""Makes the treasures plugin's own models, picture and sounds from nothing.

    python3 make.py          (needs numpy and Pillow)

Any program that saves a .glb, a .png and a .wav does as well; this one is here
so that everything in the plugin can be changed and made again.
"""
import io
import json
import math
import struct
import wave
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = Path(__file__).resolve().parent.parent


# ------------------------------------------------------------------ a .glb
class Glb:
    """Just enough of glTF: meshes, colors, one picture each, clips that turn."""

    def __init__(self):
        self.data = b""
        self.doc = {"asset": {"version": "2.0", "generator": "treasures/made_with/make.py"}, "scene": 0,
                    "scenes": [{"nodes": []}], "nodes": [], "meshes": [], "materials": [], "accessors": [],
                    "bufferViews": [], "buffers": [], "animations": []}

    def _bytes(self, raw):
        while len(self.data) % 4:
            self.data += b"\0"
        self.doc["bufferViews"].append({"buffer": 0, "byteOffset": len(self.data), "byteLength": len(raw)})
        self.data += raw
        return len(self.doc["bufferViews"]) - 1

    def _numbers(self, a, kind):
        a = np.asarray(a, np.float32)
        flat = a.reshape(len(a), -1)
        self.doc["accessors"].append({"bufferView": self._bytes(a.tobytes()), "componentType": 5126, "count": len(a),
                                      "type": kind, "min": flat.min(0).tolist(), "max": flat.max(0).tolist()})
        return len(self.doc["accessors"]) - 1

    def material(self, name, color=(1, 1, 1), picture=None):
        # Colors here are as on the screen; the file wants them as light.
        pbr = {"baseColorFactor": [c ** 2.2 for c in color] + [1], "metallicFactor": 0, "roughnessFactor": 1}
        if picture is not None:
            b = io.BytesIO()
            picture.save(b, "PNG")
            self.doc.setdefault("images", []).append({"bufferView": self._bytes(b.getvalue()), "mimeType": "image/png"})
            self.doc.setdefault("textures", []).append({"source": len(self.doc["images"]) - 1})
            pbr["baseColorTexture"] = {"index": len(self.doc["textures"]) - 1}
        self.doc["materials"].append({"name": name, "pbrMetallicRoughness": pbr})
        return len(self.doc["materials"]) - 1

    def node(self, name, parts, at=(0, 0, 0)):
        """parts: (material, triangles as corners, normals, uv)"""
        mesh = [{"attributes": {"POSITION": self._numbers(p, "VEC3"), "NORMAL": self._numbers(n, "VEC3"),
                                "TEXCOORD_0": self._numbers(uv, "VEC2")}, "material": m} for m, p, n, uv in parts]
        self.doc["meshes"].append({"name": name, "primitives": mesh})
        self.doc["nodes"].append({"name": name, "mesh": len(self.doc["meshes"]) - 1, "translation": list(at)})
        self.doc["scenes"][0]["nodes"].append(len(self.doc["nodes"]) - 1)
        return len(self.doc["nodes"]) - 1

    def clip(self, name, node, axis, keys):
        """keys: (seconds, degrees)"""
        turns = [[axis[k] * math.sin(math.radians(d) / 2) for k in range(3)] + [math.cos(math.radians(d) / 2)] for _, d in keys]
        self.doc["animations"].append({"name": name, "samplers": [{"input": self._numbers([[t] for t, _ in keys], "SCALAR"),
                                                                   "output": self._numbers(turns, "VEC4")}],
                                       "channels": [{"sampler": 0, "target": {"node": node, "path": "rotation"}}]})

    def save(self, path):
        while len(self.data) % 4:
            self.data += b"\0"
        self.doc["buffers"] = [{"byteLength": len(self.data)}]
        text = json.dumps(self.doc, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        path.write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(self.data)) +
                         struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(self.data), b"BIN\0") + self.data)


# ---------------------------------------------------------------- shapes
def box(x0, y0, z0, x1, y1, z1, tile=0.5):
    p, n, uv = [], [], []
    for axis in range(3):
        for side in (0, 1):
            a, b = [k for k in range(3) if k != axis]
            if axis == 1:
                a, b = 0, 2  # planks run along x
            elif axis == 0:
                a, b = 2, 1
            lo, hi = (x0, y0, z0), (x1, y1, z1)
            quad = []
            for u, v in ((0, 0), (1, 0), (1, 1), (0, 1)):
                c = [0.0] * 3
                c[axis] = (lo, hi)[side][axis]
                c[a], c[b] = (lo, hi)[u][a], (lo, hi)[v][b]
                quad.append(c)
            normal = [0.0] * 3
            normal[axis] = 1.0 if side else -1.0
            for k in (0, 1, 2, 0, 2, 3):
                p.append(quad[k]), n.append(normal), uv.append([quad[k][a] / tile, -quad[k][b] / tile])
    return p, n, uv


def arch(x0, x1, deep, high, cy, cz, tile=0.5, sides=14):
    """A lid: half a barrel from x0 to x1."""
    p, n, uv = [], [], []
    at = lambda k: (math.pi * k / sides)
    point = lambda a: (cy + math.sin(a) * high, cz + math.cos(a) * deep)
    for k in range(sides):
        a, b = at(k), at(k + 1)
        (ya, za), (yb, zb) = point(a), point(b)
        na, nb = [np.array([0, math.sin(t) / high, math.cos(t) / deep]) for t in (a, b)]
        na, nb = (na / np.linalg.norm(na)).tolist(), (nb / np.linalg.norm(nb)).tolist()
        va, vb = a * deep / tile, b * deep / tile
        for x, y, z, m, v in ((x0, ya, za, na, va), (x1, ya, za, na, va), (x1, yb, zb, nb, vb), (x0, ya, za, na, va), (x1, yb, zb, nb, vb), (x0, yb, zb, nb, vb)):
            p.append([x, y, z]), n.append(m), uv.append([x / tile, v])
        for x, m in ((x0, -1.0), (x1, 1.0)):  # its two ends
            for y, z in ((cy, cz), (ya, za), (yb, zb)):
                p.append([x, y, z]), n.append([m, 0.0, 0.0]), uv.append([z / tile, -y / tile])
    return p, n, uv


def both(*shapes):
    return tuple(sum((list(s[k]) for s in shapes), []) for k in range(3))


# --------------------------------------------------------------- the chest
def planks():
    rng = np.random.default_rng(5)
    size = 256
    img = np.zeros((size, size, 3), np.float32)
    for k in range(4):
        y0 = k * size // 4
        base = np.array([150, 98, 52]) * (0.88 + 0.24 * rng.random())
        y, x = np.mgrid[0:size // 4, 0:size].astype(np.float32)
        wave_ = 3 * np.sin(x * 2 * math.pi / size + k * 2) + 2 * np.sin(x * 4 * math.pi / size + k)
        grain = 0.05 * np.sin((y + wave_) * 0.9 + k) + 0.04 * np.sin((y + wave_) * 2.3 + 2 * k)
        edge = np.minimum(np.minimum(y, size // 4 - 1 - y) / 4, 1)
        img[y0:y0 + size // 4] = base * ((1 + grain) * (0.45 + 0.55 * edge))[..., None]
    return Image.fromarray(img.clip(0, 255).astype(np.uint8))


def chest():
    g = Glb()
    wood = g.material("wood", picture=planks())
    iron = g.material("iron", (0.36, 0.38, 0.44))
    gold = g.material("gold", (1.0, 0.78, 0.25))
    dark = g.material("inside", (0.16, 0.10, 0.07))
    w, d, h = 0.45, 0.28, 0.42
    t = 0.04
    walls = both(box(-w, 0.03, -d, w, h, -d + t), box(-w, 0.03, d - t, w, h, d), box(-w, 0.03, -d, -w + t, h, d), box(w - t, 0.03, -d, w, h, d))
    bands = both(*[box(x - 0.035, 0.0, -d - 0.015, x + 0.035, h, -d + 0.01) for x in (-0.3, 0.3)],
                 *[box(x - 0.035, 0.0, d - 0.01, x + 0.035, h, d + 0.015) for x in (-0.3, 0.3)],
                 box(-w - 0.015, 0, -d - 0.012, w + 0.015, 0.06, d + 0.012))
    rng = np.random.default_rng(3)
    heap = []
    for _ in range(46):  # what is in it
        x, z = rng.uniform(-w + 0.12, w - 0.12), rng.uniform(-d + 0.1, d - 0.1)
        y = 0.30 + 0.07 * (1 - (x / w) ** 2) * (1 - (z / d) ** 2) + rng.uniform(-0.01, 0.01)
        heap.append(tilted(disc(0.055, 0.014, 12), rng.uniform(-35, 35), rng.uniform(-35, 35), (x, y, z)))
    g.node("chest", [(wood, *walls), (iron, *bands), (dark, *box(-w + t, 0.03, -d + t, w - t, 0.28, d - t)), (gold, *both(*heap))])
    # The lid hangs on its back edge, so that turning it opens it.
    cy, cz = 0.0, d
    lid = both(arch(-w, w, d, 0.2, cy, cz), box(-w, -0.005, 0, w, 0.02, 2 * d))
    straps = both(*[arch(x - 0.035, x + 0.035, d + 0.015, 0.215, cy, cz) for x in (-0.3, 0.3)])
    lock = box(-0.06, -0.09, 2 * d - 0.005, 0.06, 0.05, 2 * d + 0.03)
    top = g.node("lid", [(wood, *lid), (iron, *straps), (gold, *lock)], (0, h, -d))
    g.clip("open", top, (1, 0, 0), [(0, 0), (0.12, 4), (0.55, -112), (0.72, -100), (0.9, -105)])
    g.clip("shut", top, (1, 0, 0), [(0, -105), (0.4, 0)])
    g.save(OUT / "chest.glb")


# ---------------------------------------------------------------- the coin
def disc(r, thick, sides=28):
    """Lies flat, its middle at 0."""
    p, n, uv = [], [], []
    for k in range(sides):
        a, b = (2 * math.pi * j / sides for j in (k, k + 1))
        ca, sa, cb, sb = math.cos(a), math.sin(a), math.cos(b), math.sin(b)
        for s in (-1.0, 1.0):
            for x, z in ((0, 0), (ca, sa), (cb, sb)):
                p.append([x * r, s * thick / 2, z * r]), n.append([0.0, s, 0.0]), uv.append([x / 2 + 0.5, z / 2 + 0.5])
        for x, y, z in ((ca, -1, sa), (cb, -1, sb), (cb, 1, sb), (ca, -1, sa), (cb, 1, sb), (ca, 1, sa)):
            p.append([x * r, y * thick / 2, z * r]), n.append([x, 0.0, z]), uv.append([0.02, 0.5])
    return p, n, uv


def tilted(shape, ax, az, at):
    ax, az = math.radians(ax), math.radians(az)
    rx = np.array([[1, 0, 0], [0, math.cos(ax), -math.sin(ax)], [0, math.sin(ax), math.cos(ax)]])
    rz = np.array([[math.cos(az), -math.sin(az), 0], [math.sin(az), math.cos(az), 0], [0, 0, 1]])
    m = (rz @ rx).T
    return (np.array(shape[0]) @ m + np.array(at)).tolist(), (np.array(shape[1]) @ m).tolist(), shape[2]


def coin_face(size, clear=False):
    s = size * 4
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0) if clear else (214, 152, 40, 255))
    d = ImageDraw.Draw(img)
    ring = lambda r, color: d.ellipse([s / 2 - r * s, s / 2 - r * s, s / 2 + r * s, s / 2 + r * s], fill=color)
    if clear:
        ring(0.49, (120, 74, 14, 255))
    ring(0.46, (246, 196, 66, 255)), ring(0.385, (206, 142, 34, 255)), ring(0.365, (250, 206, 84, 255))
    star = [(s / 2 + math.sin(math.pi * k / 5) * s * (0.27 if k % 2 == 0 else 0.115), s / 2 - math.cos(math.pi * k / 5) * s * (0.27 if k % 2 == 0 else 0.115)) for k in range(10)]
    d.polygon([(x + s * 0.012, y + s * 0.016) for x, y in star], fill=(184, 118, 22, 255))
    d.polygon(star, fill=(255, 232, 142, 255))
    return img.resize((size, size), Image.LANCZOS)


def coin():
    g = Glb()
    face = g.material("coin", picture=coin_face(128).convert("RGB"))
    p, n, uv = tilted(disc(0.17, 0.035), 90, 0, (0, 0, 0))
    node = g.node("coin", [(face, p, n, uv)], (0, 0.45, 0))
    g.clip("spin", node, (0, 1, 0), [(0, 0), (0.6, 90), (1.2, 180), (1.8, 270), (2.4, 360)])
    g.save(OUT / "coin.glb")
    coin_face(96, clear=True).save(OUT / "coin.png")


# ---------------------------------------------------------------- the sounds
RATE = 32000


def save(name, a, loud=0.7):
    a = np.asarray(a, np.float64)
    a[-400:] *= np.linspace(1, 0, 400)
    a = a / np.abs(a).max() * loud
    with wave.open(str(OUT / name), "wb") as f:
        f.setnchannels(1), f.setsampwidth(2), f.setframerate(RATE)
        f.writeframes((a * 32767).astype("<i2").tobytes())


def ring_(freq, seconds, fade):
    t = np.arange(int(seconds * RATE)) / RATE
    parts = ((1, 1, 1), (2.76, 0.35, 1.8), (5.4, 0.14, 3.2))  # a small bell
    return sum(a * np.sin(2 * math.pi * freq * m * t) * np.exp(-t * fade * f) for m, a, f in parts) * np.minimum(t * 900, 1)


def sounds():
    a = np.zeros(int(0.75 * RATE))
    for at, freq, much in ((0, 1318.5, 0.8), (0.075, 1975.5, 1)):
        r = ring_(freq, 0.6, 7) * much
        k = int(at * RATE)
        a[k:k + len(r)] += r[:len(a) - k]
    save("coin.wav", a)

    rng = np.random.default_rng(1)
    n = int(1.7 * RATE)
    t = np.arange(n) / RATE
    # The hinge: a rasp that rises, then the lid knocks, then coins.
    wobble = 90 + 60 * t + 14 * np.sin(2 * math.pi * 5 * t)
    phase = np.cumsum(wobble) / RATE
    rasp = (np.exp(-(phase % 1) * 9) - 0.11) * np.sin(2 * math.pi * 620 * t) * np.clip(t * 8, 0, 1) * np.clip((0.5 - t) * 8, 0, 1)
    knock = np.where(t > 0.5, np.exp(-(t - 0.5) * 38) * np.sin(2 * math.pi * 105 * (t - 0.5)), 0)
    click = np.where(t > 0.5, np.exp(-(t - 0.5) * 160), 0) * rng.normal(size=n) * 0.4
    a = rasp * 0.35 + knock + click
    for k, freq in enumerate((1046.5, 1318.5, 1568, 2093)):
        r = ring_(freq, 0.9, 5) * 0.5
        s = int((0.62 + 0.09 * k) * RATE)
        a[s:s + len(r)] += r[:n - s]
    save("open.wav", a)


chest(), coin(), sounds()
for f in ("chest.glb", "coin.glb", "coin.png", "coin.wav", "open.wav"):
    print(f, (OUT / f).stat().st_size)
