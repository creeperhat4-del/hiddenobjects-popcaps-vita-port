# own.py: which games this person has (GAMES="mpi aa1 ...", default all 17), and what stands in for a picture of a game that is missing:
# the same kind of picture from another game that is there (same series first), or, last, one drawn here. With all 17 games nothing here changes a picture.
import os,re,json,glob
from PIL import Image,ImageDraw,ImageFilter,ImageOps,ImageFont,ImageEnhance
import numpy as np
SER={'mpi':'mpi mpveg mpny mpla mplon mpsf mpine'.split(),'aa':'aa1 aa2 aa3 aa4 aa5'.split(),'esc':'eri ewv ees'.split(),'vq':'vqa vqh'.split()}
NAME={'mpi':('Mystery','P.I.'),'aa':('Amazing','Adventures'),'esc':('Escape',),'vq':('Vacation','Quest')}
ALL=[g for k in SER for g in SER[k]]; W=os.environ.get('GAMES','').split(); bad=[g for g in W if g not in ALL]; assert not bad,('unknown game',bad); OWN=[g for g in ALL if g in W] or ALL
KEY={g:k for k in SER for g in SER[k]}
own=lambda *g:all(x in OWN for x in g)
EX=os.environ['EXTRACTED'].rstrip('/')+'/'
EXD={'mpi':'rsrc_MysteryPI','mpveg':'rsrc_MysteryPITheVegasHeist','mpny':'rsrc_MysteryPITheNewYorkFortune','mpla':'z_MysteryPILostinLosAngeles','mplon':'z_MysteryPITheLondonCaper','mpsf':'z_MysteryPIStoleninSanFrancisco','mpine':'MPINE','aa1':'rsrc_AmazingAdventures','aa2':'rsrc_AmazingAdventures2','aa3':'z_AmazingAdventures3','aa4':'z_AmazingAdventures4','aa5':'z_AmazingAdventures5','eri':'z_EscapeRosecliffIsland','ewv':'z_EscapeWhisperValley','ees':'z_EscapeTheEmeraldStar','vqa':'z_VacationQuestAustralia','vqh':'z_VacationQuestTheHawaiianIslands'}
# where the four series logos and the letters copied to tmp/ come from
SRC={'cut/mpi.png':'mpine','cut/aa.png':'aa5','cut/esc.png':'eri','cut/vq.png':'vqh','tmp/ees_head.png':'ees','tmp/fnt_dialogscript.png':'mpine','tmp/fnt_menu_primary_up.png':'aa5','tmp/fnt_ui_dialogdata_medium.png':'aa5','tmp/fnt_ui_dialogheader.png':'aa5','tmp/fnt_scores_script.png':'mpine'}
HERE=os.path.dirname(os.path.abspath(__file__)); SZ=os.path.join(HERE,'sizes.json'); sizes=json.load(open(SZ)) if os.path.exists(SZ) else {}
_open=Image.open; used=set()
def game_of(p):
    q=p.replace('../mpine/newart/','art/')
    if p in SRC: return SRC[p]
    m=re.match(r'art/(\w+)/',q); 
    if m and m[1] in ALL: return m[1]
    if p.startswith(EX): return next((g for g,d in EXD.items() if p[len(EX):].split('/')[0]==d),None)
    return None
def others(g): return [x for x in SER[KEY[g]] if x in OWN and x!=g]+[x for x in OWN if KEY[x]!=KEY[g]]
def light(i): # dark letters (made for a light button) become cream with a dark edge: they stand in on every ground
    a=np.array(i); al=a[:,:,3]; m=al>150; lum=a[:,:,:3].astype(int).sum(2)/3
    if np.percentile(lum[m],70)>165: return i
    on=(al>4).any(0).astype(int); d=np.diff(np.concatenate([[0],on,[0]])); st=np.where(d==1)[0]; en=np.where(d==-1)[0]; P=[]
    for x,y in zip(st,en): # letter by letter, so that the edges do not join two of them
        c=Image.fromarray(al[:,x:y]); q=Image.new('L',(y-x+4,i.height),0); q.paste(c.point(lambda v:0 if v<70 else min(255,int((v-70)*1.6))),(2,0)); e=q.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(.7)); o=Image.new('RGBA',q.size,(34,22,10,0)); o.putalpha(e); t=Image.new('RGBA',q.size,(252,240,208,255)); t.putalpha(q); o.alpha_composite(t)
        k=np.array(o); k[-1,:,3]=np.maximum(k[-1,:,3],6); P.append(Image.fromarray(k))
    s=Image.new('RGBA',(sum(p.width+2 for p in P),i.height)); x=0
    for p in P: s.paste(p,(x,0)); x+=p.width+2
    return s
def letters(g,me=False): # the header or menu letters of a game that is there; the strips begin with '!' and are cut at empty columns
    for x in ([g] if me and g in OWN else [])+others(g):
        L=sorted(set(glob.glob(EX+EXD[x]+'/**/*',recursive=True,include_hidden=True)))
        for w in(r'fnt_menu_?primary_?up',r'fnt_primary_?up',r'fnt_mmlrgbtnup',r'fnt_ui_dialogheader',r'fnt_(ui_)?dia(g|log)_?header(01)?'):
            for p in L:
                if re.fullmatch(w+r'\.png',os.path.basename(p).lower()):
                    i=_open(p).convert('RGBA'); a=(np.array(i)[:,:,3].max(0)>4).astype(int)
                    if (np.diff(np.concatenate([[0],a,[0]]))==1).sum()>=94: return light(i)
    f=ImageFont.load_default(34); o=[]
    for k in range(33,127):
        c=chr(k); x0,_,x1,_=f.getbbox(c); i=Image.new('RGBA',(int(x1-x0)+6,46)); d=ImageDraw.Draw(i); d.text((3-x0,3),c,font=f,fill=(250,240,214,255),stroke_width=1,stroke_fill=(46,30,14,255)); d.line((0,45,i.width-1,45),fill=(0,0,0,6)); o.append(i)
    s=Image.new('RGBA',(sum(i.width+2 for i in o),46)); x=0
    for i in o: s.paste(i,(x,0)); x+=i.width+2
    return s
def shade_(w,h,a,b): t=np.linspace(0,1,h)[:,None,None]; return Image.fromarray((np.array(a)*(1-t)+np.array(b)*t).repeat(w,1).clip(0,255).astype('uint8'))
TONE={'mpi':((92,104,128),(30,38,56),(214,222,236)),'aa':((178,122,58),(84,48,18),(244,206,120)),'esc':((104,110,114),(36,40,44),(196,202,206)),'vq':((58,132,158),(18,58,84),(238,204,140))}
def plate_(k,w,h,over=False,r=14): # a raised plate in the series' colours
    z=3; a,b,e=TONE[k]; up=(lambda c:tuple(min(255,int(v*1.45)+12) for v in c)) if over else (lambda c:c); i=shade_(w*z,h*z,up(a),up(b)).convert('RGBA'); d=ImageDraw.Draw(i)
    d.rounded_rectangle((z,z,w*z-1-z,h*z-1-z),r*z,outline=(18,14,12),width=2*z); d.rounded_rectangle((3*z,3*z,w*z-1-3*z,h*z-1-3*z),(r-2)*z,outline=up(e),width=2*z); d.rounded_rectangle((5*z,5*z,w*z-1-5*z,h*z-1-5*z),(r-4)*z,outline=(18,14,12),width=z)
    m=Image.new('L',i.size,0); ImageDraw.Draw(m).rounded_rectangle((0,0,w*z-1,h*z-1),r*z,fill=255); i.putalpha(m); return i.resize((w,h),Image.LANCZOS)
def frame_(k,w,h,pad): # a window frame round a w x h hole
    l,t,r,b=pad; o=plate_(k,w+l+r,h+t+b,r=10); a=np.array(o); a[t:t+h,l:l+w]=0; o=Image.fromarray(a); ImageDraw.Draw(o).rectangle((l-2,t-2,l+w+1,t+h+1),outline=TONE[k][2]+(255,),width=2); a=np.array(o); a[t:t+h,l:l+w]=0; return Image.fromarray(a)
def bar_(k,w,h): a,b,e=TONE[k]; i=shade_(w,h,b,tuple(v*2//3 for v in b)); d=ImageDraw.Draw(i); d.rectangle((0,h-5,w,h-4),fill=e); d.rectangle((0,h-3,w,h),fill=(16,12,10)); return i
def logo_(k): # the series' name in the letters of a game that is there
    import gfont
    f=gfont.F(LET(k)); L=[f.img(t,90) for t in NAME[k]]; L=[i.crop((0,)+(lambda b:(b[1],i.width,b[3]))(i.getchannel('A').point(lambda v:255 if v>90 else 0).getbbox())) for i in L]; o=Image.new('RGBA',(max(i.width for i in L)+20,sum(i.height+8 for i in L))); y=0
    for i in L: o.alpha_composite(i,((o.width-i.width)//2,y)); y+=i.height+(8 if k!='esc' else 0)
    bb=o.getchannel('A').point(lambda v:255 if v>40 else 0).getbbox(); return o.crop(bb)
class LET: # letters as a "file" for gfont.F
    def __init__(s,k): s.g=next(g for g in SER[k] if g in OWN)
def standin(p,g):
    n=os.path.basename(p).lower(); w,h=sizes.get(p,(800,600)); used.add(p)
    if p.startswith('cut/'): return logo_(os.path.basename(p)[:-4])
    if 'fnt_' in n or n=='ees_head.png': return letters(g)
    if n.startswith('btn_') :
        for x in others(g):
            q='art/%s/%s'%(x,n)
            if os.path.exists(q): return _open(q).convert('RGBA').resize((w,h),Image.LANCZOS)
        return plate_(KEY[g],w,h,'over' in n,10)
    if 'btnmain' in n or 'textbox' in n:
        o=Image.new('RGBA',(w,h)); q=plate_(KEY[g],w,min(h,round(w*.3)),'over' in n); o.paste(q,(0,(h-q.height)//2)); return o
    if 'background' in n:
        for x in others(g):
            for t in('map_background*.jpg','menu_background*.jpg','title_background*.jpg','mm_background*.jpg'):
                f=sorted(glob.glob('art/%s/%s'%(x,t)))
                if f: return ImageOps.fit(_open(f[0]).convert('RGB'),(w,h),Image.LANCZOS)
        return ImageOps.fit(_open('card/%s.png'%others(g)[0]).convert('RGB'),(w,h),Image.LANCZOS)
    raise FileNotFoundError('nothing stands in for '+p)
REC=os.environ.get('RECORD')
def op(p,*a,**k):
    if isinstance(p,LET): return letters(p.g,True)
    if isinstance(p,str):
        g=game_of(p)
        if g and g not in OWN: return standin(p,g)
        if REC and g and not p.startswith(EX): i=_open(p,*a,**k); sizes[p]=i.size; json.dump(sizes,open(SZ,'w'),indent=0,sort_keys=True); return i
    return _open(p,*a,**k)
Image.open=op
