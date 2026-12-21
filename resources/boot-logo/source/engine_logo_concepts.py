import math, sys, os, numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
W,H=960,540; SS=2; FPS=30
_F=os.path.join(os.path.dirname(os.path.abspath(__file__)),"..","..","fonts"); FB=os.path.join(_F,"Geist-SemiBold.ttf"); FR=os.path.join(_F,"Geist-Regular.ttf")
CY=(38,217,255); AMB=(255,176,64); WH=(235,240,245)
def font(p,s): return ImageFont.truetype(p,s*SS)
def ease(t): t=max(0,min(1,t)); return t*t*(3-2*t)
def eob(t):
    t=max(0,min(1,t)); c=1.70158; return 1+(c+1)*(t-1)**3+c*(t-1)**2
def glow(img,r=12,k=1.0):
    sm=img.resize((img.width//4,img.height//4)).filter(ImageFilter.GaussianBlur(r/4))
    g=np.asarray(sm.resize(img.size),dtype=np.uint16)
    a=np.asarray(img,dtype=np.uint16)
    return Image.fromarray(np.clip(a+(g*k).astype(np.uint16),0,255).astype(np.uint8))
def text_c(d,cx,y,s,f,fill):
    w=d.textlength(s,font=f); d.text((cx-w/2,y),s,font=f,fill=fill)
def credits(d,a):
    c=tuple(int(v*a) for v in (175,185,195))
    # CREDIT_PX: 15 for the 960-wide videos; the boot splash (shown at 512
    # wide on the PS2) renders it at 24 so it stays readable on a TV.
    text_c(d,W*SS/2,(H-58)*SS,"built on TyraX by doctorspider42  ·  Tyra engine by h4570",font(FR,int(os.environ.get('CREDIT_PX','15'))),c)
def wordmark(d,a,y=330,spread=0):
    f=font(FB,54); s="TYRAX OMNI"
    tw=d.textlength(s,font=f)+spread*SS*9; x=W*SS/2-tw/2
    for ch in s:
        col=tuple(int(v*a) for v in (WH if x< W*SS/2+ (d.textlength("TYRAX ",font=f)-tw/2) and ch!=' ' and s.index(ch)<5 else WH))
        d.text((x,y*SS),ch,font=f,fill=col); x+=d.textlength(ch,font=f)+spread*SS
# icosahedron
p=(1+5**.5)/2
V=np.array([[-1,p,0],[1,p,0],[-1,-p,0],[1,-p,0],[0,-1,p],[0,1,p],[0,-1,-p],[0,1,-p],[p,0,-1],[p,0,1],[-p,0,-1],[-p,0,1]],float)
V/=np.linalg.norm(V[0])
F=[(0,11,5),(0,5,1),(0,1,7),(0,7,10),(0,10,11),(1,5,9),(5,11,4),(11,10,2),(10,7,6),(7,1,8),(3,9,4),(3,4,2),(3,2,6),(3,6,8),(3,8,9),(4,9,5),(2,4,11),(6,2,10),(8,6,7),(9,8,1)]
rng=np.random.default_rng(7); scat=[(rng.normal(size=3)*3.2, rng.normal(size=3)*3) for _ in F]
def rot(a,b):
    ca,sa,cb,sb=math.cos(a),math.sin(a),math.cos(b),math.sin(b)
    Ry=np.array([[ca,0,sa],[0,1,0],[-sa,0,ca]]); Rx=np.array([[1,0,0],[0,cb,-sb],[0,sb,cb]]); return Rx@Ry
def facets(t):
    img=Image.new("RGB",(W*SS,H*SS),(6,9,14)); d=ImageDraw.Draw(img)
    R=rot(t*1.1+0.4,0.35); cx,cy,sc=W*SS/2,(H*0.40)*SS,95*SS
    L=np.array([-0.5,0.7,0.6]); L/=np.linalg.norm(L)
    polys=[]
    for i,f in enumerate(F):
        k=eob((t-[0.25,0.6,0.95][i%3])/0.16)
        off,ang=scat[i]
        P=V[list(f)]; c=P.mean(0)
        Pl=(P-c)@rot(*(ang[:2]*(1-k))).T + c + off*(1-k)
        Pw=Pl@R.T
        n=np.cross(Pw[1]-Pw[0],Pw[2]-Pw[0]); n/=np.linalg.norm(n)+1e-9
        if n[2]<0 and k>0.98: continue
        sh=0.25+0.75*max(0,n@L)
        sweep=max(0,1-abs((t-1.35)*4-(Pw.mean(0)[0]+1)))  # light sweep
        col=np.array(CY)*sh*0.55+np.array(WH)*sweep*0.5
        a=min(1,k*1.4)
        z=Pw[:,2].mean()
        pts=[(cx+q[0]*sc/(1-q[2]*0.15),cy-q[1]*sc/(1-q[2]*0.15)) for q in Pw]
        polys.append((z,pts,tuple(int(min(255,v*a)) for v in col)))
    for z,pts,col in sorted(polys,key=lambda x:x[0]):
        d.polygon(pts,fill=col,outline=tuple(min(255,int(c*1.5)+20) for c in col))
    a=ease((t-1.6)/0.08); wordmark(d,a); 
    text_c(d,W*SS/2,(400)*SS,"ENGINE",font(FR,16),tuple(int(v*a) for v in CY))
    credits(d,ease((t-1.8)/0.3))
    return img
def orbit(t):
    img=Image.new("RGB",(W*SS,H*SS),(8,8,12)); d=ImageDraw.Draw(img)
    f=font(FB,70); s1="TYRAX "; s2="MNI"
    w1=d.textlength(s1,font=f); wO=70*SS*0.95; w2=d.textlength(s2,font=f)
    x0=W*SS/2-(w1+wO+w2)/2; y=(H*0.42)*SS
    ocx,ocy,orad=x0+w1+wO/2, y+40*SS, 30*SS
    # ring drawing
    k=ease(t/0.6); a1=-90; a2=-90+360*k
    if k>0: d.arc([ocx-orad,ocy-orad,ocx+orad,ocy+orad],a1,a2,fill=WH,width=6*SS)
    # three orbiting dots: big orbit shrinking into ring
    cols=[(60,110,255),(70,200,80),(255,140,40)]
    for i,c in enumerate(cols):
        kk=min(1,max(0,(t-0.2)/1.0))**2
        rr=orad*(4.5-3.5*kk); ang=t*4.0+i*2*math.pi/3
        px,py=ocx+rr*math.cos(ang), ocy+rr*math.sin(ang)*(0.35+0.65*kk)
        rd=7*SS
        if t>0.2: d.ellipse([px-rd,py-rd,px+rd,py+rd],fill=c)
    # letters fly out of the ring, nearest first, and settle into place
    letters=[]; x=x0
    for ch in s1.strip(): letters.append((ch,x)); x+=d.textlength(ch,font=f)
    x=x0+w1+wO
    for ch in s2: letters.append((ch,x)); x+=d.textlength(ch,font=f)
    order=sorted(range(len(letters)),key=lambda j:abs(letters[j][1]+d.textlength(letters[j][0],font=f)/2-ocx))
    for rank,j in enumerate(order):
        ch,fx=letters[j]; lt=(t-1.25-rank*0.06)/0.38
        if lt<=0: continue
        k=eob(lt); cw=d.textlength(ch,font=f)
        px=ocx-cw/2+(fx-(ocx-cw/2))*k
        al=ease(lt*2.5)
        sc=0.6+0.4*min(1,k)
        fs=font(FB,max(8,int(70*sc)))
        dy=(70*SS-70*SS*sc)*0.5
        d.text((px,y+dy),ch,font=fs,fill=tuple(int(v*al) for v in WH))
    # tagline wipes in left to right
    tg="ONE  GAME  ·  EVERY  MACHINE"; tf=font(FR,16)
    tw=d.textlength(tg,font=tf); tx=W*SS/2-tw/2; ty=y+110*SS
    wk=ease((t-1.9)/0.45)
    if wk>0:
        lay=Image.new("L",img.size,0); ImageDraw.Draw(lay).text((tx,ty),tg,font=tf,fill=255)
        L=np.asarray(lay).astype(np.float32)
        edge=tx+(tw+40*SS)*wk; xs=np.arange(img.width)
        m=np.clip((edge-xs)/(40*SS),0,1)
        L*=m[None,:]
        a=np.asarray(img).astype(np.float32)+L[...,None]/255*np.array(CY)*0.85
        img.paste(Image.fromarray(np.clip(a,0,255).astype(np.uint8))); d=ImageDraw.Draw(img)
    credits(d,ease((t-2.35)/0.35))
    return img
def scan(t):
    img=Image.new("RGB",(W*SS,H*SS),(4,6,8)); d=ImageDraw.Draw(img)
    f=font(FB,78); s="TYRAX OMNI"; tw=d.textlength(s,font=f); x=W*SS/2-tw/2; y=(H*0.36)*SS
    layer=Image.new("L",img.size,0); ld=ImageDraw.Draw(layer); ld.text((x,y),s,font=f,fill=255)
    top=y+ 8*SS; bot=y+100*SS
    k=ease((t-0.25)/0.9); yline=top+(bot-top)*k
    L=np.asarray(layer).copy()
    # phase 1: low-res chunky (PS2), phase 2 sharp
    sharp=ease((t-1.4)/0.06)
    if sharp<1:
        small=layer.resize((img.width//24,img.height//24),Image.BILINEAR).resize(img.size,Image.NEAREST)
        Ls=np.asarray(small).astype(np.float32)
        L=(Ls*(1-sharp)+L.astype(np.float32)*sharp)
    L=L.astype(np.float32); L[int(yline):,:]=0
    # interlace flicker
    if sharp<1: L[::4*SS,:]*=0.4
    rgb=np.zeros((img.height,img.width,3),np.float32)
    rgb+=np.asarray(img,np.float32)
    col=np.array(CY)*(1-sharp)+np.array(WH)*sharp
    rgb+=L[...,None]/255*col
    if 0<k<1: rgb[int(yline)-SS:int(yline)+SS,:]+=np.array(CY)*0.9
    img=Image.fromarray(np.clip(rgb,0,255).astype(np.uint8)); d=ImageDraw.Draw(img)
    text_c(d,W*SS/2,y+118*SS,"ENGINE",font(FR,16),tuple(int(v*sharp) for v in CY))
    credits(d,ease((t-1.8)/0.3))
    return img
fn={"facets":facets,"orbit":orbit,"scan":scan}[sys.argv[1]]
T=float(os.environ.get('LOGO_T','3.2')); out=sys.argv[2]
import os; os.makedirs(out,exist_ok=True)
N=int(T*FPS)
for i in range(N):
    t=i/FPS
    im=fn(t); im=glow(im,14,0.6) if True else im
    im=im.resize((W,H),Image.LANCZOS)
    # fade out last 0.4s
    fo=1.0 if t>=T-0.12 and not os.environ.get("NOCUT") else 0
    if fo>0: im=Image.fromarray((np.asarray(im)*(1-fo)).astype(np.uint8))
    im.save(f"{out}/{i:03d}.png")
