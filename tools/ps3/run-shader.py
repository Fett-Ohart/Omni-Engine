#!/usr/bin/env python3
"""Works out one dot of a PS3 fragment program on this computer.

    tools/ps3/run-shader.py [path of rsx-cgc]

rsx-cgc, the free Cg compiler of PSL1GHT, can put one value over another in
programs of a few hundred steps. Nothing complains: the ground is just black
where the sun shines. So this compiles the programs for the dark, snow and rain
(ps3_m_special*.fcg), and without any dark, snow or rain each has to come to the
same colour as the ordinary program it is made from. Another fault of its own: a
choice, (a > b) ? a : b, straight into the finished colour loses its second
half. So no program may write part of anything only under a condition before it
was written at all. Run it after every change to vendor/tyra/ps3/shaders. Exit
code 1: something is wrong. check-builtins.py tries the compiler's own functions.
"""
import glob, math, os, re, subprocess, sys, tempfile


def lost(listing):
    """The orders that write something under a condition which was never written before."""
    done, bad = set(), []
    for line in listing.splitlines():
        m = re.match(r"[A-Z]\w*\s+(o\[\w+\]|R\d+)(?:\.([xyzw]+))?(\(\w+(?:\.\w+)?\))?,", line)
        if m:
            parts = {(m[1], k) for k in m[2] or "xyzw"}
            if m[3] and not parts <= done:
                bad.append(line.strip())
            done |= parts
    return bad


def run(path,inp,uni,tex,trace=None):
    names={};C={}
    R={};CC=[0,0,0,0];code=[]
    for l in open(path):
        l=l.strip()
        m=re.match(r'#var float\d? (\S+) :.*c\[(\d+)\]',l)
        if m: names[int(m[2])]=m[1];continue
        m=re.match(r'#const c\[(\d+)\] = (.*)',l)
        if m: v=[float(x) for x in m[2].split()];C[int(m[1])]=v+[0]*(4-len(v));continue
        if not l or l[0] in '#!' or l.startswith(('TEMP','OPTION','END','FENCB','FENCT','SHORT')):continue
        code.append(l.rstrip(';'))
    for k,n in names.items(): C[k]=list(uni.get(n.replace('main.',''),[0,0,0,0]))
    def comp(s): return ['xyzw'.index(c) for c in s]
    def src(s):
        s=s.strip();neg=s.startswith('-');s=s.lstrip('-');ab=s.startswith('|')
        s=s.strip('|')
        m=re.match(r'([a-zA-Z]+)(?:\[(\w+)\]|(\d+))?(?:\.([xyzw]+))?$',s)
        kind,i,n,sw=m[1],m[2],m[3],m[4] or 'xyzw'
        if kind=='R': v=R.setdefault(int(n),[0]*4)
        elif kind=='c': v=C[int(i)]
        elif kind in 'fg': v=inp[i]
        else: raise Exception(s)
        ix=comp(sw);ix=ix+[ix[-1]]*(4-len(ix))
        o=[v[k] for k in ix]
        if ab:o=[abs(x) for x in o]
        return [-x for x in o] if neg else o
    for l in code:
        op,rest=l.split(None,1)
        parts=op.split('_');b=parts[0];mods=parts[1:]
        a=[x.strip() for x in re.split(r',\s*(?![^\[]*\])',rest)]
        d=a[0];cond=None
        m=re.search(r'\((\w+)\.?(\w*)\)',d)
        if m: cond=(m[1],m[2] or 'xyzw');d=d[:m.start()].strip()
        cc=False
        if b.endswith('C') and b[:-1] in('SLT','SGT','SGE','SEQ','SNE','SLE','MOV','ADD','MUL','MAD','MAX','MIN'):cc=True;b=b[:-1]
        if b=='KIL':continue
        s=[src(x) for x in a[1:] if not x.startswith(('texture','2D'))] if b not in('TEX','TXP','TXD') else [src(a[1])]
        f=lambda g:[g(*t) for t in zip(*s)]
        if b in('MOV',):v=s[0]
        elif b=='ADD':v=f(lambda x,y:x+y)
        elif b=='MUL':v=f(lambda x,y:x*y)
        elif b=='MAD':v=f(lambda x,y,z:x*y+z)
        elif b in('DP3','DP4','DP2'):
            n=int(b[2]);v=[sum(s[0][k]*s[1][k] for k in range(n))]*4
        elif b=='MAX':v=f(max)
        elif b=='MIN':v=f(min)
        elif b=='SGE':v=f(lambda x,y:float(x>=y))
        elif b=='SGT':v=f(lambda x,y:float(x>y))
        elif b=='SLT':v=f(lambda x,y:float(x<y))
        elif b=='SLE':v=f(lambda x,y:float(x<=y))
        elif b=='FRC':v=[x-math.floor(x) for x in s[0]]
        elif b=='FLR':v=[math.floor(x) for x in s[0]]
        elif b=='DIV':v=[x/s[1][0] if s[1][0] else float('nan') for x in s[0]]
        elif b=='DIVSQ':v=[x/math.sqrt(s[1][0]) if s[1][0]>0 else (0. if x==0 else float('nan')) for x in s[0]]
        elif b=='RCP':v=[1/s[0][0] if s[0][0] else float('inf')]*4
        elif b=='RSQ':v=[1/math.sqrt(abs(s[0][0]))]*4
        elif b=='LG2':v=[math.log2(s[0][0]) if s[0][0]>0 else -128.]*4
        elif b=='EX2':v=[2**s[0][0]]*4
        elif b=='NRM':
            q=math.sqrt(sum(x*x for x in s[0][:3])) or 1;v=[x/q for x in s[0]]
        elif b in('TEX','TXP','TXL','TXB','TXD'):v=tex(a[2] if len(a)>2 else '',s[0])
        elif b in('DDX','DDY'):v=[.003,.002,.004,0] if b=='DDX' else [.001,-.003,.002,0]
        elif b=='LRP':v=f(lambda t,x,y:t*x+(1-t)*y)
        elif b=='SIN':v=[math.sin(s[0][0])]*4
        elif b=='COS':v=[math.cos(s[0][0])]*4
        else:raise Exception(l)
        for m in mods:
            if m[0]=='M' and m[1:].isdigit():v=[x*int(m[1:]) for x in v]
            elif m[0]=='D' and m[1:].isdigit():v=[x/int(m[1:]) for x in v]
        if 'SAT' in mods:v=[min(max(x,0),1) for x in v]
        m=re.match(r'(R(?=\d)|RC|o)(\d*)(?:\[(\w+)\])?(?:\.([xyzw]+))?$',d)
        if not m:raise Exception(l)
        mask=comp(m[4] or 'xyzw')
        where=CC if m[1]=='RC' else R.setdefault(int(m[2]) if m[1]=='R' else m[3],[0]*4)
        test={'GT':lambda x:x>0,'LT':lambda x:x<0,'EQ':lambda x:x==0,'NE':lambda x:x!=0,'GE':lambda x:x>=0,'LE':lambda x:x<=0}
        cs=None
        if cond:
            q=comp(cond[1]);cs=q+[q[-1]]*(4-len(q))
        old=list(CC)
        for k in mask:
            if cond and not test[cond[0]](old[cs[k]]):continue
            where[k]=v[k]
            if cc:CC[k]=v[k]
        if trace:trace(l,where)
    return R


def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    shaders = os.path.join(root, "vendor", "tyra", "ps3", "shaders")
    cgc = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.environ.get("PS3DEV", "/usr/local/ps3dev"), "bin", "rsx-cgc")
    values = dict(uFlat=[.52, .6, .86, 0], uTiles=[10, 40, 0, .0006], uSecond=[.1, -.1, .7, .25], uThird=[.05, -.05, .25, .7],
                  uDeep=[1, 0, 1, 0], uSunColor=[3, 2.6, 2, 1 / 1024], uLow=[.34, .36, .2, 150], uSun=[.4, .7, .59, 1],
                  uHorizon=[.6, .7, .8, .35], uHigh=[.6, .7, .9, 0], uTop=[.2, .4, .8, 5], uEye=[0, 3, -8, -5],
                  uWorld=[1 / 512, 256, 0, 0], uYear=[0, 0, 0, 0], uSurface=[1, 0, 0, 0], uShine=[1, 0, 0, 0], uWeather=[0, .001, 0, 0], uSoil=[0, 0, 0, 0])
    for k in range(8):
        values["uDark[%d]" % k] = [0, 0, 0, 1]
    values["uDarkHow[0]"] = values["uDarkHow[1]"] = [1, 1, 1, 1]
    inputs = dict(WPOS=[100.5, 50.5, .5, 1], TEX0=[2, 0, 3, 14.], TEX1=[.02, 1, .03, 0], TEX2=[.3, .3, 0, 0], TEX3=[1, 1, 1, 1], TEX4=[.1, .1, .5, 1],
                  TEX5=[.1, .2, .3, .4], TEX6=[0, 0, 0, 1], TEX7=[0, 0, 0, 0])
    # The last two also shine, so they are held against the program that does.
    pairs = [("ps3_m_land", "ps3_m_special_land"), ("ps3_m_grass", "ps3_m_special_grass"), ("ps3_m_leaves", "ps3_m_special_leaves"), ("ps3_m_stand", "ps3_m_special_stand"),
             ("ps3_m_detail", "ps3_m_special"), ("ps3_m_detail", "ps3_m_worn"),
             ("ps3_m_shiny", "ps3_m_shiny_round"), ("ps3_m_detail", "ps3_m_detail_round"), ("ps3_m_detail", "ps3_m_special_round")]
    wrong = 0
    with tempfile.TemporaryDirectory() as out:
        def listing(name):
            path = os.path.join(out, name + ".txt")
            with open(path, "w") as f:
                subprocess.run([cgc, "-quiet", "-profile", "rsx_fp", name + ".fcg"], cwd=shaders, stdout=f, check=True)
            return path
        for path in sorted(glob.glob(os.path.join(shaders, "*.fcg"))):
            name = os.path.basename(path)[:-4]
            bad = lost(open(listing(name)).read())
            wrong += len(bad)
            for line in bad:
                print("%-22s written only under a condition: %s" % (name, line))
        for plain, special in pairs:
            paths = listing(plain), listing(special)
            for sun in (0, .5, 1):
                def picture(unit, at):
                    if "[1]" in unit:
                        return [sun] * 4
                    if "[5]" in unit:
                        return [-9, 1, 0, 0]
                    return [.5, .5, 1, 1] if "[3]" in unit else [.5, .5, .5, 1]
                a, b = (run(p, inputs, values, picture)["COLR"] for p in paths)
                fine = all(abs(x - y) < .02 for x, y in zip(a[:3], b[:3]))
                wrong += not fine
                print("%-22s sun %.1f  %s  %s  %s" % (special, sun, " ".join("%.3f" % x for x in a[:3]), " ".join("%.3f" % x for x in b[:3]), "ok" if fine else "DIFFERS"))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
