#!/usr/bin/env python3
"""Holds the functions of rsx-cgc, the free Cg compiler, against plain maths.

    tools/ps3/check-builtins.py [path of rsx-cgc]

Each function is compiled as a program of its own, for one to four numbers at
once, and worked out with run-shader.py. Exit code 1: one that isn't KNOWN is
wrong. Known, and avoided by run-shader.py's own check: a choice straight into
the finished colour, (a > b) ? a : b, loses its second half.
"""
import importlib.util, math, os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("run_shader", os.path.join(HERE, "run-shader.py"))
shader = importlib.util.module_from_spec(spec)
spec.loader.exec_module(shader)

VALUES = dict(a=[-1.3, .7, 2.2, -.4], b=[.9, -1.1, 1.7, .3], p=[.35, 1.6, 2.4, .8], q=[2.2, .5, 1.3, 3.1], s=[.2, -.6, .9, .45])
KNOWN = ("(a<b)?a:b", "(a>b)?a:b")
EACH = """abs(a) floor(a) ceil(a) frac(a) sign(a) saturate(a) sin(a) cos(a) tan(a) exp(a) exp2(a) sqrt(p) rsqrt(p) log(p) log2(p) atan(a)
asin(s) acos(s) min(a,b) max(a,b) step(a,b) (a<b)?a:b (a>b)?a:b a/p fmod(a,p) atan2(a,b) pow(p,q) pow(p,3.0) pow(p,0.45) a*b+p lerp(a,b,s)
lerp(a,b,0.25) smoothstep(-1,2,a) clamp(a,-0.5,0.5) 1-a*b exp(-p)*a a*a*a 1/p""".split()


def saturate(x):
    return min(max(x, 0), 1)


def smoothstep(low, high, x):
    t = saturate((x - low) / (high - low))
    return t * t * (3 - 2 * t)


PLAIN = dict(abs=abs, floor=math.floor, ceil=math.ceil, frac=lambda x: x - math.floor(x), sign=lambda x: (x > 0) - (x < 0), saturate=saturate, sin=math.sin, cos=math.cos,
             tan=math.tan, exp=math.exp, exp2=lambda x: 2 ** x, sqrt=math.sqrt, rsqrt=lambda x: 1 / math.sqrt(x), log=math.log, log2=math.log2, atan=math.atan, asin=math.asin,
             acos=math.acos, min=min, max=max, step=lambda x, y: float(y >= x), fmod=math.fmod, atan2=math.atan2, pow=pow, lerp=lambda x, y, t: x + (y - x) * t,
             smoothstep=smoothstep, clamp=lambda x, low, high: min(max(x, low), high))


def plain(words, k):
    names = dict(PLAIN, **{n: v[k] for n, v in VALUES.items()})
    if "?" in words:
        test, rest = words.split("?")
        yes, no = rest.split(":")
        words = yes if eval(test, names) else no
    return float(eval(words, names))


def dot(x, y):
    return sum(i * j for i, j in zip(x, y))


def tests():
    """How many numbers go in, the words, and what should come out."""
    for wide in (1, 2, 3, 4):
        for words in EACH:
            yield wide, words, [plain(words, k) for k in range(wide)]
    for wide in (2, 3, 4):
        a, b = VALUES["a"][:wide], VALUES["b"][:wide]
        size = math.sqrt(dot(a, a))
        yield wide, "dot(a,b)", [dot(a, b)]
        yield wide, "length(a)", [size]
        yield wide, "distance(a,b)", [math.dist(a, b)]
        yield wide, "normalize(a)", [x / size for x in a]
        yield wide, "all(a>b)?1.0:0.0", [float(all(x > y for x, y in zip(a, b)))]
        yield wide, "any(a>b)?1.0:0.0", [float(any(x > y for x, y in zip(a, b)))]
    a, b = VALUES["a"][:3], VALUES["b"][:3]
    n = [x / math.sqrt(dot(b, b)) for x in b]
    d = dot(n, a)
    yield 3, "cross(a,b)", [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
    yield 3, "reflect(a,normalize(b))", [x - 2 * d * y for x, y in zip(a, n)]
    under = 1 - .49 * (1 - d * d)
    yield 3, "refract(a,normalize(b),0.7)", [.7 * x - (.7 * d + math.sqrt(under)) * y if under > 0 else 0 for x, y in zip(a, n)]


def main():
    cgc = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.environ.get("PS3DEV", "/usr/local/ps3dev"), "bin", "rsx-cgc")
    many = wrong = known = 0
    inputs = {"TEX%d" % k: v for k, v in enumerate(VALUES.values())}
    with tempfile.TemporaryDirectory() as out:
        for wide, words, want in tests():
            many += 1
            kind, result = ("float%s" % (w if w > 1 else "") for w in (wide, len(want)))
            given = " ".join("%s %s = %s_.%s;" % (kind, n, n, "xyzw"[:wide]) for n in VALUES)
            colour = {1: "float4(r, 0, 0, 1)", 2: "float4(r, 0, 1)", 3: "float4(r, 1)", 4: "r"}[len(want)]
            head = ", ".join("float4 %s_ : TEXCOORD%d" % (n, k) for k, n in enumerate(VALUES))
            with open(os.path.join(out, "one.fcg"), "w") as f:
                f.write("float4 main(%s) : COLOR { %s %s r = %s; return %s; }\n" % (head, given, result, words, colour))
            made = subprocess.run([cgc, "-quiet", "-profile", "rsx_fp", "one.fcg"], cwd=out, capture_output=True, text=True)
            got, why = [], "is not compiled"
            if made.returncode == 0 and made.stdout:
                with open(os.path.join(out, "one.txt"), "w") as f:
                    f.write(made.stdout)
                try:
                    got = shader.run(os.path.join(out, "one.txt"), inputs, {}, None)["COLR"][:len(want)]
                    why = "gives " + " ".join("%.3f" % x for x in got)
                except Exception as e:
                    why = "can't be worked out: %s" % e
            if len(got) == len(want) and all(abs(x - y) < .02 * max(1, abs(y)) for x, y in zip(got, want)):
                continue
            if words in KNOWN:
                known += 1
                continue
            wrong += 1
            print("%d numbers, %-28s %s, not %s" % (wide, words, why, " ".join("%.3f" % x for x in want)))
    print("%d tests, %d wrong, and %d of a kind that is known" % (many, wrong, known))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
