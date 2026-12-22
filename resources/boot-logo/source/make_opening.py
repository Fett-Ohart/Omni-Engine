"""The sound of the editor's opening (src/intro.cpp), from the pieces of the two logos' sounds (seeded, original).
The paw half is the studio logo's "spirit" take, the Omni half the "cinematic" one, on the opening's own clock.
usage: python3 make_opening.py ../omni-opening.wav"""
import sys, numpy as np, soundfile as sf
import make_logo_sounds as m
import make_takes as k
SR=m.SR; T=7.0
RUNES=[1.60+i*0.15 for i in range(4)]; RING=2.20; MORPH=3.55; LOCK=4.15; LINE=4.75
rng=np.random.default_rng(611); b=np.zeros(int(T*SR))
k.frame_rp_intro(rng,b)
for i,t0 in enumerate(RUNES):
    t=k.tt(0.6); h=k.formant(rng,0.6,320+30*i,800)*np.minimum(1,t/0.06)*np.exp(-t/0.22)
    m.place(b,h,t0,0.7); m.place(b,k.sub(110,80,0.3,0.06),t0,0.35)
m.place(b,k.swell(rng,0.6,200,2500),RING-0.6,0.6); m.place(b,k.sub(75,40,1.4,0.4),RING,0.9)
t=k.tt(1.5); air=k.formant(rng,1.5,300,700,55)*np.minimum(1,t/0.4)*np.minimum(1,(1.5-t)/0.5)
m.place(b,m.lp(air,1200),RING,0.3)
m.place(b,k.swell(rng,LOCK-MORPH+0.1,100,1500),MORPH-0.1,0.6); m.place(b,m.whir(rng,LOCK-MORPH,90,300),MORPH,0.4)
for i,t0 in enumerate(np.linspace(MORPH+0.05,LOCK-0.12,4)): m.place(b,m.whoosh(rng,0.18,500+i*150,1500+i*200),t0,0.3)
m.place(b,k.braam(rng,2.4),LOCK,0.9); m.place(b,k.sub(60,34,2.4,0.7),LOCK,1.1)
m.place(b,m.lp(rng.standard_normal(int(0.3*SR)),700)*k.ad(k.tt(0.3),0.001,0.05),LOCK,0.7)
for i in range(3): m.place(b,k.sub(120,90,0.15,0.03),LOCK+0.18+i*0.07,0.35)
m.place(b,m.whoosh(rng,0.5,300,1600),LINE-0.05,0.3)
x=m.reverb(b,rng,1.2,0.3); x,l,p=m.level(x)
n=int(0.6*SR); x[-n:]*=np.linspace(1,0,n)**1.5
sf.write(sys.argv[1],x.astype(np.float32),SR,subtype="PCM_16"); print("loudest300 %.1f peak %.1f"%(l,p))
