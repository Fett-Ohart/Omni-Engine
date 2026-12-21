"""New boot-logo sound takes without chimes (seeded, original synthesis).
Rune Paw (paw-pattering intro, PD=1.05) takes: ember, stone, spirit.  TyraX Omni (orbit) takes: machine, power, cinematic.
usage: SND_T=5.1 python3 make_takes.py outdir   (Omni files are cut to OMNI_T, default 4.1)"""
import sys, os, numpy as np
sys.path[:0]=[os.path.dirname(os.path.abspath(__file__)),"/mnt/project-files/branding/engine-logo/sound"]
import make_logo_sounds as m
from scipy.signal import butter, sosfilt
import soundfile as sf
SR=m.SR
def hp(x,f,o=2): return sosfilt(butter(o,f,'high',fs=SR,output='sos'),x)
def tt(d): return np.arange(int(d*SR))/SR
def ad(t,a,d): return np.minimum(1,t/max(a,1e-4))*np.exp(-t/d)
# ---------- shared pieces ----------
def pat(rng,p):
    t=tt(0.18); f=(140+80*np.exp(-t/0.01))*p
    body=np.sin(2*np.pi*np.cumsum(f)/SR)*np.exp(-t/0.035)*np.minimum(1,t/0.002)
    return body+m.lp(rng.standard_normal(len(t)),900)*np.exp(-t/0.02)*0.5+m.bp(rng.standard_normal(len(t)),3000,6000)*np.exp(-t/0.004)*0.08
def smack(rng): t=tt(0.5); return m.bp(rng.standard_normal(len(t)),180,1400)*np.exp(-t/0.025)*np.minimum(1,t/0.001)
def thud(rng):
    t=tt(0.6); f=70+60*np.exp(-t/0.03)
    return np.sin(2*np.pi*np.cumsum(f)/SR)*np.exp(-t/0.18)+m.lp(rng.standard_normal(len(t)),500)*np.exp(-t/0.03)*0.6
def sub(f0,f1,d,dec):
    t=tt(d); f=f1+(f0-f1)*np.exp(-t/0.06); return np.sin(2*np.pi*np.cumsum(f)/SR)*ad(t,0.003,dec)
def swell(rng,d,lo,hi):  # reverse-style riser into a hit
    t=tt(d); x=m.bp(rng.standard_normal(len(t)),lo,hi); return x*(t/d)**3
def drone(d,f,att=0.4,rel=0.8,bright=1500):
    t=tt(d); x=sum(np.sin(2*np.pi*f*h*t+h)/h**1.2 for h in (1,2,3,4,5,6))
    e=np.minimum(1,t/att)*np.minimum(1,(d-t)/rel); return m.lp(x,bright)*e
def crackle(rng,d,rate=60):
    n=int(d*SR); x=np.zeros(n); idx=rng.integers(0,n,int(rate*d)); x[idx]=rng.uniform(-1,1,len(idx))
    return m.bp(x,1500,7000)*3
def frame_rp_intro(rng,b,PD=1.05):
    for i in range(6): m.place(b,pat(rng,1.0+0.06*((i%2)*2-1)+rng.uniform(-.03,.03)),0.10+i*0.12,0.35+0.05*i)
    m.place(b,m.whoosh(rng,0.3,200,900),PD+0.10,0.5); m.place(b,smack(rng),PD+0.41,0.9); m.place(b,thud(rng),PD+0.40,1.3)
RUNE_T=[1.05+0.55+i*0.15 for i in range(4)]; RING=1.05+1.15; WORD=1.05+1.45; GAMES=1.05+1.95
# ---------- Rune Paw takes ----------
def rp_ember(rng,b):
    """Each rune catches fire (strike + warm whoomp + crackle); the ring roars alight; embers settle under the name."""
    frame_rp_intro(rng,b)
    for i,t0 in enumerate(RUNE_T):
        t=tt(0.5); strike=m.bp(rng.standard_normal(len(t)),2500,7000)*ad(t,0.001,0.015)*0.5
        whoomp=m.lp(rng.standard_normal(len(t)),500+150*i)*ad(t,0.04,0.12)
        m.place(b,strike+whoomp*1.2,t0-0.02,0.55); m.place(b,crackle(rng,0.5,40)*np.exp(-tt(0.5)/0.2),t0,0.25)
    m.place(b,swell(rng,0.35,150,1200),RING-0.35,0.6)
    t=tt(2.2); roar=m.lp(rng.standard_normal(len(t)),700)*ad(t,0.03,0.7)
    m.place(b,roar,RING,0.9); m.place(b,sub(80,42,2.0,0.7),RING,1.0); m.place(b,crackle(rng,2.2,90)*np.exp(-tt(2.2)/0.9),RING,0.35)
    m.place(b,drone(2.0,55,0.5,1.0,600),WORD-0.2,0.25)
def rp_stone(rng,b):
    """Each rune is carved stone sliding home (grind + heavy thunk); the ring is an old mechanism locking with a deep hum."""
    frame_rp_intro(rng,b)
    for i,t0 in enumerate(RUNE_T):
        g=m.bp(rng.standard_normal(int(0.14*SR)),250,900)*np.linspace(0.2,1,int(0.14*SR))*0.4
        m.place(b,g,t0-0.14,0.6)
        m.place(b,sub(130-8*i,70-4*i,0.4,0.09),t0,0.8); m.place(b,m.lp(rng.standard_normal(int(0.3*SR)),1800)*ad(tt(0.3),0.001,0.03),t0,0.35)
    t=tt(0.5); gr=m.bp(rng.standard_normal(len(t)),120,600)*(0.5+0.5*np.sin(2*np.pi*11*t))*np.minimum(1,t/0.1)
    m.place(b,gr,RING-0.5,0.5)
    m.place(b,sub(70,36,2.0,0.6),RING,1.2); m.place(b,m.lp(rng.standard_normal(int(0.4*SR)),900)*ad(tt(0.4),0.001,0.05),RING,0.8)
    m.place(b,drone(2.4,41.2,0.6,1.0,500),RING+0.05,0.5)
def formant(rng,d,f1,f2,f0=None):
    t=tt(d); src=rng.standard_normal(len(t))
    if f0: src=src*0.4+np.sign(np.sin(2*np.pi*f0*t))*0.6
    return m.bp(src,f1*0.85,f1*1.15)+0.5*m.bp(src,f2*0.9,f2*1.1)
def rp_spirit(rng,b):
    """Each rune breathes a low 'hoo' (breathy, wordless); the ring wakes with a dark rising swell into a soft hit; low air under the name."""
    frame_rp_intro(rng,b)
    for i,t0 in enumerate(RUNE_T):
        t=tt(0.6); h=formant(rng,0.6,320+30*i,800)*np.minimum(1,t/0.06)*np.exp(-t/0.22)
        m.place(b,h,t0,0.7); m.place(b,sub(110,80,0.3,0.06),t0,0.35)
    m.place(b,swell(rng,0.6,200,2500),RING-0.6,0.7)
    m.place(b,sub(75,40,2.0,0.6),RING,1.1)
    t=tt(2.4); air=formant(rng,2.4,300,700,55)*np.minimum(1,t/0.4)*np.minimum(1,(2.4-t)/1.0)
    m.place(b,m.lp(air,1200),RING,0.35)
# ---------- Omni takes (orbit timings: dots 0-1.05, ring locks 1.12-1.25, letters 1.46+, tagline 1.9, credit 2.35) ----------
LET=[1.25+r*0.06+0.21 for r in range(8)]
def tick(rng,p=1.0):  # dry relay/latch click, no ring
    t=tt(0.08); return m.bp(rng.standard_normal(len(t)),1200*p,3200*p)*ad(t,0.0005,0.008)+np.sin(2*np.pi*180*p*t)*ad(t,0.001,0.02)*0.6
def om_machine(rng,b):
    """Servo spin-up as the dots orbit, a heavy mechanical lock for the ring, dry latches for the letters."""
    m.place(b,m.whir(rng,1.1,120,700),0.0,1.0)
    for i,t0 in enumerate(np.linspace(0.25,1.05,6)): m.place(b,m.whoosh(rng,0.18,600+i*200,1800+i*250),t0,0.35)
    for i,t0 in enumerate((1.12,1.16,1.2)): m.place(b,tick(rng,0.8+0.1*i),t0,0.8)
    t=tt(0.6); clunk=m.lp(rng.standard_normal(len(t)),1200)*ad(t,0.001,0.04)
    m.place(b,clunk,1.25,1.0); m.place(b,sub(65,38,2.0,0.5),1.25,1.2); m.place(b,hp(m.bp(rng.standard_normal(int(0.25*SR)),300,700),200)*ad(tt(0.25),0.001,0.06),1.28,0.5)
    for i,t0 in enumerate(LET): m.place(b,tick(rng,1.1+0.04*i),t0,0.45)
    m.place(b,m.whoosh(rng,0.45,400,2200),1.85,0.3); m.place(b,drone(1.8,49,0.3,1.0,400),1.3,0.25)
def om_power(rng,b):
    """Power-up: an electric hum rises with the orbit, the ring locks with a surge and a short crackle, relays click the letters on."""
    t=tt(1.2); f=60+120*(t/1.2)**2; hum=np.sign(np.sin(2*np.pi*np.cumsum(f)/SR)); hum=m.lp(hum,900)*np.minimum(1,t/0.2)*0.4
    m.place(b,hum,0.0,0.7)
    for i,t0 in enumerate(np.linspace(0.25,1.05,6)): m.place(b,m.whoosh(rng,0.15,900+i*250,2400+i*300),t0,0.3)
    m.place(b,swell(rng,0.2,300,3000),1.05,0.5)
    m.place(b,sub(90,45,2.0,0.45),1.25,1.2); m.place(b,crackle(rng,0.35,300)*np.exp(-tt(0.35)/0.08),1.25,0.5)
    t=tt(2.2); buzz=m.lp(np.sign(np.sin(2*np.pi*60*t)),600)*np.minimum(1,t/0.05)*np.exp(-t/0.9)*0.25
    m.place(b,buzz,1.25,0.6)
    for i,t0 in enumerate(LET): m.place(b,tick(rng,1.3+0.05*i),t0,0.4)
    m.place(b,m.whoosh(rng,0.45,500,3000),1.85,0.3)
def braam(rng,d=2.4,f=55):
    t=tt(d); x=sum(((2*((f*k*t*(1+0.003*j))%1)-1)) for k in (1,1.5,2) for j in (-1,0,1))
    sweep=300+2500*np.exp(-t/0.25); out=np.zeros(len(t)); seg=1024
    for i in range(0,len(t),seg): out[i:i+seg]=m.lp(x[i:i+seg],sweep[i])
    return m.lp(out,3000)*ad(t,0.01,0.9)*0.12
def om_cinematic(rng,b):
    """Movie-trailer feel: a dark riser under the orbit, a deep brassy 'braam' as the ring locks, muted thuds for the letters."""
    m.place(b,swell(rng,1.2,100,1500),0.05,0.6); m.place(b,m.whir(rng,1.0,90,300),0.0,0.4)
    for i,t0 in enumerate(np.linspace(0.25,1.05,6)): m.place(b,m.whoosh(rng,0.2,500+i*150,1500+i*200),t0,0.3)
    m.place(b,braam(rng),1.25,1.0); m.place(b,sub(60,34,2.4,0.8),1.25,1.2); m.place(b,m.lp(rng.standard_normal(int(0.3*SR)),700)*ad(tt(0.3),0.001,0.05),1.25,0.7)
    for i,t0 in enumerate(LET): m.place(b,sub(120,90,0.15,0.03),t0,0.35)
    m.place(b,m.whoosh(rng,0.5,300,1600),1.85,0.3)
TAKES={"rp-ember":rp_ember,"rp-stone":rp_stone,"rp-spirit":rp_spirit,"om-machine":om_machine,"om-power":om_power,"om-cinematic":om_cinematic}
if __name__=="__main__":
    out=sys.argv[1]; os.makedirs(out,exist_ok=True)
    for i,(name,fn) in enumerate(TAKES.items()):
        rng=np.random.default_rng(300+i); T=float(os.environ.get("SND_T","5.1")) if name.startswith("rp") else float(os.environ.get("OMNI_T","4.1"))
        b=np.zeros(int(T*SR)); fn(rng,b); x=m.reverb(b,rng,1.2,0.3); x,l,p=m.level(x)
        sf.write(f"{out}/{name}.wav",x.astype(np.float32),SR,subtype='PCM_16'); print(name,"loudest300 %.1f peak %.1f"%(l,p))
