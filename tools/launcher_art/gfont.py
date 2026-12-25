from PIL import Image
import numpy as np
class F:
    def __init__(s,f,sp=.86):
        s.i=Image.open(f).convert('RGBA'); a=np.array(s.i)[:,:,3].max(0)>4; s.g=[]; on=False; s.sp=sp
        for x,v in enumerate(a):
            if v and not on: b=x; on=True
            elif not v and on: s.g.append((b,x)); on=False
        s.h=s.i.height
        A=np.array(s.i).astype(int); a=A[:,:,3]>128; v=A[:,:,:3].sum(2); a=a&(v>240) if np.percentile(v[a],85)>300 else a; # (light letters: without their solid dark shadow)
        k=ord('H')-33
        r=np.where(a[:,s.g[k][0]:s.g[k][1]].any(1))[0]; s.cap=r[-1]-r[0]+1; R=max(1,s.cap//7); s.p=[]
        for x,y in s.g[:94]: # each letter's left and right edge per row, spread over a few rows up and down (so that neighbours keep clear on a slant too)
            m=a[:,x:y]; on=m.any(1); w=y-x
            L=np.where(on,m.argmax(1),999); E=np.where(on,w-m[:,::-1].argmax(1),-999)
            q=np.where(m.any(0))[0]; bl,br=(q[0],q[-1]+1) if len(q) else (0,w)
            L=np.array([L[max(0,i-R):i+R+1].min() for i in range(len(L))]); E=np.array([E[max(0,i-R):i+R+1].max() for i in range(len(E))]); s.p.append((L,E,bl,br))
    def img(s,t,h=None,col=None):
        W=[]; x=0; pr=None; m=s.h # x: the pen, at the previous letter's visible right edge
        for c in t: # (12-25) by the letters' visible shape, not by their width with the soft shadow
            k=ord(c)-33
            if c==' ' or not 0<=k<94: x+=s.cap*(.42 if pr else 0); pr=None; continue
            a,b=s.g[k]; L,E,bl,br=s.p[k]
            if pr is None: at=x-bl+(s.cap*.06 if W else 0)
            else:
                pe,pat=pr; both=(pe>-900)&(L<900); d=(pat+pe-L)[both].max() if both.any() else -999
                box=x-bl; at=min(max(d+s.cap*.09,box-s.cap*.16),box+s.cap*.09)
            W.append((round(at)+m,a,b)); x=at+br; pr=(E,at)
        x+=m
        o=Image.new('RGBA',(int(x+s.h),s.h))
        for p,a,b in W: o.alpha_composite(s.i.crop((a,0,b,s.h)),(p,0))
        bb=o.getbbox(); o=o.crop((bb[0],0,bb[2],s.h) if bb else (0,0,1,s.h))
        if col:
            n=np.array(o); n[:,:,:3]=col; o=Image.fromarray(n)
        if h: o=o.resize((max(1,round(o.width*h/o.height)),h),Image.LANCZOS)
        return o
