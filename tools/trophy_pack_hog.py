#!/usr/bin/env python3
# trophy_pack_hog.py <game> <folder with the unpacked pictures> <trophies.txt> <out folder> <title> <backdrop picture> [crop l,t,r,b as fractions]
# TROPHY.TRP for a hidden-object game from its own pictures (pack format: pop86/trophy_pack.py). Without <out>/commid.txt only the preview is made.
# List: id|grade|name|detail|icon|condition|h.  Icon: name | name+name+name (a fan) | name*3 | name[l,t,r,b] (part of it, fractions) | gold:... (golden glow, the platinum) | full:name (fills the square)
# Derived from the game: never in a repository.
import hashlib,io,math,os,re,struct,sys,glob
from PIL import Image,ImageEnhance,ImageFilter
g,art,lst,out,title,back=sys.argv[1:7]; crop=[float(v) for v in sys.argv[7].split(',')] if len(sys.argv)>7 else [0,0,1,1]
F={os.path.splitext(os.path.basename(f))[0].lower():f for f in sorted(glob.glob(art+'/**/*',recursive=True)) if f.lower().endswith(('.png','.jpg'))}
def part(i,c): return i.crop((int(c[0]*i.width),int(c[1]*i.height),int(c[2]*i.width),int(c[3]*i.height)))
def pic(n):
    m=re.fullmatch(r'([^\[]+)(?:\[(.*)\])?',n.strip()); i=Image.open(F[m[1].lower()]).convert('RGBA')
    if m[2]: i=part(i,[float(v) for v in m[2].split(',')])
    return i.crop(i.getchannel('A').point(lambda v:255 if v>20 else 0).getbbox())
B=part(Image.open(F[back.lower()]).convert('RGB'),crop)
def ground(w,h,gold=False):
    k=max(w/B.width,h/B.height); b=B.resize((math.ceil(B.width*k),math.ceil(B.height*k)),Image.LANCZOS); x,y=(b.width-w)//2,(b.height-h)//2; b=ImageEnhance.Brightness(b.crop((x,y,x+w,y+h))).enhance(.72).convert('RGBA')
    v=Image.new('L',(w,h)); p=v.load(); R=math.hypot(w,h)/2
    for y in range(h):
        for x in range(w): p[x,y]=int(255*max(0,1-math.hypot(x-w/2,y-h/2)/R)**.8)
    if gold: G=Image.new('RGBA',(w,h),(255,205,90,255)); G.putalpha(v.point(lambda q:min(235,int(q*1.15)))); b.alpha_composite(G)
    else: G=Image.new('RGBA',(w,h),(0,0,0,255)); G.putalpha(v.point(lambda q:int((255-q)*.55))); b.alpha_composite(G)
    return b
def put(bg,a,cx,cy,box):
    k=min(box[0]/a.width,box[1]/a.height); a=a.resize((max(1,round(a.width*k)),max(1,round(a.height*k))),Image.LANCZOS)
    if k>1.3: a=a.filter(ImageFilter.UnsharpMask(1.5,60,2))
    x,y=int(cx-a.width/2),int(cy-a.height/2); s=Image.new('RGBA',bg.size,(0,0,0,0)); t=Image.new('RGBA',a.size,(0,0,0,0)); t.putalpha(a.getchannel('A').point(lambda v:int(v*.65))); s.paste(t,(x+4,y+6)); bg.alpha_composite(s.filter(ImageFilter.GaussianBlur(5)))
    l=Image.new('RGBA',bg.size,(0,0,0,0)); l.paste(a,(x,y)); bg.alpha_composite(l); return bg
def icon(spec,w=240,h=240):
    gold=spec.startswith('gold:'); spec=spec[5:] if gold else spec
    if spec.startswith('full:'):
        i=pic(spec[5:]); k=max(w/i.width,h/i.height); i=i.resize((math.ceil(i.width*k),math.ceil(i.height*k)),Image.LANCZOS); x,y=(i.width-w)//2,(i.height-h)//2; return i.crop((x,y,x+w,y+h))
    bg=ground(w,h,gold); m=re.fullmatch(r'(.+)\*(\d)',spec); L=[m[1]]*int(m[2]) if m else re.split(r'\+(?![^\[]*\])',spec); n=len(L)
    P={1:[(.5,.5,.84)],2:[(.34,.36,.56),(.66,.65,.56)],3:[(.5,.29,.46),(.28,.68,.46),(.72,.68,.46)]}[n]
    for s,(x,y,z) in zip(L,P): put(bg,pic(s),w*x,h*y,(w*z,h*z))
    return bg
def png(im): b=io.BytesIO(); im.convert('RGB').save(b,'PNG',optimize=True); return b.getvalue()
esc=lambda s:s.replace('&','&amp;').replace('<','&lt;').replace('>','&gt;').replace('"','&quot;')
rows=[(l.rstrip('\n').split('|')+['']*7)[:7] for l in open(lst,encoding='utf-8') if l.strip() and l[0]!='#']; os.makedirs(out,exist_ok=True)
assert len({r[4] for r in rows})==len(rows),'icons must differ'
I=[icon(r[4]) for r in rows]; S=Image.new('RGB',(7*246,-(-len(rows)//7)*246),(40,40,40))
for k,i in enumerate(I): S.paste(i.convert('RGB'),(k%7*246+3,k//7*246+3))
S.save(out+'/icons_preview.png'); c=out+'/commid.txt'
if not os.path.exists(c): print(g,len(rows),'icons, preview only (no commid.txt yet)'); sys.exit()
commid=open(c).read().split()[0]; assert re.fullmatch(r'NPWR\d{5}',commid)
head='<!--Sce-Np-Trophy-Signature: '+'x'*320+'-->\n<trophyconf version="1.1" platform="psp2" policy="large">\r\n<npcommid>%s_00</npcommid>\r\n<trophyset-version>01.00</trophyset-version>\r\n<parental-level license-area="default">0</parental-level>\r\n<title-name>%s</title-name>\r\n<title-detail>%s</title-detail>\r\n'%(commid,esc(title),esc(title))
conf=names=head
for r in rows:
    a='id="%03d" hidden="%s" ttype="%s" pid="%s"'%(int(r[0]),'yes' if r[6]=='h' else 'no',r[1],'-1' if r[1]=='P' else '000')
    conf+='<trophy %s></trophy>\r\n'%a; names+='<trophy %s><name>%s</name><detail>%s</detail></trophy>\r\n'%(a,esc(r[2]),esc(r[3]))
O=[('TROPCONF.SFM',(conf+'</trophyconf>\r\n').encode()),('TROP.SFM',(names+'</trophyconf>\r\n').encode()),('ICON0.PNG',png(icon(rows[0][4],320,176)))]+[('TROP%03d.PNG'%int(r[0]),png(i)) for r,i in zip(rows,I)]
off=(0x40+len(O)*0x40+15)&~15; A=[]
for n,b in O: A.append(off); off=(off+len(b)+15)&~15
t=bytearray(off); t[0:4]=b'\xdc\xa2\x4d\x00'; struct.pack_into('>IQIII',t,4,2,off,len(O),0x40,0)
for k,(n,b) in enumerate(O): e=0x40+k*0x40; t[e:e+len(n)]=n.encode(); struct.pack_into('>QQ',t,e+0x20,A[k],len(b)); t[A[k]:A[k]+len(b)]=b
t[0x1c:0x30]=hashlib.sha1(bytes(t)).digest(); open(out+'/TROPHY.TRP','wb').write(t); print(g,len(rows),'trophies',len(t),'bytes',commid)
