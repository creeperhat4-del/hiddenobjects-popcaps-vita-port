#!/usr/bin/env python3
# bake.py: the approved launcher pictures (retro.py) as layers for the Vita launcher -> baked/*.jpg|png and layout.h. Made from the games' own art: never in a repository
import os
from retro import *
O=os.environ.get('BAKED','baked').rstrip('/')+'/'; os.makedirs(O,exist_ok=True); ID={}
for l in open(os.environ['GAMES_TXT']):
    p=l.rstrip('\n').split('|')
    if len(p)>3 and p[3].startswith('PCHO'): ID[p[0]]=(p[1].split('/')[-1],p[3])
for f in os.listdir(O): os.remove(O+f)
def jpg(i,n): i.convert('RGB').save(O+n+'.jpg',quality=92,subsampling=0)
def cut(o,n):   # an RGBA layer of the whole screen: only its used part; returns where it goes
    b=o.getbbox(); o.crop(b).save(O+n+'.png',optimize=True); return b
def lay(): return Image.new('RGBA',(W,H),(0,0,0,0))
def glowl(x,y,w,h,col,r=13):
    m=Image.new('L',(W,H),0); ImageDraw.Draw(m).rounded_rectangle((x-6,y-6,x+w+6,y+h+6),12,fill=255); m=m.filter(ImageFilter.GaussianBlur(r)).point(lambda v:min(255,int(v*1.5))); o=Image.new('RGBA',(W,H),col+(0,)); o.putalpha(m); return o
def shl(x,y,w,h):   # an empty layer with the soft shadow of a box
    m=Image.new('L',(W,H),0); ImageDraw.Draw(m).rectangle((x+4,y+6,x+w+3,y+h+5),fill=190); o=lay(); o.putalpha(m.filter(ImageFilter.GaussianBlur(5))); return o
def chrome(k,T,ground): # the two bars of a page with the neighbours' logos and the buttons, on a plain ground
    c=Image.new('RGB',(W,H),ground); si=[q[0] for q in S].index(k); b=bar(k,56)
    if b: shadow(c,b,0,0,d=5); c.paste(b,(0,0)); q=ImageOps.flip(b); shadow(c,q,0,H-46,d=-3); c.paste(q,(0,H-46))
    else:
        ImageDraw.Draw(c).rectangle((0,0,W,50),fill=(6,8,12)); ImageDraw.Draw(c).rectangle((0,H-46,W,H),fill=(6,8,12))
        rope=Image.open(N+'ees/diag_topmid.png').convert('RGBA'); bb=rope.getbbox(); rope=tile(rope.crop((0,bb[1],rope.width,bb[1]+22)),W,22); c.paste(rope,(0,42),rope); c.paste(rope,(0,H-56),rope)
    m=len(S)
    for side,sx,key in((-1,150,'L'),(1,W-150,'R')) if m>1 else ():
        kk=S[(si+side)%m][0]; put(c,symbol(key,30),16 if side<0 else W-16-43,27,cy=True); put(c,logo(kk,w=130,h=44,br=.8),sx,27,cx=True,cy=True)
    hit=[]
    for i,(key,t) in enumerate((('T','Music'),('S','Help'),('O','Back'))):
        z=plate(bbtn(k,'sml',False,140,40),t,24,T['font'],key); cx=W-16-(3-i)*148+8; put(c,z,cx,H-23,cy=True); hit.append((cx,H-23-z.height//2,z.width,z.height))
    return c,hit
X,Y,bw,bh=52,132,368,276; out=[]; games=[]; ser=[]; btns={}
for si,(k,n,gs) in enumerate(S):
    T=TH[k]; two=[]
    for ground in((0,0,0),(255,255,255)): two.append(chrome(k,T,ground)[0])
    hit=chrome(k,T,(0,0,0))[1]; B_,W_=(np.array(i).astype(float) for i in two); al=np.clip(255-(W_-B_).mean(2),0,255); a=np.zeros((H,W,4),'uint8'); a[...,3]=al.round(); a[...,:3]=np.clip(B_*255/np.maximum(al,1)[...,None],0,255); a[al<1]=0; c=Image.fromarray(a) # (drawn on black and on white: what differs is see-through)
    assert not a[78:H-78,:,3].any(),k; c.crop((0,0,W,78)).save(O+'top_%s.png'%k); c.crop((0,H-78,W,H)).save(O+'bot_%s.png'%k)
    o=lay(); z=logo(k,w=300,h=98).convert('RGBA'); a=Image.new('L',(W,H),0); a.paste(z.getchannel('A'),(W//2-z.width//2+3,56-z.height//2+5)); o.putalpha(a.filter(ImageFilter.GaussianBlur(5)).point(lambda v:int(v*.75))); o.alpha_composite(z,(W//2-z.width//2,56-z.height//2)); lb=cut(o,'logo_'+k)
    # the frame of the big picture: its shadow in the background, the frame itself as a layer over the picture
    f=lay()
    if k=='mpi':
        o=bevel(bevel(Image.new('RGB',(bw,bh)),((20,60,150),(16,44,120),(6,14,50)),0,8),T['cols'],0,10).convert('RGBA'); a=np.array(o); a[18:-18,18:-18,3]=0; o=Image.fromarray(a); f=shl(X-18,Y-18,o.width,o.height); f.alpha_composite(o,(X-18,Y-18))
    else:
        fr,pad,s=dict(aa=('aa5',(29,30,31,45),1),esc=('ees',(20,16,21,18),1),vq=('vqh',(20,22,20,24),1))[k]; o=rim(fr,bw,bh,pad,s)
        if k=='vq' and own('vqh'):
            e=Image.open(N+'vqh/diag_bottomright.png').convert('RGBA'); bm=ImageOps.flip(Image.open(N+'vqh/diag_bottommid.png').convert('RGBA')); rm=Image.open(N+'vqh/diag_rightmid.png').convert('RGBA')
            o.paste(tile(bm,o.width-170,87),(85,0)); o.paste(tile(ImageOps.flip(bm),o.width-170,87),(85,o.height-87)); o.paste(tile(ImageOps.mirror(rm),85,o.height-174),(0,87))
            for q,x,y in((e,o.width-85,o.height-87),(ImageOps.mirror(e),0,o.height-87),(ImageOps.flip(e),o.width-85,0),(ImageOps.flip(ImageOps.mirror(e)),0,0)): o.paste(q,(x,y))
            A=np.array(o); A[pad[1]+6:o.height-pad[3]-6,pad[0]+6:o.width-pad[2]-6,3]=0; o=Image.fromarray(A)
        f=shl(X-pad[0]//2,Y-pad[1]//2,bw+(pad[0]+pad[2])//2,bh+(pad[1]+pad[3])//2); f.alpha_composite(o,(X-pad[0],Y-pad[1]))
    A=np.array(f); q=np.array(lay()); q[...,3]=0; hole=np.zeros((H,W),bool); hole[Y:Y+bh,X:X+bw]=True; fo=lay(); fo.paste(o,(X-18,Y-18) if k=='mpi' else (X-pad[0],Y-pad[1])); A[hole]=np.array(fo)[hole]; f=Image.fromarray(A); fb=cut(f,'frame_'+k) # (only the frame itself over the picture, no shadow)
    ft=T['font'] if k!='vq' else BIGL
    for nm,over,t,ic in(('play',True,'Play','X'),('none',False,'Not Installed',None)):
        o=lay(); z=plate(bbtn(k,'lrg',over,250,56 if k!='vq' else 58),t,34 if k!='esc' else 32,ft,ic); o.alpha_composite(z,(X+bw//2-z.width//2,458-z.height//2)); btns[k,nm]=cut(o,nm+'_'+k)
    m=len(gs); cols,tw=(3,140) if m>5 else (2,144) if m>4 else (2,196); th=tw*3//4; gx,gy=20,(8 if m==5 else 12 if m>4 else 26); rows=-(-m//cols); al=rows*(th+14)+(rows-1)*gy; y=294-al//2+(8 if m>4 else 0); first=len(games)
    for r in range(rows):
        row=gs[r*cols:(r+1)*cols]; ww=len(row)*(tw+14)+(len(row)-1)*gx; x=702-ww//2
        for ci,q in enumerate(row):
            pc=cov(q,tw,th); o=shl(x,y,tw+14,th+14); o.paste(bevel(ImageEnhance.Brightness(pc).enhance(.85),T['cols'],False),(x,y)); cb=cut(o,'card_'+q)
            o=glowl(x,y,tw+14,th+14,T['glow']); o.paste(bevel(pc,T['sel'],True),(x,y)); sb=cut(o,'sel_'+q); jpg(cov(q,bw,bh),'big_'+q)
            games.append((q,)+ID[q]+(n if False else '',si,r,ci,x,y,tw+14,th+14)+sb[:2]+cb[:2]); x+=tw+14+gx
        y+=th+14+gy
    ser.append((k,first,m,cols,rows,fb[:2],btns[k,'play'],btns[k,'none'],hit,lb))
# home: the room with its two strips, and the four plates (each still, and chosen with its glow) as layers
import retro
c=home2(-1,0); jpg(c,'home'); hs=[]
for i in range(len(S)):
    for on in(0,1):
        p,l,x,y,n=retro.homeplate(i,on); o=lay(); a=Image.new('L',(W,H),0); a.paste(p.getchannel('A'),(x-p.width//2+(0 if on else 5),y-p.height//2+(0 if on else 7)))
        if on: o=Image.new('RGBA',(W,H),(255,220,110,0)); o.putalpha(a.filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.GaussianBlur(12)).point(lambda v:min(255,int(v*1.4))))
        else: o.putalpha(a.filter(ImageFilter.GaussianBlur(6)).point(lambda v:int(v*.8)))
        o.alpha_composite(p,(x-p.width//2,y-p.height//2)); o.alpha_composite(l,(x-l.width//2,y-l.height//2)); t,bb,m=label(GOLD,'%d Game%s'%(n,'s'*(n>1)),15); o.alpha_composite(t,(round(x-(bb[0]+bb[2])/2),round(y+(79 if S[i][0] in('mpi','aa') else 74)-m)))
        q=cut(o,'home%s_%d'%('on' if on else '',i)); hs.append((x,y,p.width,p.height,q[0],q[1]) if not on else q[:2])
hs=[hs[2*i]+hs[2*i+1] for i in range(len(S))]
# light: a soft dot, a star for the water, a band of shine, and mist that repeats sideways
def dot(n,f): yy,xx=np.mgrid[0:n,0:n]; v=np.clip(f((xx-n/2+.5)/(n/2),(yy-n/2+.5)/(n/2)),0,1); a=np.full((n,n,4),255,'uint8'); a[...,3]=(v*255).astype('uint8'); return Image.fromarray(a)
dot(32,lambda x,y:np.clip(1-np.hypot(x,y),0,1)**1.6).save(O+'dot.png'); dot(64,lambda x,y:np.clip(1-np.hypot(x,y),0,1)**5+np.exp(-abs(y)*30)*np.clip(1-abs(x),0,1)**2+np.exp(-abs(x)*30)*np.clip(1-abs(y),0,1)**2).save(O+'star.png')
v=np.zeros((276,200,4),'uint8')+255; yy,xx=np.mgrid[0:276,0:200]; u=(xx-60-(276-yy)*.29)/26; v[...,3]=(np.exp(-u*u)*95).astype('uint8'); Image.fromarray(v).save(O+'shine.png')
rg=np.random.default_rng(7); m=np.zeros((160,1024))
for f,amp in((3,1),(6,.6),(12,.35),(24,.18)):
    g=rg.random((max(2,f//3+2),f)); g=np.concatenate([g,g,g],1); m+=amp*np.array(Image.fromarray((g*255).astype('uint8')).resize((3072,160),Image.BICUBIC).crop((1024,0,2048,160))).astype(float)/255 # (its ends meet)
m=(m-m.min())/(m.max()-m.min()); m=np.clip((m-.3)*1.6,0,1)*np.sin(np.linspace(0,np.pi,160))[:,None]**1.2; a=np.zeros((160,1024,4),'uint8'); a[...,:3]=(196,208,226); a[...,3]=(m*150).astype('uint8'); Image.fromarray(a).save(O+'mist.png',optimize=True)
# help: a page in the look of Amazing Adventures
hw,hh=700,392; p=ImageOps.fit(Image.open('art/aa4/map_background.jpg').convert('RGB').crop((200,150,800,480)),(hw,hh),Image.LANCZOS); p=Image.blend(ImageEnhance.Brightness(p).enhance(1.12),Image.new("RGB",p.size,(236,212,164)),.62); o=lay(); o.paste(p,((W-hw)//2,(H-hh)//2)); fr=rim('aa5',hw,hh,(29,30,31,45),1); fx=(W-hw)//2-29; fy=(H-hh)//2-30; o.alpha_composite(fr,(fx,fy))
D=ImageDraw.Draw(o); dark=(58,34,14); y=(H-hh)//2+34; lab(o,INK,'How to use this collection',W//2,y,20,dark); y+=44
def line(icons,t):
    global y
    x=(W-hw)//2+36
    for i in icons: z=symbol(i,28); o.alpha_composite(z,(x,y-14)); x+=z.width+6
    i,bb,m=label(INK,t,14,dark); o.alpha_composite(i,((W-hw)//2+150-bb[0],round(y-m))); y+=36
line('X','Play the chosen game'); line('LR','Next or previous series'); line('T','Music on or off'); line('O','Back')
y+=4
for t in('Use the directional buttons, the left stick or touch to choose.','Rest on a game for a moment to see a preview.','Leaving a game brings you back to this collection.','Not Installed: copy the folder of that game','to ux0:data/popcap/ on the memory card.'):
    i,bb,m=label(INK,t,13,dark); o.alpha_composite(i,((W-hw)//2+36-bb[0],round(y-m))); y+=29
hb=cut(o,'help')
# every game's own things in the air: up to three small pictures from it, how each moves, and the weather. Moves: tumble rise blow flutter sway drift; weather: see main.c
import glob,fnmatch
MV=['tumble','rise','blow','flutter','sway','drift']; WX=['none','rain','snow','mist','embers','sand','bubbles','glitter','dust','beams','sun','storm']
FX={'mpi':('rsrc_MysteryPI','glitter',0x7fc8ff,[('sc_*fourleafclover','sway'),('sc_*townfair_coin1','tumble'),('sc_*bingoball*','tumble')]),'mpveg':('rsrc_MysteryPITheVegasHeist','glitter',0xffd24a,[('sc_casinoneon_pockerchip','tumble'),('fin2_slot_diamond','tumble'),('fin2_slot_heart','tumble')]),
'mpny':('rsrc_MysteryPITheNewYorkFortune','glitter',0xa8c4ff,[('match3_apple_01','tumble'),('match3_taxi_01','tumble'),('match3_badge_01','tumble')]),'mpla':('z_MysteryPILostinLosAngeles','beams',0xffe9b0,[('match3_star_01','rise'),('match3_ticket_01','tumble'),('match3_filmreel_01','tumble')]),
'mplon':('z_MysteryPITheLondonCaper','rain',0xb8c4d8,[('match3_crown_01','sway'),('match3_coin_01','tumble'),('match3_hat_01','tumble')]),'mpsf':('z_MysteryPIStoleninSanFrancisco','mist',0xd8d0c4,[('match3_crane_01','blow'),('match3_flower_01','sway')]),'mpine':('MPINE','dust',0xffd9a0,[('match3_leaf_01','sway'),('match3_leaf_01','blow'),('match3_pumpkin_01','tumble')]),
'aa1':('rsrc_AmazingAdventures','sand',0xf0cf90,[('puzzle_ankhfull','drift'),('sc_bar_scarab','flutter')]),'aa2':('rsrc_AmazingAdventures2','glitter',0xffffff,[('matchone_diamond_1','tumble'),('matchone_diamond_3','tumble')]),'aa3':('z_AmazingAdventures3','bubbles',0xc8f4ff,[('match3_shell_01','tumble'),('match3_coin_01','tumble'),('match3_ruby_01','tumble')]),
'aa4':('z_AmazingAdventures4','dust',0xffc890,[('match3_flower01','sway'),('match3_butterfly01','flutter'),('match3_firecracker01','rise')]),'aa5':('z_AmazingAdventures5','embers',0xff9a40,[('click2_coin_01','tumble'),('click2_cog_01','tumble'),('click2_compass_01','drift')]),
'eri':('z_EscapeRosecliffIsland','storm',0xaebcd8,[('match3_flower_01','sway'),('match3_moon_01','drift')]),'ewv':('z_EscapeWhisperValley','snow',0xffffff,[('match3_snowflake_01','sway'),('match3_snowflake_01','tumble')]),'ees':('z_EscapeTheEmeraldStar','mist',0xc4d0e2,[('match3_gem01','drift'),('match3_star01','drift')]),
'vqa':('z_VacationQuestAustralia','sun',0xffffff,[('match3_butterfly01','flutter'),('match3_flower01','sway'),('sc_*rt_boomerang1','blow')]),'vqh':('z_VacationQuestTheHawaiianIslands','sun',0xffffff,[('match3_flower101','sway'),('match3_butterfly101','flutter'),('match3_flower201','sway')])}
fx=[]
for q in games:
    d,wx,col,L=FX[q[0]]; A=[p for p in glob.glob(EX+d+'/**/*',recursive=True,include_hidden=True) if p.lower().endswith('.png')]; mv=[]
    for n,(pat,m) in enumerate(L):
        f=sorted(p for p in A if fnmatch.fnmatch(os.path.basename(p).lower(),pat+'.png') or fnmatch.fnmatch(os.path.basename(p).lower(),pat)); assert f,(q[0],pat)
        i=Image.open(f[0]).convert('RGBA'); i=i.crop(i.getchannel('A').point(lambda v:255 if v>90 else 0).getbbox()); s=56/max(i.size); i=i.resize((max(1,round(i.width*s)),max(1,round(i.height*s))),Image.LANCZOS); i.save(O+'fx_%s_%d.png'%(q[0],n)); mv.append(MV.index(m))
    fx.append((len(L),mv+[0]*(3-len(L)),WX.index(wx),col))
# how a series starts a game: Mystery P.I. a magnifying glass, Amazing Adventures the temple's door, Escape mist and lightning, Vacation Quest a postcard
def stone(n): # a wing of a stone door, drawn: blocks, each a little different, and a metal edge where the two meet
    r=np.random.default_rng(11 if n=='l' else 12); a=np.zeros((544,480,3)); y=0
    for j in range(7):
        x=-(j%2)*60
        while x<480: a[y:y+80,max(0,x):x+120]=np.array((132,104,68))*(.82+.3*r.random()); a[y:y+80,max(0,x):max(0,x)+3]*=.45; x+=120
        a[y:y+3]*=.45; a[y+3:y+6]*=1.2; y+=80
    g=np.array(Image.fromarray((r.random((136,120))*255).astype('uint8')).resize((480,544),Image.BICUBIC)).astype(float)/255; a*=(.8+.35*g)[...,None]; e=a[:,-26:] if n=='l' else a[:,:26]; e[:]=np.array((176,134,62))*(.6+.5*np.sin(np.linspace(0,np.pi,26)))[None,:,None]; return Image.fromarray(a.clip(0,255).astype('uint8'))
D1=EX+'rsrc_AmazingAdventures/.rsrc/RAWDATA/'; D1=D1 if os.path.isdir(D1) else EX+'rsrc_AmazingAdventures/'
for n,f in(('l','PUZZLE_DOORLEFT.JPG'),('r','PUZZLE_DOORRIGHT.JPG')):
    if not own('aa1'): i=stone(n); i.save(O+'door_%s.jpg'%n,quality=92,subsampling=0); continue
    i=Image.open(D1+f if os.path.exists(D1+f) else D1+f.lower()).convert('RGB'); h=round(i.width*544/480); y0=round(152-h/2); i=i.crop((0,y0,i.width,y0+h)).resize((480,544),Image.LANCZOS).filter(ImageFilter.UnsharpMask(2,80,2)); i.save(O+'door_%s.jpg'%n,quality=92,subsampling=0)
z=2; R=250; n=1; L=Image.new('RGBA',(760*z,760*z),(0,0,0,0)); d=ImageDraw.Draw(L); c=280*z
for k in range(46*z): # the handle, then the rim: bright in the middle of the metal, dark at its edges
    pass
import math
for w,co in((60,(26,18,12)),(52,(74,44,24)),(38,(120,74,40)),(20,(168,112,66)),(8,(206,152,98))): d.line((c+R*z*.74,c+R*z*.74,c+R*z*.74+230*z,c+R*z*.74+230*z),fill=co+(255,),width=w*z)
for r0,co in((26,(20,20,24)),(23,(92,94,104)),(18,(176,180,192)),(12,(236,240,248)),(7,(150,154,166)),(3,(52,54,62))): d.ellipse((c-(R+r0)*z,c-(R+r0)*z,c+(R+r0)*z,c+(R+r0)*z),fill=co+(255,))
a=np.array(L); yy,xx=np.mgrid[0:760*z,0:760*z]; r=np.hypot(xx-c,yy-c)/z; m=r<R; a[m]=0; sh=np.clip((r-R+34)/34,0,1)**2*120; a[m,3]=sh[m].astype('uint8'); u=(xx-c)/z/R; v=(yy-c)/z/R; g=np.clip(1-np.hypot((u+.38)/.5,(v+.52)/.3),0,1)*85; k2=m&(g>a[...,3]); a[k2,:3]=255; a[k2,3]=g[k2].astype('uint8')
Image.fromarray(a).resize((380,380),Image.LANCZOS).save(O+'lens.png',optimize=True); LENS=(280/2,250/2) # (middle and radius of the glass in lens.png)
p=Image.new('RGB',(408,316),(247,243,232)); p=Image.blend(p,Image.fromarray((np.random.default_rng(3).normal(238,7,(316,408,1)).clip(0,255)*np.array([1,.985,.94])).astype('uint8')),.6); ImageDraw.Draw(p).rectangle((19,19,388,296),fill=(20,20,20)); p.convert('RGBA').save(O+'postcard.png')
if own('mpine'): i=Image.open(EX+'MPINE/match3_stamp_01.png').convert('RGBA'); i=i.crop(i.getchannel('A').point(lambda v:255 if v>90 else 0).getbbox())
else: # a drawn stamp: white with a toothed edge, a sun over water
    i=Image.new('RGBA',(280,340),(250,247,238,255)); d=ImageDraw.Draw(i); [d.ellipse((x-9,y-9,x+9,y+9),fill=(0,0,0,0)) for x in range(0,281,28) for y in(0,340)]; [d.ellipse((x-9,y-9,x+9,y+9),fill=(0,0,0,0)) for y in range(0,341,28) for x in(0,280)]; d.rectangle((28,28,251,311),fill=(118,190,224)); d.ellipse((90,80,190,180),fill=(255,214,90)); d.rectangle((28,200,251,311),fill=(28,104,150))
i.resize((70,round(70*i.height/i.width)),Image.LANCZOS).save(O+'stamp.png')
bm=np.full((512,128,4),255,'uint8'); yy,xx=np.mgrid[0:512,0:128]; t=(512-yy)/512; w=6+54*t; bm[...,3]=(np.clip(1-np.abs(xx-64)/w,0,1)**1.4*np.clip(1-t,0,1)**.9*np.clip(t*14,0,1)*120).astype('uint8'); Image.fromarray(bm).save(O+'beam.png')
# the scene behind each game's page; without the file, its title picture (main.c)
import scenes
for q in games:
    i=scenes.scene(q[0])
    if i: jpg(i,'scene_'+q[0])
    else: print('  %s: no scene file, its title picture stands in'%q[0])
NG,NS=len(games),len(ser); assert sorted(q[0] for q in games)==sorted(OWN); KIND=dict(mpi=0,aa=1,esc=2,vq=3)
h='// made by bake.py: do not edit\ntypedef struct { const char *g, *exe, *id; int s, row, col, x, y, w, h, sx, sy, cx, cy; } l_game;\ntypedef struct { const char *k; int kind /* 0 Mystery P.I., 1 Amazing Adventures, 2 Escape, 3 Vacation Quest */, first, n, cols, rows, fx, fy, px, py, pw, ph, nx, ny, hit[3][4], lx, ly; } l_series;\n#define BIG_X %d\n#define BIG_Y %d\n#define BIG_W %d\n#define BIG_H %d\n#define HELP_X %d\n#define HELP_Y %d\n#define NG %d /* games */\n#define NS %d /* series */\nstatic const l_game GM[NG] = {\n'%(X,Y,bw,bh,hb[0],hb[1],NG,NS)
for g in games: h+='  { "%s", "%s", "%s", %s },\n'%(g[0],g[1],g[2],', '.join(map(str,g[4:])))
h+='};\nstatic const l_series SR[NS] = {\n'
for k,a,m,co,ro,f,p,q,hit,lb in ser: h+='  { "%s", %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, { %s }, %d, %d },\n'%(k,KIND[k],a,m,co,ro,f[0],f[1],p[0],p[1],p[2]-p[0],p[3]-p[1],q[0],q[1],', '.join('{ %d, %d, %d, %d }'%z for z in hit),lb[0],lb[1])
h+='};\n// the plates: middle, size, where the still and the chosen picture go\nstatic const int HM[NS][8] = { %s };\n'%', '.join('{ '+', '.join(map(str,q))+' }' for q in hs)
h+='// what flies about on the page of each game: how many pictures, how each moves, the weather, its colour (0xRRGGBB)\nenum { M_TUMBLE, M_RISE, M_BLOW, M_FLUTTER, M_SWAY, M_DRIFT };\nenum { %s };\nstatic const struct { int n, mv[3], wx; unsigned rgb; } FX[NG] = { %s };\n'%(', '.join('W_'+w.upper() for w in WX),', '.join('{ %d, { %d, %d, %d }, %d, 0x%06x }'%(n,*mv,w,c) for n,mv,w,c in fx))
open(os.environ['LAYOUT'],'w').write(h); print(len(os.listdir(O)),'files',sum(os.path.getsize(O+f) for f in os.listdir(O))>>10,'KB')

import subprocess; subprocess.run(['./sfx.sh',O]+[EX+EXD[g] for g in OWN],check=True)
if used: print('stand-ins for',len(used),'pictures of games that are not here')
