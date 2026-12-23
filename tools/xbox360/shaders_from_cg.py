#!/usr/bin/env python3
"""The modern look's programs for the Xbox 360, out of the PS3's.

Both graphics chips are of one age and one kind, so vendor/tyra/ps3/shaders/ps3_m_*.vcg and .fcg are the one source for
both: the numbers of the look are written once. Those are Cg; the 360's shader compiler reads HLSL, its near twin. This
puts the includes and #ifdefs of each program in place (with XBOX360 defined) and turns what differs around:

- the values a program asks for (uniform) stand before main(), not among its arguments;
- TEXUNIT3 is register(s3), WPOS is VPOS, and a constant's own place (C256) is left to the compiler;
- depth goes from 0 to 1 instead of from -1 to 1 (the shadow maps' does already);
- programs that draw one thing many times over (grass, and all named _many) say so: they read its number;
- loops are written out;
- "line" is a word of HLSL's own, a joint's number has to be a whole one, and atan2 is spelled out below.

    shaders_from_cg.py --output <folder> <program.vcg|.fcg>...

writes <name>_vs.hlsl or <name>_ps.hlsl for each.
"""

import argparse
import re
import subprocess
from pathlib import Path


# xost knows the arc tangent of -1..1 only, and not atan2.
ATAN2 = """float atan2_(float y, float x) {
  float a = abs(x), b = abs(y), t = min(a, b) / max(max(a, b), 1e-9), s = t * t;
  float r = t * (0.99997726 + s * (-0.33262347 + s * (0.19354346 + s * (-0.11643287 + s * (0.05265332 - s * 0.01172120)))));
  r = b > a ? 1.57079633 - r : r;
  r = x < 0.0 ? 3.14159265 - r : r;
  return y < 0.0 ? -r : r;
}
"""


def arguments(text):
    """The parts of an argument list, split at the commas that are not inside brackets."""
    parts, depth, start = [], 0, 0
    for i, c in enumerate(text):
        depth += c in "([{"
        depth -= c in ")]}"
        if c == "," and depth == 0:
            parts.append(text[start:i])
            start = i + 1
    parts.append(text[start:])
    return [" ".join(p.split()) for p in parts if p.strip()]


def unrolled(text):
    """Every counted loop written out: not every glslang makes a loop of them that xost takes."""
    # The last one first, so that a loop in a loop is written out before the one around it.
    while found := list(re.finditer(r"for \(int (\w+) = 0; \1 < (\d+); \1\+\+\)\s*", text)):
        loop = found[-1]
        start = end = loop.end()
        if text[start] == "{":
            depth, end = 1, start + 1
            while depth:
                depth += {"{": 1, "}": -1}.get(text[end], 0)
                end += 1
        else:
            end = text.index(";", start) + 1
        body = text[start:end]
        text = text[:loop.start()] + "{" + "\n".join(re.sub(rf"\b{loop[1]}\b", str(k), body) for k in range(int(loop[2]))) + "}" + text[end:]
    return text


def turned(source):
    text = subprocess.run(["cpp", "-P", "-undef", "-nostdinc", "-DXBOX360", "-DJOINT_ROWS=159", str(source)], check=True, capture_output=True,
                          text=True).stdout
    text = re.sub(r"\s*:\s*TEXUNIT(\d+)", r" : register(s\1)", text)
    text = re.sub(r":\s*WPOS\b", ": VPOS", text)
    text = re.sub(r"\bline\b", "line_", text)
    text = re.sub(r"\buJoint\[(at\.[^\]]*)\]", r"uJoint[int(\1)]", text)
    text = unrolled(text)
    if "atan2" in text:
        text = ATAN2 + re.sub(r"\batan2\b", "atan2_", text)
    start = re.search(r"\bvoid\s+main\s*\(", text)
    depth, end = 1, start.end()
    while depth:
        depth += {"(": 1, ")": -1}.get(text[end], 0)
        end += 1
    kept, given = [], []
    for a in arguments(text[start.end():end - 1]):
        if a.startswith("uniform "):
            given.append(re.sub(r"\s*:\s*C\d+$", "", a) + ";")
        else:
            kept.append(a)
    # A program may name a value its includes have named already.
    before = text[:start.start()]
    named = set(re.findall(r"\b(u[A-Z]\w*)\b", " ".join(re.findall(r"uniform[^;]*;", before))))
    given = [g for g in given if re.search(r"\b(u[A-Z]\w*)", g).group(1) not in named]
    rest = text[end - 1:].rstrip()
    if source.suffix == ".vcg" and "shadow" not in source.stem:
        rest = rest[:-1] + "  oPos.z = (oPos.z + oPos.w) * 0.5;\n}"
    if source.suffix == ".vcg" and (source.stem.endswith("_grass") or source.stem.endswith("_many")):
        kept.append("int which : SV_InstanceID")
        rest = rest[:-1] + "  oPos.x += max(-float(which), 0.0);\n}"  # adds nothing: the number itself is not needed
    return before + "\n".join(given) + "\nvoid main(" + ", ".join(kept) + rest + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("sources", type=Path, nargs="+")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    for source in args.sources:
        name = source.stem + ("_vs" if source.suffix == ".vcg" else "_ps") + ".hlsl"
        (args.output / name).write_text(turned(source))


if __name__ == "__main__":
    main()
