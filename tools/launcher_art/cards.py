from own import *
from PIL import Image,ImageDraw
import numpy as np
A='art/'
def place(bg,ov,lossless=False):
    B=Image.open(A+bg).convert('RGB'); O=Image.open(A+ov).convert('RGB'); s=4
    b=np.array(B.resize((B.width//s,B.height//s),Image.BOX)).astype(int); o=np.array(O.resize((O.width//s,O.height//s),Image.BOX)).astype(int)
    m=np.zeros(o.shape[:2],bool); m[-3:]=m[:,:3]=m[:,-3:]=1; m[:4]=1
    def cost(b,o,m,X,Y):
        best=(1e9,0,0); h,w=m.shape
        for y in Y:
            for x in X:
                if x<0 or y<0 or y+h>b.shape[0] or x+w>b.shape[1]: continue
                c=np.minimum(np.abs(b[y:y+h,x:x+w][m]-o[m]),40).mean()
                if c<best[0]: best=(c,x,y)
        return best
    c,x,y=cost(b,o,m,range(b.shape[1]-o.shape[1]+1),range(b.shape[0]-o.shape[0]+1))
    b=np.array(B).astype(int); o=np.array(O).astype(int); m=np.zeros(o.shape[:2],bool); m[-6:]=m[:,:6]=m[:,-6:]=1
    c,x,y=cost(b,o,m,range(x*s-7,x*s+8),range(y*s-7,y*s+8)); print(ov,x,y,round(c,1)); B.paste(O,(x,y)); return B
def alpha(bg,ov,x,y):
    B=Image.open(A+bg).convert('RGB'); O=Image.open(A+ov).convert('RGBA'); x=(B.width-O.width)//2 if x is None else x; B.paste(O,(x,y),O); return B
P={}
for g,b,o in(('mpny','mpi_title.jpg','mpi_titleoverlay.jpg'),('mpla','mpi_title.jpg','mpi_titleoverlay.jpg'),('mplon','mpi_title.jpg','mpi_titleoverlay.jpg'),('mpsf','title03a.jpg','title03b.jpg'),('mpine','title_blackground.jpg','title_overlay.jpg'),('aa3','title_background.jpg','title_overlay.jpg'),('aa4','title_background.jpg','title_logo.jpg'),('eri','title_background.jpg','title_overlay.jpg')):
  if own(g): P[g]=place(g+'/'+b,g+'/'+o)
for g,f in(('mpi','mpi_title.jpg'),('mpveg','mpi_title.jpg'),('aa1','title.jpg'),('aa2','title_background.jpg'),('aa5','title.jpg'),('ewv','title_background2.jpg'),('vqa','title.jpg')):
  if own(g): P[g]=Image.open(A+g+'/'+f).convert('RGB')
if own('ees'): P['ees']=alpha('ees/title_background.jpg','ees/title_logo.png',None,200)
if own('vqh'): P['vqh']=alpha('vqh/title_background.jpg','vqh/title_logo.png',None,140)
S=Image.new('RGB',(1890,1130)); d=ImageDraw.Draw(S)
for i,g in enumerate(OWN):
    c=P[g].resize((800,600),Image.LANCZOS); c.save(os.environ.get('CARD','card')+'/%s.png'%g); c=c.resize((373,280)); e=ImageDraw.Draw(c)
    for k in range(0,800,100): e.line((k*.466,0,k*.466,6),fill=(255,0,0))
    S.paste(c,(i%5*378,i//5*283)); d.text((i%5*378+3,i//5*283+8),g,fill=(255,255,0))
S.save('tmp/cards.png')
