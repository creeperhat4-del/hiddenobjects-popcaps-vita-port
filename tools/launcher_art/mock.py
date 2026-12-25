from own import *
from PIL import Image,ImageDraw,ImageEnhance,ImageFilter,ImageOps
from gfont import F
import math
W,H=960,544
HEAD=F('tmp/ees_head.png',.70); HAND=F('tmp/fnt_dialogscript.png'); INK=F('tmp/fnt_menu_primary_up.png'); MED=F('tmp/fnt_ui_dialogdata_medium.png',.74); GOLD=F('tmp/fnt_ui_dialogheader.png',.78); SCR=F('tmp/fnt_scores_script.png')
# game: title, picture, part of it without frame/logo
G={'mpi':('The Lottery Ticket','map_background.jpg',(30,40,613,560)),
'mpveg':('The Vegas Heist','map_backgroundstart.jpg',(30,60,626,540)),
'mpny':('The New York Fortune','map_background_02start.jpg',(10,10,646,485)),
'mpla':('Lost in Los Angeles','map_background03_start.jpg',(30,60,626,540)),
'mplon':('The London Caper','map_background01_start.jpg',(30,60,626,540)),
'mpsf':('Stolen in San Francisco','map_background08_start.jpg',(40,60,853,700)),
'mpine':('The Curious Case of Counterfeit Cove','map_background01_start.jpg',(40,60,847,700)),
'aa1':('The Lost Tomb','map_background.jpg',(0,60,560,480)),
'aa2':('Around the World','map_background.jpg',(180,0,800,525)),
'aa3':('The Caribbean Secret','title_background.jpg',(0,60,800,560)),
'aa4':('The Forgotten Dynasty','title_background.jpg',(60,40,1024,728)),
'aa5':('Riddle of the Two Knights','mm_background.jpg',(60,90,960,690)),
'eri':('Rosecliff Island','map_background_01start.jpg',(0,0,800,542)),
'ewv':('Whisper Valley','map_background_03start.jpg',(0,0,800,542)),
'ees':('The Emerald Star','map_background_03start.jpg',(60,40,964,700)),
'vqa':('Australia','menu_background.jpg',(0,60,1024,768)),
'vqh':('The Hawaiian Islands','title_background.jpg',(0,0,1024,768))}
S=[('mpi','Mystery P.I.',['mpi','mpveg','mpny','mpla','mplon','mpsf','mpine']),
('aa','Amazing Adventures',['aa1','aa2','aa3','aa4','aa5']),
('esc','Escape',['eri','ewv','ees']),('vq','Vacation Quest',['vqa','vqh'])]
S=[(k,n,[g for g in gs if g in OWN]) for k,n,gs in S]; S=[s for s in S if s[2]] # (only what this person has)
def pic(g,w,h):
    _,f,b=G[g]; return ImageOps.fit(Image.open('art/%s/%s'%(g,f)).convert('RGB').crop(b),(w,h),Image.LANCZOS)
def fill(f,w=W,h=H,c=(.5,.5),br=1,sat=1):
    i=ImageOps.fit(Image.open('art/'+f).convert('RGB'),(w,h),Image.LANCZOS,centering=c)
    return ImageEnhance.Brightness(ImageEnhance.Color(i).enhance(sat)).enhance(br)
def logo(n,w=None,h=None,br=1):
    i=Image.open('cut/%s.png'%n); s=min((w or 9e9)/i.width,(h or 9e9)/i.height); i=i.resize((round(i.width*s),round(i.height*s)),Image.LANCZOS)
    if br!=1: a=i.getchannel('A'); i=ImageEnhance.Brightness(i.convert('RGB')).enhance(br).convert('RGBA'); i.putalpha(a)
    return i
def shadow(c,i,x,y,r=7,o=170,d=4):
    s=Image.new('L',(i.width+6*r,i.height+6*r),0); s.paste(i.getchannel('A') if i.mode=='RGBA' else 255,(3*r,3*r)+(() if i.mode=='RGBA' else (3*r+i.width,3*r+i.height)))
    s=s.filter(ImageFilter.GaussianBlur(r)).point(lambda v:v*o//255); c.paste((0,0,0),(x-3*r+d,y-3*r+d),s)
def put(c,i,x,y,cx=False,cy=False,sh=True):
    if cx:x-=i.width//2
    if cy:y-=i.height//2
    x,y=int(x),int(y)
    if sh: shadow(c,i,x,y)
    c.paste(i,(x,y),i if i.mode=='RGBA' else None); return x+i.width
def frame(i,b=4,gold=False):
    w,h=i.size; o=Image.new('RGB',(w+2*b+4,h+2*b+4),(18,18,20)); d=ImageDraw.Draw(o)
    for k in range(b):
        t=k/max(1,b-1); t=1-abs(2*t-1); c=(int(120+125*t),int(88+115*t),int(30+70*t)) if gold else (int(80+60*t),)*3
        d.rectangle((1+k,1+k,w+2*b+2-k,h+2*b+2-k),outline=c)
    o.paste(i,(b+2,b+2)); return o
def polaroid(i,b=8,foot=24,ang=0,txt=None,on=False):
    w,h=i.size; o=Image.new('RGBA',(w+2*b,h+b+foot),(236,230,214,255)); o.paste(i,(b,b))
    ImageDraw.Draw(o).rectangle((b-1,b-1,b+w,b+h),outline=(120,112,98))
    if txt:
        t=SCR.img(txt,min(foot-2,26))
        if t.width>w+b: t=t.resize((w+b,round(t.height*(w+b)/t.width)),Image.LANCZOS)
        o.alpha_composite(t,((o.width-t.width)//2,h+b+(foot-t.height)//2))
    if on:
        p=Image.new('RGBA',(o.width+12,o.height+12),(222,172,70,255)); ImageDraw.Draw(p).rectangle((2,2,p.width-3,p.height-3),outline=(255,232,160),width=2); p.paste(o,(6,6)); o=p
    q=Image.new('RGBA',(o.width+4,o.height+4),(0,0,0,0)); q.paste(o,(2,2)); return q.rotate(ang,Image.BICUBIC,expand=True)
def btn(k,s=26):
    z=4; n=s*z; w=n if k in'XOTS' else int(n*1.45); i=Image.new('RGBA',(w,n),(0,0,0,0)); d=ImageDraw.Draw(i)
    r=n//2 if k in'XOTS' else n//4
    d.rounded_rectangle((0,0,w-1,n-1),r,fill=(150,150,155,255)); d.rounded_rectangle((z,z,w-1-z,n-1-z),r-z,fill=(34,35,40,255))
    a,b=n*.32,n*.68; q=int(n*.08)
    if k=='X': d.line((a,a,b,b),fill=(140,180,235),width=q); d.line((a,b,b,a),fill=(140,180,235),width=q)
    elif k=='O': d.ellipse((a-q/2,a-q/2,b+q/2,b+q/2),outline=(235,120,110),width=q)
    elif k=='T': d.polygon((n/2,n*.25,n*.75,n*.66,n*.25,n*.66),outline=(110,215,170),width=q)
    elif k=='S': d.rectangle((a,a,b,b),outline=(225,150,205),width=q)
    else: t=HEAD.img(k,int(n*.95),(235,235,235)); i.alpha_composite(t,((w-t.width)//2+4,int(n*.05)))
    return i.resize((w//z,s),Image.LANCZOS)
def prompts(c,l,y=516,right=930):
    xs=[(btn(k),MED.img(t,22)) for k,t in l]; x=right-sum(a.width+b.width+26 for a,b in xs)+26
    for a,b in xs: x=put(c,a,x,y,cy=True); x=put(c,b,x+6,y,cy=True,sh=False)+20
def text(c,f,t,x,y,h,cx=False,maxw=None,col=None):
    i=f.img(t,h,col)
    if maxw and i.width>maxw:i=i.resize((maxw,round(i.height*maxw/i.width)),Image.LANCZOS)
    return put(c,i,x,y,cx=cx,sh=False)
def shade(c,y0,y1,a0,a1):
    m=Image.new('L',(1,y1-y0)); [m.putpixel((0,k),int(a0+(a1-a0)*k/(y1-y0))) for k in range(y1-y0)]; c.paste((0,0,0),(0,y0),m.resize((W,y1-y0)))
def vign(c):
    m=Image.new('L',(96,54)); m.putdata([int(min(150,170*(((x-48)/48)**2*.5+((y-27)/27)**2*.5))) for y in range(54) for x in range(96)]); c.paste((0,0,0),(0,0),m.resize((W,H),Image.BICUBIC))
# ---------- 1: series first
PAN={'mpi':('mpny/map_background_01start.jpg',(.5,.5)),'aa':('aa4/title_background.jpg',(.75,.4)),'esc':('eri/map_background_03start.jpg',(.55,.5)),'vq':('vqh/title_background.jpg',(.4,.5))}
def home(sel):
    c=Image.new('RGB',(W,H),(10,10,12)); x=0; ws=[390 if i==sel else 190 for i in range(4)]
    for i,(k,n,gs) in enumerate(S):
        f,ce=PAN[k]; on=i==sel; w=ws[i]; p=fill(f,w-4,H,ce,1 if on else .42,1 if on else .6); c.paste(p,(x+2,0)); x+=w
    shade(c,360,H,0,215); x=0
    for i,(k,n,gs) in enumerate(S):
        on=i==sel; w=ws[i]; put(c,logo(k,w=w-(50 if on else 34),h=150,br=1 if on else .75),x+w//2,300 if on else 330,cx=True,cy=True)
        text(c,HEAD,'%d games'%len(gs),x+w//2,392,30 if on else 24,cx=True)
        if on:
            d=ImageDraw.Draw(c)
            for q,cc in enumerate([(70,50,18),(190,145,60),(255,225,150),(190,145,60),(70,50,18)]): d.rectangle((x+2+q,q,x+w-3-q,H-1-q),outline=cc)
        x+=w
    prompts(c,[('X','Open'),('O','Exit')],right=945); return c
# ---------- series page
PB={'mpi':('mpine/menu_background.jpg',(.5,1),.52),'aa':('aa5/mm_background.jpg',(.5,.5),.68),'esc':('ewv/map_background_01start.jpg',(.5,.6),.75),'vq':('vqh/map_background.jpg',(.5,.5),.85)}
def page(si,gi):
    k,n,gs=S[si]; f,ce,br=PB[k]
    if k=='mpi': c=ImageOps.fit(Image.open('art/'+f).convert('RGB').crop((0,300,1024,705)),(W,H),Image.LANCZOS); c=ImageEnhance.Brightness(c).enhance(br)
    elif k=='aa': c=ImageEnhance.Brightness(ImageOps.fit(Image.open('art/'+f).convert('RGB').crop((0,85,1024,690)),(W,H),Image.LANCZOS)).enhance(br)
    else: c=fill(f,c=ce,br=br)
    vign(c); shade(c,0,90,200,90)
    # series along the top
    put(c,btn('L'),18,40,cy=True); put(c,btn('R'),W-18-37,40,cy=True)
    xs=[180,390,600,800]
    for i,(kk,_,_) in enumerate(S): put(c,logo(kk,w=190 if i==si else 120,h=70 if i==si else 38,br=1 if i==si else .5),xs[i],40,cx=True,cy=True,sh=i==si)
    g=gs[gi]; h=frame(pic(g,440,264),5,True); put(c,h,40,98)
    text(c,GOLD,n,530,128,30); t=G[g][0]; ws=t.split(); y=168; line=''
    for w in ws+[None]:
        if w and HEAD.img((line+' '+w).strip(),40).width<390: line=(line+' '+w).strip(); continue
        text(c,HEAD,line,530,y,40); y+=42; line=w or ''
    text(c,MED,'Game %d of %d in this series'%(gi+1,len(gs)),530,y+14,24); text(c,MED,'Saved game found',530,y+42,24)
    m=len(gs); tw=116 if m>5 else 150; th=72 if m>5 else 88; gap=14; x=(W-(m*tw+(m-1)*gap))//2; y=398
    for i,q in enumerate(gs):
        p=pic(q,tw,th); on=i==gi
        if not on:p=ImageEnhance.Brightness(p).enhance(.62)
        p=frame(p,4 if on else 1,on); put(c,p,x+tw//2,y+th//2,cx=True,cy=True); x+=tw+gap
    prompts(c,[('X','Play'),('T','Music'),('O','Back')]); return c
# ---------- 2: one desk
def desk(si,gi):
    c=ImageEnhance.Brightness(Image.open('art/aa5/mm_background.jpg').convert('RGB').crop((90,330,790,727)).resize((W,H),Image.LANCZOS)).enhance(.42); vign(c)
    x=26
    for i,(k,n,gs) in enumerate(S):
        on=i==si; w=222; h=78 if on else 62; tab=Image.open('art/aa4/map_background.jpg').convert('RGB').crop((90,90,90+w,90+h)); tab=ImageEnhance.Brightness(tab).enhance(.95 if on else .4)
        o=Image.new('RGBA',(w,h)); m=Image.new('L',(w,h),0); ImageDraw.Draw(m).rounded_rectangle((0,-20,w-1,h-1),12,fill=255); o.paste(tab,(0,0),m); put(c,o,x,0)
        text(c,INK,n,x+w//2,(h-34)//2-2,34,cx=True,maxw=w-20,col=None if on else (165,150,120)); x+=w+7
    k,n,gs=S[si]; m=len(gs)
    pos=[(0,0,0)]*m; side=[i for i in range(m) if i!=gi]
    slots=[(130,190,5),(150,385,-6),(330,165,-3),(330,405,4),(640,165,3),(640,405,-4),(820,190,-5),(820,385,6)]
    use=[slots[i] for i in ([0,1,6,7,2,3,4,5][:len(side)] if m!=7 else [0,1,2,3,6,7])]
    if m==7: use=[(108,180,5),(100,320,-4),(225,425,3),(738,425,-3),(862,180,-5),(864,320,4)]
    for q,(px,py,a) in zip(side,use): put(c,polaroid(ImageEnhance.Brightness(pic(gs[q],150,104)).enhance(.85),ang=a,txt=G[gs[q]][0]),px,py,cx=True,cy=True)
    put(c,polaroid(pic(gs[gi],350,226),b=11,foot=44,ang=-1.5,txt=G[gs[gi]][0],on=True),482,240,cx=True,cy=True)
    put(c,btn('L',22),6,100,cy=True); put(c,btn('R',22),W-40,100,cy=True)
    shade(c,494,H,0,190); prompts(c,[('X','Play'),('T','Music'),('O','Exit')]); return c
# ---------- 3: map
LOC={'mpi':(165,190),'mpveg':(78,196),'mpny':(196,186),'mpla':(66,207),'mplon':(349,152),'mpsf':(58,192),'mpine':(207,176),'aa1':(438,232),'aa2':(368,178),'aa3':(180,258),'aa4':(640,190),'aa5':(340,212),'eri':(268,215),'ewv':(180,178),'ees':(290,270),'vqa':(722,392),'vqh':(14,262)}
def world(si,gi):
    z=1.2; m=Image.open('art/aa2/map_background.jpg').convert('RGB').resize((960,630),Image.LANCZOS); oy=52; c=ImageEnhance.Brightness(m.crop((0,oy,W,oy+H))).enhance(.72); vign(c)
    pt=lambda g:(LOC[g][0]*z,LOC[g][1]*z-oy); k,n,gs=S[si]; d=ImageDraw.Draw(c)
    COL={'mpi':(200,50,45),'aa':(225,165,50),'esc':(110,120,200),'vq':(60,175,160)}
    shade(c,0,84,215,120)
    xs=[180,390,600,800]
    put(c,btn('L'),18,40,cy=True); put(c,btn('R'),W-55,40,cy=True)
    for i,(kk,_,_) in enumerate(S): put(c,logo(kk,w=190 if i==si else 120,h=66 if i==si else 38,br=1 if i==si else .5),xs[i],40,cx=True,cy=True,sh=i==si)
    def pin(p,cc,r):
        x,y=p; d.ellipse((x-r+2,y-r+3,x+r+2,y+r+3),fill=(20,16,12)); d.ellipse((x-r,y-r,x+r,y+r),fill=cc); d.ellipse((x-r*.5,y-r*.6,x,y-r*.1),fill=tuple(min(255,v+90) for v in cc))
    for j,(kk,_,gg) in enumerate(S):
        for q in gg:
            if j!=si: pin(pt(q),tuple(int(v*.55) for v in COL[kk]),4)
    g=gs[gi]; mm=len(gs); tw=112 if mm>5 else 150; th=70 if mm>5 else 92; gap=14; x=(W-(mm*tw+(mm-1)*gap))//2; y=398
    shade(c,350,H,0,190)
    cx=x+gi*(tw+gap)+tw//2; P=pt(g)
    d.line((P[0],P[1],cx,y),fill=(120,20,18),width=4); d.line((P[0],P[1]-1,cx,y-1),fill=(205,60,50),width=2)
    for q in gs: pin(pt(q),COL[k],10 if q==g else 6)
    card=polaroid(pic(g,250,158),b=9,foot=34,ang=2,txt=G[g][0]); put(c,card,770 if P[0]<560 else 220,235,cx=True,cy=True)
    for i,q in enumerate(gs):
        on=i==gi; p=pic(q,tw,th); p=p if on else ImageEnhance.Brightness(p).enhance(.62); put(c,frame(p,4 if on else 1,on),x+tw//2,y+th//2,cx=True,cy=True); x+=tw+gap
    prompts(c,[('X','Play'),('T','Music'),('O','Exit')]); return c
if __name__=='__main__':
    home(0).save('mock1_home.png'); page(0,4).save('mock1_mystery.png'); page(1,3).save('mock1_adventures.png'); page(2,0).save('mock1_escape.png'); page(3,1).save('mock1_vacation.png')
    desk(0,4).save('mock2_desk.png'); world(0,4).save('mock3_map.png')
    for n,fs in(('look1',['mock1_home','mock1_mystery','mock1_adventures','mock1_escape']),('look2',['mock1_vacation','mock2_desk','mock3_map'])):
        s=Image.new('RGB',(1930,1098))
        for i,f in enumerate(fs): s.paste(Image.open(f+'.png'),(i%2*970,i//2*554))
        s.save('tmp/%s.png'%n)
