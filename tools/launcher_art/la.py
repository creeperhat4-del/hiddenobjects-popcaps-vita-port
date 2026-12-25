# la.py: LiveArea pictures of the collection from the games' own art -> launcher/la/ (icon0 128x128, bg0 840x500, startup 280x158, all with 256 colours).
# As in the released Chuzzle: the top stays free (the Vita's three round buttons), the gate is in the middle, the name below it.
import os
from PIL import Image,ImageDraw,ImageEnhance,ImageFilter
os.chdir(os.path.dirname(os.path.abspath(__file__))); import retro as R; LA=os.environ.get('LA','la').rstrip('/')+'/'
os.makedirs(LA,exist_ok=True); o=Image.open('art/aa5/mm_background.jpg').convert('RGB'); up=lambda i,k=1.15:ImageEnhance.Brightness(i).enhance(k)
def p8(i,n): i.convert('RGB').quantize(256,method=Image.MEDIANCUT,dither=Image.FLOYDSTEINBERG).save(LA+n,optimize=True)
def frame(i,c=(214,178,96)): d=ImageDraw.Draw(i); w,h=i.size; d.rectangle((0,0,w-1,h-1),outline=(70,46,18)); d.rectangle((1,1,w-2,h-2),outline=c,width=2); d.rectangle((3,3,w-4,h-4),outline=(70,46,18)); return i
ic=frame(up(o.crop((495,298,685,488))).resize((128,128),Image.LANCZOS)); p8(ic,'icon0.png')
st=frame(up(o.crop((385,275,795,506))).resize((280,158),Image.LANCZOS)); p8(st,'startup.png')
b=up(o.crop((42,56,982,616)).resize((840,500),Image.LANCZOS),.8)
strip=up(o.crop((0,712,1024,768)).resize((840,64),Image.LANCZOS),1.25); strip=strip if R.own('aa5') else R.bar_('aa',840,64); y=404; R.shadow(b,strip,0,y); b.paste(strip,(0,y)); R.lab(b,R.INK,'Hidden Objects Collection 1&2',420,y+33,27)
for (k,_,_),(x,yy) in zip(R.S,((140,170),(700,170),(140,310),(700,310))): R.put(b,R.logo(k,w=210,h=100),x,yy,cx=True,cy=True)
# the two makers' badges at the ends of the strip, as on the games' title screens: from any game that is there
def badge(w):
    import glob
    import numpy as np
    G=['vqh']*R.own('vqh')+[g for g in R.OWN if g!='vqh']; N={'popcap':('mm_popcap.png','menu_popcap.png'),'spintop':('mm_spintop.png',)}[w]; F={g:sorted(glob.glob(R.EX+R.EXD[g]+'/**/*',recursive=True,include_hidden=True)) for g in G}
    for g in G: # cut out already
        for p in F[g]:
            if os.path.basename(p).lower() in N: i=Image.open(p).convert('RGBA'); return i.crop(i.getchannel('A').point(lambda v:255 if v>40 else 0).getbbox())
    for g in G:
        for p in F[g]:
            n=os.path.basename(p).lower()
            if w=='spintop' and n=='spintopsplash.jpg': # the start screen: yellow and red letters with a dark edge on blue
                i=Image.open(p).convert('RGB'); W,H=i.size; i=i.crop((W//8,H//5,W*7//8,H*4//5)); a=np.array(i).astype(int); m=Image.fromarray((((a[:,:,0]-a[:,:,2]>18)&(a[:,:,0]>60))*255).astype('uint8')).filter(ImageFilter.MedianFilter(3)); m=m.filter(ImageFilter.MaxFilter(7)).filter(ImageFilter.GaussianBlur(1)); i.putalpha(m); bb=m.point(lambda v:255 if v>90 else 0).getbbox()
                if not bb or not 1.5<(bb[2]-bb[0])/(bb[3]-bb[1])<3.2: continue
                i=i.crop(bb); return i.resize((122,round(122*i.height/i.width)),Image.LANCZOS)
            if w=='popcap' and n=='mm_popcap.jpg' and g=='ees': # the badge with a piece of that menu round it
                i=Image.open(p).convert('RGB'); a=np.array(i).astype(int); t=(a[:,:,2]>150)&(a[:,:,2]-a[:,:,0]>40); y,x=np.where(t); cx,cy=(x.min()+x.max())/2,(y.min()+y.max())/2; r=(x.max()-x.min())/2*1.24
                m=Image.new('L',(i.width*4,i.height*4),0); ImageDraw.Draw(m).ellipse(((cx-r)*4,(cy-r)*4,(cx+r)*4,(cy+r)*4),fill=255); i.putalpha(m.resize(i.size,Image.LANCZOS)); i=i.crop(i.getbbox()); return i.resize((70,round(70*i.height/i.width)),Image.LANCZOS)
    print('no badge',w)
B=[]
for w,x in(('popcap',58),('spintop',762)):
    i=badge(w)
    if i: R.put(b,i,x,y+31,cx=True,cy=True); B.append((x-i.width//2,y+31-i.height//2,x+i.width//2,y+31+i.height//2))
R.lab(b,R.GOLD,'Ported by creeperhat4-del',720,484,10)
def p8b(i,n,B): # 256 colours for a brown room and two small badges: 72 of them only for the badges
    if not B: return p8(i,n)
    k=Image.new('RGB',(sum(x1-x0 for x0,_,x1,_ in B),max(y1-y0 for _,y0,_,y1 in B)),(180,150,105)); x=0
    for q in B: c=i.crop(q); k.paste(c,(x,0)); x+=c.width
    pal=lambda q,m:q.quantize(m,method=Image.MEDIANCUT).getpalette()[:3*m]; P=pal(i,184)+pal(k,72); t=Image.new('P',(1,1)); t.putpalette(P+[0]*(768-len(P))); i.convert('RGB').quantize(palette=t,dither=Image.FLOYDSTEINBERG).save(LA+n,optimize=True)
p8b(b.convert('RGB'),'bg0.png',B)
open(LA+'template.xml','w').write('<?xml version="1.0" encoding="utf-8"?>\n\n<livearea style="a1" format-ver="01.00" content-rev="1">\n\t<livearea-background>\n\t\t<image>bg0.png</image>\n\t</livearea-background>\n\n\t<gate>\n\t\t<startup-image>startup.png</startup-image>\n\t</gate>\n</livearea>\n')
W=Image.new('RGB',(1140,520),(60,0,60)); f=lambda n:Image.open(LA+n).convert('RGB'); W.paste(f('bg0.png'),(0,0)); W.paste(f('startup.png'),(280,171)); W.paste(f('icon0.png'),(850,0)); W.paste(f('startup.png'),(850,140)); W.save('tmp/la.png'); print([(n,os.path.getsize(LA+n)) for n in os.listdir(LA)])
