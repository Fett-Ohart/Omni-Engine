#!/usr/bin/env python3
"""Checks xsdk's shader compiler (docs/xbox360-target.md, "The Modern look").

    python3 tools/xbox360/check_builtins.py <xsdk folder> [glslang]

Compiles each HLSL function we may use, with one to four numbers, runs it on
xsdk's own simulator and compares it with numpy. fmod is wrong for negative
numbers in glslang itself, so it is not among them.
"""
import math
import random
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

if len(sys.argv) < 2:
    sys.exit(__doc__)
XSDK = Path(sys.argv[1]).resolve()
GLSLANG = sys.argv[2] if len(sys.argv) > 2 else "glslang"
sys.path[:0] = [str(XSDK / "tools"), str(XSDK / "xenos-toolchain")]
import build_shaders  # noqa: E402
import xsc.native as native  # noqa: E402
from xasm.program import XSDK_REGISTERS  # noqa: E402
from xdis import simulate  # noqa: E402


def sat(x):
    return np.clip(x, 0, 1)


def smooth(a, b, x):
    t = sat((x - a) / (b - a))
    return t * t * (3 - 2 * t)


def dot(a, b):
    return np.sum(a * b)


def size(a):
    return math.sqrt(dot(a, a))


# The function of a, b and c in HLSL, then in Python. "1" gives one number whatever goes in.
CASES = [
    ("length(a)", lambda a, b, c: size(a), True),
    ("distance(a,b)", lambda a, b, c: size(a - b), True),
    ("dot(a,b)", lambda a, b, c: dot(a,b), True),
    ("normalize(a)", lambda a, b, c: a/size(a), False),
    ("reflect(a,b)", lambda a, b, c: a-2*dot(b,a)*b, False),
    ("pow(abs(a),abs(b))", lambda a, b, c: abs(a)**abs(b), False),
    ("pow(abs(a),2.5)", lambda a, b, c: abs(a)**2.5, False),
    ("exp(a)", lambda a, b, c: np.exp(a), False),
    ("exp2(a)", lambda a, b, c: 2**a, False),
    ("log(abs(a))", lambda a, b, c: np.log(abs(a)), False),
    ("log2(abs(a))", lambda a, b, c: np.log2(abs(a)), False),
    ("sqrt(abs(a))", lambda a, b, c: np.sqrt(abs(a)), False),
    ("rsqrt(abs(a))", lambda a, b, c: 1/np.sqrt(abs(a)), False),
    ("sin(a)", lambda a, b, c: np.sin(a), False),
    ("cos(a)", lambda a, b, c: np.cos(a), False),
    ("floor(a)", lambda a, b, c: np.floor(a), False),
    ("ceil(a)", lambda a, b, c: np.ceil(a), False),
    ("frac(a)", lambda a, b, c: a-np.floor(a), False),
    ("abs(a)", lambda a, b, c: abs(a), False),
    ("sign(a)", lambda a, b, c: np.sign(a), False),
    ("min(a,b)", lambda a, b, c: np.minimum(a,b), False),
    ("max(a,b)", lambda a, b, c: np.maximum(a,b), False),
    ("clamp(a,-0.5,0.7)", lambda a, b, c: np.clip(a,-.5,.7), False),
    ("saturate(a)", lambda a, b, c: sat(a), False),
    ("step(a,b)", lambda a, b, c: (b>=a)*1.0, False),
    ("step(0.3,b)", lambda a, b, c: (b>=.3)*1.0, False),
    ("smoothstep(0.7,-0.2,a)", lambda a, b, c: smooth(.7,-.2,a), False),
    ("smoothstep(b,b+0.5,a)", lambda a, b, c: smooth(b,b+.5,a), False),
    ("lerp(a,b,c)", lambda a, b, c: a+(b-a)*c, False),
    ("lerp(a,b,c.x)", lambda a, b, c: a+(b-a)*c[0], False),
    ("lerp(a,b,pow(abs(c.x),0.45))", lambda a, b, c: a+(b-a)*abs(c[0])**.45, False),
    ("lerp(a,b,length(c))", lambda a, b, c: a+(b-a)*size(c), False),
    ("lerp(a,b,exp2(c.x))", lambda a, b, c: a+(b-a)*2**c[0], False),
    ("lerp(a,b,smoothstep(0.7,-0.2,c.x))", lambda a, b, c: a+(b-a)*smooth(.7,-.2,c[0]), False),
    ("a*sin(c.x)", lambda a, b, c: a*math.sin(c[0]), False),
    ("a*sqrt(abs(c.x))", lambda a, b, c: a*math.sqrt(abs(c[0])), False),
    ("a*step(0.1,c.x)", lambda a, b, c: a*(c[0]>=.1), False),
    ("a*max(c.x,0.1)", lambda a, b, c: a*max(c[0],.1), False),
    ("a*frac(c.x)", lambda a, b, c: a*(c[0]-math.floor(c[0])), False),
    ("a*pow(abs(c.x),2.0)*pow(abs(b),3.0)", lambda a, b, c: a*c[0]**2*abs(b)**3, False),
    ("a/b", lambda a, b, c: a/b, False),
    ("a/c.x", lambda a, b, c: a/c[0], False),
    ("c.x/a", lambda a, b, c: c[0]/a, False),
    ("(a.x>b.x)?a:b", lambda a, b, c: a if a[0]>b[0] else b, False),
    ("asin(a*0.45)", lambda a, b, c: np.arcsin(a*.45), False),
    ("acos(a*0.45)", lambda a, b, c: np.arccos(a*.45), False),
    ("a-length(b)*c", lambda a, b, c: a-size(b)*c, False),
]


def expected(given, n):
    v = np.atleast_1d(np.array(given, float))
    return np.array([v[min(i, len(v) - 1)] for i in range(4)])


def check(case):
    (hlsl, python, single), n, folder, number = case
    kind = "float" if n == 1 else f"float{n}"
    lanes = "xyzw"[:n]
    if n == 1:
        hlsl = re.sub(r"\b([abc])\.x\b", r"\1", hlsl)
    wide = "float4(r, r, r, r)" if single or n == 1 else "r." + (lanes + lanes[-1] * 4)[:4]
    source = Path(folder) / f"case{number}_ps.hlsl"
    source.write_text(
        "void main(float4 p : TEXCOORD0, float4 q : TEXCOORD1, float4 s : TEXCOORD2, out float4 o : COLOR) {\n"
        f"  {kind} a = p.{lanes}, b = q.{lanes}, c = s.{lanes};\n"
        f"  {'float' if single else kind} r = {hlsl};\n  o = {wide};\n}}\n")
    spirv = build_shaders.spirv_of(GLSLANG, source, Path(tempfile.mkdtemp(dir=folder)))
    program, needs, _ = native.compile_spirv(spirv, XSDK_REGISTERS.pixel, XSDK_REGISTERS.vertex, optimize=True)
    used = [i for i, x in enumerate("abc") if re.search(rf"\b{x}\b", hlsl)]  # unused ones take no register
    dice = random.Random(5)
    for _ in range(24):
        values = [[dice.uniform(-2, 2) for _ in range(4)] for _ in range(3)]
        constants = {i: [dice.uniform(-2, 2) for _ in range(4)] for i in range(256)}
        for need in needs:
            if len(need) == 2 and isinstance(need[0], int):
                constants[need[0]] = list(need[1])
        got = np.array(simulate.run(program, {r: list(values[i]) for r, i in enumerate(used)}, constants).exports[0])
        want = expected(python(*(np.array(v[:n]) for v in values)), n)
        if not np.max(np.abs(got - want) / (1 + np.abs(want))) < 2e-3:
            return f"{hlsl} of {kind}: {np.round(got, 3)} instead of {np.round(want, 3)}"
    return None


with tempfile.TemporaryDirectory() as work:
    cases = [(c, n, work) for c in CASES for n in (1, 2, 3, 4) if n > 1 or not c[0].startswith(("normalize", "reflect"))]
    with ThreadPoolExecutor(4) as pool:
        wrong = [w for w in pool.map(check, [(*c, k) for k, c in enumerate(cases)]) if w]
print(f"{len(cases)} checked, {len(wrong)} wrong", *wrong, sep="\n")
sys.exit(1 if wrong else 0)
