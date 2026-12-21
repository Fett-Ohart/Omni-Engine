import re,subprocess,sys,bisect,collections,time
syms=[]
# usage: prof.py <link map> [samples]: xemu running with -s (gdb stub
# :1234); samples eip and the return addresses on the stack, by symbol.
# Link with -DCMAKE_EXE_LINKER_FLAGS=-map:<file> for the map.
for l in open(sys.argv[1]):
    m=re.match(r'\s+0001:[0-9a-f]+\s+(\S+)\s+([0-9a-f]{16})\s+(\S+)',l)
    if m: syms.append((int(m.group(2),16),m.group(1),m.group(3)))
syms.sort(); keys=[s[0] for s in syms]
def sym(a):
    if a>=0x80000000: return 'KERNEL'
    i=bisect.bisect_right(keys,a)-1
    return f'{syms[i][1]} ({syms[i][2]})' if i>=0 else hex(a)
n=int(sys.argv[2]) if len(sys.argv)>2 else 30
cnt=collections.Counter(); stacks=collections.Counter()
for k in range(n):
    out=subprocess.run(['timeout','15','gdb','-q','-batch','-ex','set pagination off','-ex','target remote localhost:1234','-ex','info registers eip ebp esp','-ex','x/400xw $esp','-ex','detach'],capture_output=True,text=True).stdout
    m=re.search(r'eip\s+0x([0-9a-f]+)',out)
    if not m: continue
    e=int(m.group(1),16); cnt[sym(e)]+=1
    # scan stack words for return addresses in text
    words=[int(w,16) for w in re.findall(r'0x([0-9a-f]{8})',out.split('x/400xw')[-1] if 'x/400xw' in out else out)[3:]]
    callers=[sym(w) for w in words if 0x11000<=w<0x11000+0x800000][:4]
    stacks[(sym(e),)+tuple(callers)]+=1
    time.sleep(0.5)
for s,c in cnt.most_common(): print(c,s)
print('---')
for s,c in stacks.most_common(8): print(c,' <- '.join(s))
