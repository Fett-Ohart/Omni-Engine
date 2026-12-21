"""Rune Paw Games boot logo concept: paw stamps, toe pads light as runes, ring locks, name rises."""
import math, sys, os, numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
W,H=int(os.environ.get("W","1280")),int(os.environ.get("H","720")); SS=2; FPS=30
T=float(os.environ.get("T","3.6"))
FONT=os.environ.get("FONT","/tmp/rp/fonts/Cinzel.ttf")
BG=(20,14,24); LIME=(200,216,142); LIME_D=(150,160,96); TEAL=(64,224,168); TEAL_D=(40,92,84); PINK=(224,64,122); CRIM=(160,40,74); WH=(244,238,246)
def ease(t): t=max(0,min(1,t)); return t*t*(3-2*t)
def eob(t,c=1.6):
    t=max(0,min(1,t)); return 1+(c+1)*(t-1)**3+c*(t-1)**2
def font(sz,wt="Bold"):
    f=ImageFont.truetype(FONT,int(sz*SS))
    try: f.set_variation_by_name(wt)
    except Exception: pass
    return f
def mixc(a,b,k): return tuple(int(a[i]+(b[i]-a[i])*k) for i in range(3))
def scalec(c,k): return tuple(int(v*k) for v in c)
RUNES=[[((0,-.55),(0,.55)),((0,-.55),(.35,-.2)),((0,-.2),(.35,.15))],
       [((0,-.55),(0,.55)),((0,-.2),(.38,-.5)),((0,.1),(-.38,.4))],
       [((-.35,-.5),(.35,.5)),((.35,-.5),(-.35,.5)),((0,-.55),(0,.55))],
       [((-.3,-.5),(-.3,.5)),((-.3,-.5),(.35,-.1)),((.35,-.1),(-.3,.25))]]
def glow(img,r=16,k=0.8):
    sm=img.resize((img.width//4,img.height//4)).filter(ImageFilter.GaussianBlur(r/4))
    g=np.asarray(sm.resize(img.size),dtype=np.uint16); a=np.asarray(img,dtype=np.uint16)
    return Image.fromarray(np.clip(a+(g*k).astype(np.uint16),0,255).astype(np.uint8))
INTRO=os.environ.get("INTRO","")
PEEK=False; PATTER=INTRO=="patter"; SMACK=PATTER or PEEK
PD={"patter":1.05,"peek":1.35}.get(INTRO,0.0)
if PEEK: import fursona_peek as FP
STEPS=[(-150,95,-0.35),(-118,80,-0.3),(-92,92,-0.25),(-62,76,-0.2),(-38,88,-0.12),(-12,72,-0.05)]  # x,y in paw units from centre, tilt
STEP_T=[0.10+i*0.12 for i in range(len(STEPS))]
def small_print(d,cx,cy,u,x,y,tilt,k):
    col=mixc(BG,scalec(LIME_D,0.8),k)
    c,s_=math.cos(tilt),math.sin(tilt); sz=u*0.28
    def e(px,py,rx,ry):
        X=cx+(x+(px*c-py*s_)*0.28)*u; Y=cy+(y+(px*s_+py*c)*0.28)*u
        d.ellipse([X-rx*sz,Y-ry*sz,X+rx*sz,Y+ry*sz],fill=col)
    e(0,12,24,19)
    for (px,py) in ((-26,-14),(-10,-28),(10,-28),(26,-14)): e(px,py,9,11)
LATE=[]  # unglowed layers (character art), pasted after the glow
def peek(img,tp,t,cx,cy,u,sc,pa):
    """Fett pops up from below, looks around, blinks, grins, then reaches out and smacks the screen; ducks away after."""
    S=SS; Wp,Hp=img.size
    up=eob(tp/0.45,1.4)
    duck=ease((t-0.55)/0.3)          # after the smack (main clock 0.41), duck back down
    fade=1-ease((t-0.45)/0.25)       # arm fades from the glass
    if up<=0 or duck>=1: return
    hs=min(Wp,Hp)*0.0024             # px per head unit
    hx=Wp*0.5; hy=Hp*(1.30-0.50*up+0.75*duck)
    lean=0.0
    if t>0.41: lean=-0.18*math.exp(-(t-0.41)/0.12)
    tilt=0.12*math.sin(min(1,max(0,(tp-0.5)/0.5))*math.pi)-0.10*ease((tp-1.05)/0.25)+lean
    look=(0,0)
    if 0.45<tp<0.75: look=(-1,0.2)
    elif 0.75<=tp<0.85: look=(1,0.2)
    blink=0.0
    for b0 in (0.95,):
        a=(tp-b0)/0.16
        if 0<a<1: blink=math.sin(a*math.pi)
    grin=ease((tp-1.12)/0.15)
    lay=Image.new("RGBA",img.size,(0,0,0,0)); d=ImageDraw.Draw(lay)
    FP.body(d,hx,hy,hs); FP.head(d,hx,hy,hs,blink=blink,look=look,tilt=tilt,grin=grin)
    LATE.append(lay)
    # arm: from right shoulder toward the paw while it comes at the screen, on top of the body
    if pa>0 and fade>0:
        arm=Image.new("RGBA",img.size,(0,0,0,0)); da=ImageDraw.Draw(arm)
        sx,sy=hx+80*hs,hy+110*hs
        mx,my=(sx+cx)/2+110*hs,(sy+cy)/2+30*hs
        FP.arm(da,[(sx,sy),(mx,my),(cx,cy+20*sc)],min(30*sc,90*hs),hs)
        a=np.asarray(arm).copy(); a[...,3]=(a[...,3]*min(1,fade)).astype(np.uint8); arm=Image.fromarray(a)
        LATE.append(arm)
def frame(t, banner=False):
    S=SS; img=Image.new("RGB",(W*S,H*S),BG); d=ImageDraw.Draw(img)
    tp=t; t=t-PD
    shake=(0,0)
    if SMACK and not banner:
        hit=0.25+0.16  # moment the big paw lands (main-clock)
        sk=t-hit
        if 0<=sk<0.3: amp=6*SS*math.exp(-sk/0.07); shake=(amp*math.sin(sk*95),amp*0.6*math.cos(sk*120))
    layout_side = W/H>2.2
    if layout_side: cx,cy,u=W*0.22*S,H*0.5*S,min(W,H)*0.0052*S
    else: cx,cy,u=W*0.5*S,H*0.33*S,min(W,H)*0.0037*S
    cx+=shake[0]; cy+=shake[1]
    if PATTER and not banner:
        for (x,y,tl),st0 in zip(STEPS,STEP_T):
            a=tp-st0
            if a<0: continue
            k=min(1,a/0.05)*max(0,1-max(0,a-0.35)/0.55)
            if t>0.3: k*=max(0,1-(t-0.3)/0.15)
            if k>0: small_print(d,cx,cy,u,x,y,tl,k)
    # stamp: paw drops in, overshoot squash
    st=eob((t-0.25)/0.22,2.2) if not banner else 1
    if st<=0 and not banner: pass
    sc=u*(1.0+0.35*(1-min(1,st)))
    sqx=sqy=1.0
    if SMACK and not banner:
        a=(t-0.25)/0.16
        if a<1: sc=u*(1.0+2.2*(1-ease(max(0,a)))**1.6)
        else:
            b=t-0.41; sc=u*(1.0-0.06*math.exp(-b/0.09)*math.cos(b*28))
            sq=0.10*math.exp(-b/0.12)*math.cos(b*30); sqx,sqy=1+sq,1-sq
    pa=min(1,max(0,(t-0.25)/0.08)) if not banner else 1
    if SMACK and not banner: pa=min(1,max(0,(t-0.25)/(0.04 if PEEK else 0.12)))
    keep=None
    if PEEK and not banner:
        LATE.clear(); peek(img,tp,t,cx,cy,u,sc,pa)
        if LATE:
            cm=np.zeros(img.size[::-1],bool)
            for L_ in LATE: img.paste(L_,(0,0),L_); cm|=np.asarray(L_)[...,3]>0
            pre=np.asarray(img).copy(); keep=(cm,pre)
            d=ImageDraw.Draw(img)
    # rune ring behind paw
    rk=ease((t-1.15)/0.35) if not banner else 1
    if rk>0:
        R=56*u*(0.6+0.4*rk); rot=(t-1.15)*0.6 if not banner else 0.3
        col=scalec(TEAL,rk*0.9)
        d.ellipse([cx-R,cy-R,cx+R,cy+R],outline=col,width=int(2.2*u))
        R2=R*1.12; d.ellipse([cx-R2,cy-R2,cx+R2,cy+R2],outline=scalec(TEAL,rk*0.45),width=int(1.2*u))
        for i in range(16):
            a=rot+i*math.pi/8; L=(5 if i%4==0 else 2.5)*u
            x1,y1=cx+math.cos(a)*R,cy+math.sin(a)*R; x2,y2=cx+math.cos(a)*(R+L),cy+math.sin(a)*(R+L)
            d.line([x1,y1,x2,y2],fill=col,width=int(1.6*u))
            if i%4==2:
                gx,gy=cx+math.cos(a)*(R*1.06),cy+math.sin(a)*(R*1.06); g=RUNES[(i//4)%4]
                for (p,q) in g: d.line([gx+p[0]*3*u,gy+p[1]*3*u,gx+q[0]*3*u,gy+q[1]*3*u],fill=col,width=max(1,int(1.2*u)))
    if pa>0:
        # paw silhouette (lime) then pads
        def ell(x,y,rx,ry,fill): d.ellipse([cx+(x-rx)*sc*sqx,cy+(y-ry)*sc*sqy,cx+(x+rx)*sc*sqx,cy+(y+ry)*sc*sqy],fill=fill)
        base=mixc(BG,LIME,pa)
        ell(0,14,30,25,base); ell(-20,8,16,16,base); ell(20,8,16,16,base)
        toes=[(-30,-16,10,13),(-11,-30,10,13.5),(11,-30,10,13.5),(30,-16,10,13)]
        for (x,y,rx,ry) in toes: ell(x,y,rx+4,ry+4,base)
        # palm pad
        pk=ease((t-1.15)/0.15) if not banner else 1
        pcol=mixc(TEAL_D,TEAL,pk); pcol=mixc(BG,pcol,pa)
        ell(0,16,22,17,pcol); ell(-13,11,11,11,pcol); ell(13,11,11,11,pcol)
        for i,(x,y,rx,ry) in enumerate(toes):
            lk=ease((t-(0.55+i*0.15))/0.08) if not banner else 1
            ell(x,y,rx,ry,mixc(BG,mixc(TEAL_D,TEAL,lk),pa))
            if lk>0:
                for (p,q) in RUNES[i]:
                    d.line([cx+(x+p[0]*rx*1.2)*sc,cy+(y+p[1]*ry*1.1)*sc,cx+(x+q[0]*rx*1.2)*sc,cy+(y+q[1]*ry*1.1)*sc],fill=scalec(BG,1),width=max(2,int(2.2*sc/u*u*0.9)))
        if pk>0:
            g=RUNES[0]
    # wordmark: RUNE PAW big, GAMES under
    fbig=font(86*min(W,H)/720 if not layout_side else H*0.27); fsm=font(30*min(W,H)/720 if not layout_side else H*0.075,"Bold")
    word=os.environ.get("WORD","Rune Paw")
    if layout_side: ty=H*0.30*S
    else: ty=H*0.60*S
    widths=[d.textlength(c,font=fbig) for c in word]; tw=sum(widths)
    if layout_side: tx0=W*0.44*S+((W*0.96*S-W*0.44*S)-tw)/2
    x=(tx0 if layout_side else (W*S-tw)/2)
    for i,ch in enumerate(word):
        lt=(t-1.45-i*0.05)/0.3 if not banner else 1
        if lt>0 and ch!=' ':
            k=eob(lt); al=ease(lt*2.2); dy=(1-k)*40*S
            col=mixc(BG,PINK if i<4 else WH,al) if True else WH
            d.text((x,ty+dy),ch,font=fbig,fill=col)
        x+=widths[i]
    gk=ease((t-2.0)/0.35) if not banner else 1
    if gk>0:
        gs="G   A   M   E   S"; gw=d.textlength(gs,font=fsm)
        gx=(tx0+ (tw-gw)/2 if layout_side else (W*S-gw)/2); gy=ty+d.textbbox((0,0),word,font=fbig)[3]+fsm.size*0.6
        lay=Image.new("L",img.size,0); ImageDraw.Draw(lay).text((gx,gy),gs,font=fsm,fill=255)
        L=np.asarray(lay).astype(np.float32); xs=np.arange(img.width); edge=gx+(gw+60*S)*gk
        L*=np.clip((edge-xs)/(60*S),0,1)[None,:]
        a=np.asarray(img).astype(np.float32)
        a=a*(1-L[...,None]/255)+(L[...,None]/255)*np.array(LIME)
        # thin rules either side
        img=Image.fromarray(np.clip(a,0,255).astype(np.uint8)); d=ImageDraw.Draw(img)
        ry=gy+fsm.size*0.62; rl=(tw-gw)/2-24*S
        if rl>10: 
            lx=(tx0 if layout_side else (W*S-tw)/2)
            d.line([lx,ry,lx+rl*gk,ry],fill=scalec(LIME_D,gk),width=2*S); d.line([lx+tw-rl*gk,ry,lx+tw,ry],fill=scalec(LIME_D,gk),width=2*S)
    if keep is not None:
        cm,pre=keep; post=np.asarray(img); k_=cm&~np.any(post!=pre,axis=2)
        img=glow(img,18,0.35); a_=np.asarray(img).copy(); a_[k_]=post[k_]; img=Image.fromarray(a_)
    else: img=glow(img,18,0.35)
    img=img.resize((W,H),Image.LANCZOS)
    if not banner and t>=T-0.12 and not os.environ.get("NOCUT"): img=Image.new("RGB",(W,H),(0,0,0))
    return img
if __name__=="__main__":
    out=sys.argv[1]; os.makedirs(out,exist_ok=True)
    if len(sys.argv)>2 and sys.argv[2]=="banner":
        frame(9,banner=True).save(out+"/banner.png"); sys.exit()
    for i in range(int(T*FPS)): frame(i/FPS).save(f"{out}/{i:03d}.png")
