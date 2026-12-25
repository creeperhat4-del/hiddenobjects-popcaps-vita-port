from mock import *
import numpy as np
N='../mpine/newart/'
CB={'mpi':(80,80,700,545),'mpveg':(120,40,700,475),'mpny':(120,75,680,495),'mpla':(110,80,690,515),'mplon':(110,90,690,525),'mpsf':(90,70,710,535),'mpine':(110,85,690,520),'aa1':(160,95,690,492),'aa2':(80,40,740,535),'aa3':(110,30,770,525),'aa4':(80,30,740,525),'aa5':(70,15,730,510),'eri':(85,75,705,540),'ewv':(70,60,710,540),'ees':(75,50,725,538),'vqa':(55,90,700,574),'vqh':(85,95,715,567)}
def pic43(g): # the two wide Escape pictures: whole logo with air around it, a little more sky and water mirrored on
    i=Image.open('card/%s.png'%g).convert('RGB')
    if g not in('eri','ewv'): return i.crop(CB[g])
    x0,x1={'eri':(48,748),'ewv':(50,750)}[g]; t,b=70,528; i=i.crop((x0,t,x1,b)); o=Image.new('RGB',(x1-x0,(x1-x0)*3//4)); d=(o.height-i.height)//2
    m=ImageOps.flip(i); o.paste(m,(0,d-i.height)); o.paste(m,(0,d+i.height)); o.paste(i,(0,d)); return o
def cov(g,w,h): return ImageOps.fit(pic43(g),(w,h),Image.LANCZOS)
def three(i,w,l,r,h=None):   # keep both ends, lengthen only the plain middle
    if h: s=h/i.height; i=i.resize((round(i.width*s),h),Image.LANCZOS); l=round(l*s); r=round(r*s)
    o=Image.new('RGBA',(w,i.height)); o.paste(i.crop((0,0,l,i.height)),(0,0)); o.paste(i.crop((l,0,i.width-r,i.height)).resize((w-l-r,i.height),Image.LANCZOS),(l,0)); o.paste(i.crop((i.width-r,0,i.width,i.height)),(w-r,0)); return o
def tile(i,w,h):
    o=Image.new('RGBA',(w,h)); [o.paste(i,(x,y)) for x in range(0,w,i.width) for y in range(0,h,i.height)]; return o
def rim(g,w,h,pad,s=1,swap={}):    # the game's own window frame round a w x h picture
    if not own(g): return frame_(KEY[g],w,h,pad)
    P={k:Image.open(N+g+'/diag_'+swap.get(k,k)+'.png').convert('RGBA') for k in('topleft','topmid','topright','leftmid','rightmid','bottomleft','bottommid','bottomright')}
    if s!=1: P={k:v.resize((max(1,round(v.width*s)),max(1,round(v.height*s))),Image.LANCZOS) for k,v in P.items()}
    l,t,r,b=pad; W2,H2=w+l+r,h+t+b; o=Image.new('RGBA',(W2,H2)); a,c,d,e=P['topleft'],P['topright'],P['bottomleft'],P['bottomright']
    o.paste(tile(P['topmid'],W2-a.width-c.width,a.height),(a.width,0)); o.paste(tile(P['bottommid'],W2-d.width-e.width,d.height),(d.width,H2-d.height))
    o.paste(tile(P['leftmid'],a.width,H2-a.height-d.height),(0,a.height)); o.paste(tile(P['rightmid'],c.width,H2-c.height-e.height),(W2-c.width,c.height))
    for q,x,y in((a,0,0),(c,W2-c.width,0),(d,0,H2-d.height),(e,W2-e.width,H2-e.height)): o.paste(q,(x,y))
    return o
def bevel(i,cols,on,b=7):    # chunky raised border round a small cover
    w,h=i.size; o=Image.new('RGB',(w+2*b,h+2*b)); d=ImageDraw.Draw(o); hi,mid,lo=cols
    for k in range(b):
        t=k/(b-1); e=lambda u,v:tuple(int(u[z]+(v[z]-u[z])*t) for z in range(3))
        A,B=e(hi,mid),e(lo,mid)
        if k>=b-2: A,B=lo,hi
        d.line((k,k,w+2*b-1-k,k),fill=A); d.line((k,k,k,h+2*b-1-k),fill=A); d.line((k,h+2*b-1-k,w+2*b-1-k,h+2*b-1-k),fill=B); d.line((w+2*b-1-k,k,w+2*b-1-k,h+2*b-1-k),fill=B)
    o.paste(i,(b,b)); return o
def glow(c,x,y,w,h,col,r=13):
    m=Image.new('L',(W,H),0); ImageDraw.Draw(m).rounded_rectangle((x-6,y-6,x+w+6,y+h+6),12,fill=255); m=m.filter(ImageFilter.GaussianBlur(r)).point(lambda v:min(255,int(v*1.5))); c.paste(col,(0,0),m)
def crop43(f,box,br=1): return ImageEnhance.Brightness(ImageOps.fit(Image.open(f).convert('RGB').crop(box),(W,H),Image.LANCZOS)).enhance(br)
B1,B2=F('../mpine/newart/mpine/fnt_menubtnup.png',.83),F('../mpine/newart/aa4/fnt_menubtn_over.png',.76)
BIG=F('../mpine/newart/mpine/fnt_primaryup.png',.92); BIGL=F('../mpine/newart/mpine/fnt_congratulations_med.png',.74)
def solid(i,t=130):   # box of what is really visible, without the soft shadow
    return i.getchannel('A').point(lambda v:255 if v>t else 0).getbbox()
def label(font,t,cap,col=None):   # text whose capitals are `cap` high; returns picture, box of the letters, middle line of the capitals
    r=solid(font.img('H')); s=cap/(r[3]-r[1]); i=font.img(t,round(font.h*s),col); s=i.height/font.h; bb=solid(i); return i,bb,(r[1]+r[3])/2*s
def lab(c,font,t,x,y,cap,col=None):   # centred on x, capitals centred on y
    i,bb,m=label(font,t,cap,col); p=(round(x-(bb[0]+bb[2])/2),round(y-m)); c.alpha_composite(i,p) if c.mode=='RGBA' else c.paste(i,p,i)
def symbol(k,s):   # button symbol, letter centred by its visible shape
    z=6; n=s*z; w=n if k in 'XOTS' else round(n*1.42); i=Image.new('RGBA',(w,n),(0,0,0,0)); d=ImageDraw.Draw(i); r=n//2 if k in 'XOTS' else round(n*.26); e=round(n*.055)
    d.rounded_rectangle((0,0,w-1,n-1),r,fill=(16,16,20,255)); d.rounded_rectangle((e//2,e//2,w-1-e//2,n-1-e//2),r-e//2,fill=(168,170,178,255)); d.rounded_rectangle((e*3//2,e*3//2,w-1-e*3//2,n-1-e*3//2),r-e*3//2,fill=(34,35,42,255))
    q=round(n*.085); m=n/2
    if k=='X': h=n*.19; [(d.line((m-h,m-h*f,m+h,m+h*f),fill=(150,190,245),width=q)) for f in(1,-1)]
    elif k=='O': h=n*.235; d.ellipse((m-h,m-h,m+h,m+h),outline=(245,120,110),width=q)
    elif k=='S': h=n*.2; d.rectangle((m-h,m-h,m+h,m+h),outline=(235,150,210),width=q)
    elif k=='T': h=n*.27; y=m-n*.03; d.polygon([(m,y-h),(m+h*.9,y+h*.62),(m-h*.9,y+h*.62)],outline=(110,220,170),width=q)
    else:
        lt=INK.img(k,n,(238,238,240)); bb=solid(lt); lt=lt.crop(bb); h=round(n*.5); lt=lt.resize((round(lt.width*h/lt.height),h),Image.LANCZOS); i.alpha_composite(lt,((w-lt.width)//2,(n-h)//2))
    return i.resize((w//z,s),Image.LANCZOS)
def plate(im,t,h,font,ico=None,dy=0):   # symbol + text as one block in the middle of the button's face
    im=im.copy(); f=solid(im,215); fh=f[3]-f[1]; big=fh>40 or h>28; q=.84 if font is B2 and im.getpixel((im.width//2,f[1]+2))[2]<im.getpixel((im.width//2,f[1]+2))[0]+25 else 1; cx,cy=(f[0]+f[2])/2,(f[1]+f[3])/2
    cap=round(fh*(.5+q/2)*(.40 if big else .42)); s=round(fh*q*(.72 if big else .70)); T,bb,m=label(font,t,cap); b=symbol(ico,s) if ico else None; g=round(cap*.6); tw=bb[2]-bb[0]+(b.width+g if b else 0); x=cx-tw/2
    if b: im.alpha_composite(b,(round(x),round(cy-s/2))); x+=b.width+g
    im.alpha_composite(T,(round(x-bb[0]),round(cy-m))); return im
def bt(f,w,h=None,l=24,r=24): return three(Image.open('art/'+f).convert('RGBA'),w,l,r,h)
def rmask(i,r,box):
    i=i.convert('RGBA').crop(box); m=Image.new('L',(i.width*4,i.height*4),0); ImageDraw.Draw(m).rounded_rectangle((0,0,m.width-1,m.height-1),r*4,fill=255); i.putalpha(m.resize(i.size,Image.LANCZOS)); return i
TH={
'mpi':dict(bg=lambda:crop43('art/mpveg/mm_background.jpg',(0,20,800,473),1),btn='mpi/btn_%sdialog%s.png',font=B1,cols=((245,248,252),(150,160,175),(52,58,70)),sel=((255,150,130),(200,30,25),(80,8,8)),glow=(255,70,50)),
'aa':dict(bg=lambda:crop43('art/aa4/map_background.jpg',(0,60,1024,640),.92),btn='aa1/btn_%sdialog%s.png',font=INK,cols=((190,140,80),(120,78,38),(45,26,10)),sel=((255,240,160),(230,170,40),(110,66,8)),glow=(255,205,70)),
'esc':dict(bg=lambda:crop43('art/eri/map_background_01start.jpg',(0,20,800,473),1.1),btn='ewv/btn_%sdialog%s.png',font=B2,cols=((130,135,130),(66,70,68),(18,20,20)),sel=((250,225,165),(170,135,75),(60,44,18)),glow=(190,205,255)),
'vq':dict(bg=lambda:crop43('art/vqh/mm_background.jpg',(0,90,1024,670),1),btn=None,font=B2,cols=((240,196,130),(180,122,62),(82,46,16)),sel=((255,255,235),(255,214,90),(170,100,20)),glow=(255,245,170))}
def bbtn(k,size,over,w,h=None):
    if k=='vq':
        i=Image.open('art/vqh/mm_textbox.png').convert('RGBA'); i=i.crop(i.getbbox()); i=i.crop((0,0,i.width,i.height)); 
        L=i.crop((0,0,150,i.height)); R=i.crop((i.width-150,0,i.width,i.height)); o=Image.new('RGBA',(300,i.height)); o.paste(L,(0,0)); o.paste(R,(150,0)); o=o.resize((round(300*(h or 46)/i.height),h or 46),Image.LANCZOS); o=three(o,w,20,20)
        if over: a=o.getchannel('A'); o=ImageEnhance.Brightness(o.convert('RGB')).enhance(1.7).convert('RGBA'); o.putalpha(a)
        return o
    i=Image.open('art/'+TH[k]['btn']%(size,'over' if over else 'up')).convert('RGBA'); i=i.crop(i.getbbox()); return three(i,w,40,40,h)
def bar(k,h):
    if not own({'mpi':'mpine','esc':'ees'}.get(k,'aa3')): return bar_(k,W,h)
    if k=='mpi': i=Image.open('art/mpine/menu_background.jpg').convert('RGB').crop((0,0,1024,58)); 
    elif k=='aa': i=Image.open('art/aa3/mm_background.jpg').convert('RGB').crop((0,0,800,57))
    elif k=='esc': i=Image.open('art/ees/title_background.jpg').convert('RGB').crop((0,0,1,1)); return None
    else: i=Image.open('art/aa3/mm_background.jpg').convert('RGB').crop((0,0,800,57)) 
    return i.resize((W,h),Image.LANCZOS)
def series(si,gi):
    k,n,gs=S[si]; T=TH[k]; c=T['bg'](); g=gs[gi]
    # beams at top and bottom, like the games' own menus
    b=bar(k,56)
    if b: shadow(c,b,0,0,d=5); c.paste(b,(0,0)); q=ImageOps.flip(b); shadow(c,q,0,H-46,d=-3); c.paste(q,(0,H-46))
    else:
        ImageDraw.Draw(c).rectangle((0,0,W,50),fill=(6,8,12)); ImageDraw.Draw(c).rectangle((0,H-46,W,H),fill=(6,8,12))
        rope=Image.open(N+'ees/diag_topmid.png').convert('RGBA'); bb=rope.getbbox(); rope=tile(rope.crop((0,bb[1],rope.width,bb[1]+22)),W,22); c.paste(rope,(0,42),rope); c.paste(rope,(0,H-56),rope)
    # neighbours left and right of the series logo
    m=len(S)
    for side,sx,key in((-1,150,'L'),(1,W-150,'R')) if m>1 else ():
        kk=S[(si+side)%m][0]; put(c,symbol(key,30),16 if side<0 else W-16-43,27,cy=True); put(c,logo(kk,w=130,h=44,br=.8),sx,27,cx=True,cy=True)
    put(c,logo(k,w=300,h=98),W//2,56,cx=True,cy=True)
    # big title card in the series' frame
    bw,bh=368,276; X,Y=52,132; p=cov(g,bw,bh)
    if k=='mpi':
        f=Image.open('art/mpveg/mm_backgrounddialog.jpg').convert('RGB'); 
        out=bevel(bevel(p,((20,60,150),(16,44,120),(6,14,50)),0,8),T['cols'],0,10); put(c,out,X-18,Y-18)
    else:
        fr,pad,s=dict(aa=('aa5',(29,30,31,45),1),esc=('ees',(20,16,21,18),1),vq=('vqh',(20,22,20,24),1))[k]
        if k=='vq' and own('vqh'):
            out=rim('vqh',bw,bh,pad); e=Image.open(N+'vqh/diag_bottomright.png').convert('RGBA'); O=out; bm=ImageOps.flip(Image.open(N+'vqh/diag_bottommid.png').convert('RGBA')); rm=Image.open(N+'vqh/diag_rightmid.png').convert('RGBA'); O.paste(tile(bm,O.width-170,87),(85,0)); O.paste(tile(ImageOps.flip(bm),O.width-170,87),(85,O.height-87)); O.paste(tile(ImageOps.mirror(rm),85,O.height-174),(0,87))
            for q,x,y in((e,O.width-85,O.height-87),(ImageOps.mirror(e),0,O.height-87),(ImageOps.flip(e),O.width-85,0),(ImageOps.flip(ImageOps.mirror(e)),0,0)): O.paste(q,(x,y))
            A=np.array(O); A[pad[1]+6:O.height-pad[3]-6,pad[0]+6:O.width-pad[2]-6,3]=0; out=Image.fromarray(A); shadow(c,p,X,Y); c.paste(p,(X,Y)); c.paste(out,(X-pad[0],Y-pad[1]),out)
        else:
            out=rim(fr,bw,bh,pad,s); shadow(c,p,X,Y,r=9,o=220); c.paste(p,(X,Y)); c.paste(out,(X-pad[0],Y-pad[1]),out)
    pl=plate(bbtn(k,'lrg',True,250,56 if k!='vq' else 58),'Play',34 if k!='esc' else 32,T['font'] if k!='vq' else BIGL,'X'); put(c,pl,X+bw//2,458,cx=True,cy=True)
    # the shelf of covers
    m=len(gs); cols,tw=(3,140) if m>5 else (2,144) if m>4 else (2,196); th=tw*3//4; gx,gy=20,(8 if m==5 else 12 if m>4 else 26); rows=-(-m//cols); th_all=rows*(th+14)+(rows-1)*gy
    cx0=702; y=(290+4)-th_all//2+ (8 if m>4 else 0)
    for r in range(rows):
        row=gs[r*cols:(r+1)*cols]; ww=len(row)*(tw+14)+(len(row)-1)*gx; x=cx0-ww//2
        for q in row:
            on=q==g; pc=cov(q,tw,th); pc=pc if on else ImageEnhance.Brightness(pc).enhance(.85)
            if on: glow(c,x,y,tw+14,th+14,T['glow'])
            put(c,bevel(pc,T['sel'] if on else T['cols'],on),x,y,sh=not on); x+=tw+14+gx
        y+=th+14+gy
    for i,(key,t) in enumerate((('T','Music'),('S','Help'),('O','Back'))):
        put(c,plate(bbtn(k,'sml',False,140,40),t,24,T['font'],key),W-16-(3-i)*148+8,H-23,cy=True)
    return c
def home2(sel,plates=1):
    im=Image.open('art/aa5/mm_background.jpg').convert('RGB'); c=ImageOps.fit(im.crop((0,100,1024,680)),(W,H),Image.LANCZOS); c=ImageEnhance.Brightness(c).enhance(1.05)
    top=im.crop((0,0,1024,55)).resize((W,56),Image.LANCZOS); bot=im.crop((0,712,1024,768)).resize((W,52),Image.LANCZOS)
    if not own('aa5'): top=bar_('aa',W,56); bot=ImageOps.flip(bar_('aa',W,52))
    shadow(c,top,0,0); c.paste(top,(0,0)); shadow(c,bot,0,H-50,d=-2); c.paste(bot,(0,H-50))
    lab(c,INK,'Hidden Objects Collection 1&2',W//2,26,24)
    gold=lambda o:three(Image.open('art/aa3/mm_btnmain%s.png'%('over' if o else 'up')).convert('RGBA'),394,60,60)
    lea=lambda o:Image.open('art/mplon/mm_btnmain%s.png'%('over' if o else 'up')).convert('RGBA').resize((394,158),Image.LANCZOS)
    def iron(o):
        if not own('eri'): return plate_('esc',394,116,o)
        i=Image.open('art/eri/mm_background.jpg').convert('RGB').crop((236,250,574,368)); i=i.resize((394,138),Image.LANCZOS); a=np.array(i).astype(int)
        m=Image.new('L',i.size,0); ImageDraw.Draw(m).polygon([(20,18),(38,9),(75,10),(100,18),(294,18),(318,10),(356,9),(374,18),(370,48),(384,60),(368,82),(366,122),(26,122),(26,82),(10,60),(24,48)],fill=255); i=ImageEnhance.Brightness(i).enhance(1.8 if o else 1.25).convert('RGBA'); i.putalpha(m.filter(ImageFilter.GaussianBlur(1))); return i
    def navy(o):
        if not own('vqh'): return plate_('vq',370,112,o)
        return bbtn('vq','x',o,370,112)
    pos={1:[(480,257)],2:[(250,257),(710,257)],3:[(250,170),(710,170),(480,345)],4:[(250,170),(710,170),(250,345),(710,345)]}[len(S)]; fn={'mpi':lea,'aa':gold,'esc':iron,'vq':navy}; fn=[fn[s[0]] for s in S]
    global homeplate
    homeplate=lambda i,on:(fn[i](on),logo(S[i][0],w=250,h=92).convert("RGBA"))+pos[i]+(len(S[i][2]),)
    for i,(k,n,gs) in enumerate(S if plates else []):
        x,y=pos[i]; o=i==sel; p=fn[i](o); w,h=p.size
        if o:
            s=Image.new('L',(W,H),0); s.paste(p.getchannel('A'),(x-w//2,y-h//2)); s=s.filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.GaussianBlur(12)).point(lambda v:min(255,int(v*1.4))); c.paste((255,220,110),(0,0),s)
        put(c,p,x,y,cx=True,cy=True,sh=not o); put(c,logo(k,w=250,h=92),x,y,cx=True,cy=True)
        lab(c,GOLD,'%d Game%s'%(len(gs),'s'*(len(gs)>1)),x,y+(79 if k in('mpi','aa') else 74),15)
    x=W-20-2*150
    for key,t in(('X','Open'),('O','Quit')): put(c,plate(bbtn('aa','sml',False,142,40),t,24,INK,key),x,H-25,cy=True); x+=150
    return c
if __name__=='__main__':
    im=[home2(1),series(0,4),series(1,3),series(2,0),series(3,1)]
    for i,n in zip(im,('home','mystery','adventures','escape','vacation')): i.save('retro_%s.png'%n)
    s=Image.new('RGB',(1930,1650))
    for i,p in enumerate(im): s.paste(p,(i%2*970,i//2*552))
    s.save('tmp/r.png')
