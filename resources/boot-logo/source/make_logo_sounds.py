"""Synth sound tracks for the TyraX Omni engine logo concepts (seeded, original)."""
import numpy as np, sys
from scipy.signal import butter, sosfilt
import os
SR=44100; T=float(os.environ.get('SND_T','3.6'))
def bp(x,lo,hi,o=2): return sosfilt(butter(o,[lo,hi],'band',fs=SR,output='sos'),x)
def lp(x,f,o=2): return sosfilt(butter(o,f,'low',fs=SR,output='sos'),x)
def env(n,a,d): t=np.arange(n)/SR; return np.minimum(1,t/max(a,1e-4))*np.exp(-t/d)
def place(buf,x,t,g=1.0):
    i=int(t*SR); x=x[:len(buf)-i]; buf[i:i+len(x)]+=g*x
def noise(rng,dur): return rng.standard_normal(int(dur*SR))
def clack(rng,pitch=1.0):
    n=int(0.25*SR); t=np.arange(n)/SR
    body=np.sin(2*np.pi*140*pitch*t*(1-0.3*t))*env(n,0.001,0.05)
    tick=bp(noise(rng,0.25),1500*pitch,3500*pitch)*env(n,0.0005,0.012)
    ring=sum(np.sin(2*np.pi*f*pitch*t)*env(n,0.001,0.09)*w for f,w in((780,.15),(1190,.1),(1730,.06)))
    return body*0.9+tick*0.5+ring
def chunk(rng):
    n=int(1.4*SR); t=np.arange(n)/SR
    f=55+40*np.exp(-t/0.05); sub=np.sin(2*np.pi*np.cumsum(f)/SR)*env(n,0.002,0.35)
    hit=lp(noise(rng,1.4),900)*env(n,0.001,0.06)
    metal=sum(np.sin(2*np.pi*fr*t+rng.uniform(0,6))*env(n,0.003,dd)*w for fr,dd,w in((311,.9,.2),(523,.7,.15),(877,.5,.1),(1304,.4,.06)))
    return sub*1.0+hit*0.6+metal
def whoosh(rng,dur,f0,f1):
    n=int(dur*SR); x=noise(rng,dur); out=np.zeros(n); seg=512
    for i in range(0,n,seg):
        f=f0+(f1-f0)*(i/n); out[i:i+seg]=bp(x[i:i+seg+0],max(80,f*0.7),f*1.3,1)[:len(out[i:i+seg])]
    w=np.sin(np.pi*np.linspace(0,1,n))**2
    return lp(out,4000)*w
def shimmer(rng,dur):
    n=int(dur*SR); t=np.arange(n)/SR
    return sum(np.sin(2*np.pi*f*t)*np.exp(-t/0.6)*np.minimum(1,t/0.15)*0.08 for f in (1046,1568,2093,2637))
def boom(rng):
    n=int(2.0*SR); t=np.arange(n)/SR
    f=38+30*np.exp(-t/0.08); s=np.sin(2*np.pi*np.cumsum(f)/SR)*env(n,0.003,0.6)
    return s+lp(noise(rng,2.0),400)*env(n,0.002,0.15)*0.5
def whir(rng,dur,f0,f1):
    n=int(dur*SR); t=np.arange(n)/SR; f=f0+(f1-f0)*(t/dur)**1.5
    ph=2*np.pi*np.cumsum(f)/SR
    x=np.sin(ph)+0.4*np.sin(2*ph)+0.2*np.sin(3*ph)
    return lp(x,2500)*np.minimum(1,t/0.05)*np.minimum(1,(dur-t)/0.05)*0.3
def reverb(x,rng,dec=0.9,mix=0.25):
    n=int(dec*2*SR); ir=rng.standard_normal(n)*np.exp(-np.arange(n)/SR/(dec/3)); ir=lp(ir,3000)
    w=np.convolve(x,ir)[:len(x)]; w/=np.abs(w).max()+1e-9; return x+mix*w*np.abs(x).max()
def facets(rng):
    b=np.zeros(int(T*SR))
    for k,tt in enumerate((0.37,0.72)): place(b,whoosh(rng,0.25,500,2500),tt-0.2,0.5); place(b,clack(rng,1+0.12*k),tt)
    place(b,whoosh(rng,0.25,500,2500),0.87,0.5); place(b,chunk(rng),1.07)
    place(b,shimmer(rng,1.2),1.3); place(b,boom(rng),1.6,0.6)
    return b
def orbit(rng):
    b=np.zeros(int(T*SR))
    place(b,whir(rng,0.65,200,900),0.0,0.8)
    for i,tt in enumerate(np.linspace(0.25,1.05,6)): place(b,whoosh(rng,0.18,800+i*250,2200+i*300),tt,0.45)
    for i,tt in enumerate((1.12,1.16,1.2)): place(b,clack(rng,1.4+0.15*i),tt,0.6)
    place(b,boom(rng),1.25,1.0); place(b,shimmer(rng,1.0),1.3,0.7)
    for r in range(8): place(b,clack(rng,1.8+0.06*r),1.25+r*0.06+0.21,0.35)  # each letter clicks into place
    place(b,whoosh(rng,0.5,600,3500),1.85,0.35)  # tagline wipe
    return b
def scan(rng):
    b=np.zeros(int(T*SR)); n=int(0.25*SR)
    place(b,lp(noise(rng,0.25),300)*env(n,0.001,0.05)*1.2,0.0)
    hum_t=np.arange(int(1.2*SR))/SR
    hum=sum(np.sin(2*np.pi*60*h*hum_t)/h for h in (1,2,3,5))*0.12*np.minimum(1,hum_t/0.1)*np.minimum(1,(1.2-hum_t)/0.1)
    place(b,hum,0.2)
    st=bp(noise(rng,0.9),2000,6000)*0.15*(0.6+0.4*np.sign(np.sin(2*np.pi*30*np.arange(int(0.9*SR))/SR)))
    place(b,st,0.25)
    place(b,whoosh(rng,0.35,300,3000),1.05,0.6)
    place(b,chunk(rng),1.4,0.9); place(b,boom(rng),1.4,0.7); place(b,shimmer(rng,1.0),1.45)
    return b
def level(x,target=-25.0):
    win=int(0.3*SR); rms=np.sqrt(np.convolve(x**2,np.ones(win)/win,'valid')).max()
    for _ in range(4):
        x=x*10**((target-20*np.log10(rms+1e-12))/20)
        x=np.tanh(x/0.89)*0.89  # soft limit under -1 dBFS
        rms=np.sqrt(np.convolve(x**2,np.ones(win)/win,'valid')).max()
    return x,20*np.log10(rms),20*np.log10(np.abs(x).max())
if __name__=="__main__":
    import soundfile as sf
    for i,(name,fn) in enumerate((("facets",facets),("orbit",orbit),("scan",scan))):
        rng=np.random.default_rng(100+i)
        x=reverb(fn(rng),rng)
        if not os.environ.get('NOCUT'): x[int({'orbit':3.48}.get(name,3.08)*SR):]=0  # hard cut with the picture
        x,l,p=level(x); sf.write(f"{sys.argv[1]}/omni-{name}.wav",x.astype(np.float32),SR,subtype='PCM_16')
        print(name,"loudest300ms %.1f dBFS peak %.1f"%(l,p))
