from own import *
from PIL import Image,ImageDraw,ImageFilter
import numpy as np
from scipy import ndimage as nd
def poly(sz,pts):
    m=Image.new('L',sz,0); ImageDraw.Draw(m).polygon(pts,fill=255); return np.array(m)>0
def big(m,n=1):
    l,k=nd.label(m); s=nd.sum(m,l,range(1,k+1)); o=np.zeros_like(m)
    for i in np.argsort(s)[::-1][:n]: o|=l==i+1
    return o
def save(name,a,m,soft=.7):
    al=np.array(Image.fromarray((m*255).astype('u1')).filter(ImageFilter.GaussianBlur(soft)))
    o=np.dstack([a.astype('u1'),al]); i=Image.fromarray(o,'RGBA'); i=i.crop(i.getbbox()); i.save(os.environ.get('CUT','cut')+'/%s.png'%name); print(name,i.size)
L=lambda f:np.array(Image.open('art/'+f).convert('RGB')).astype(int)
# Mystery P.I.
if own('mpine'):
  a=L('mpine/menu_background.jpg')[110:300,260:770]; lum=a.mean(2); sat=a.max(2)-a.min(2)
  rim=(lum>105)&(sat<48); m=nd.binary_fill_holes(nd.binary_closing(rim,iterations=2)); m=big(nd.binary_opening(m,iterations=3)); save('mpi',a,m)
# Amazing Adventures
if own('aa5'):
  a=L('aa5/mm_logo.jpg'); b=a[:,:,2]-a[:,:,0]; lum=a.mean(2)
  W,H=a.shape[1],a.shape[0]
  m=(b>-12)&(lum>72)&poly((W,H),[(10,144),(70,69),(76,69),(116,9),(131,9),(129,22),(200,15),(305,27),(308,45),(298,66),(341,74),(341,85),(328,114),(270,109),(180,108),(130,115),(110,117),(64,124),(56,141),(36,144)])
  m=nd.binary_opening(nd.binary_closing(m,iterations=1),iterations=1); l,n=nd.label(m); z=nd.sum(m,l,range(1,n+1)); m=np.isin(l,[i+1 for i in range(n) if z[i]>60])
  d=nd.binary_dilation(m,iterations=3)&(b>-25); d&=~((b<-12)&(lum>60)); a=np.where(m[:,:,None],a,(a*.6).astype(int)); save('aa',a,nd.binary_closing(d,iterations=1))
# Escape
if own('eri'):
  a=L('eri/title_overlay.jpg'); k=a[:,:,0]-a[:,:,2]; k[172:]=-99
  t=np.clip((k+2)/22,0,1); l=nd.binary_dilation(k>10); l=nd.binary_opening(k>4,iterations=1); lab,n=nd.label(nd.binary_dilation(l,iterations=2)); s=nd.sum(l,lab,range(1,n+1)); keep=np.isin(lab,[i+1 for i in range(n) if s[i]>400])
  m=nd.binary_closing(k>2,iterations=1)&keep; save('esc',a,m)
# Vacation Quest
if own('vqh'):
  im=Image.open('art/vqh/title_logo.png').convert('RGBA'); a=np.array(im).astype(int); al=a[:,:,3]>128; a=a[:,:,:3]
  k=(a[:,:,2]-a[:,:,0]>-6)&al
  W,H=im.size
  P=poly((W,H),[(62,218),(78,50),(92,45),(114,56),(116,140),(180,58),(193,17),(218,28),(214,60),(215,78),(240,78),(420,71),(430,62),(465,33),(500,30),(515,60),(530,46),(562,60),(562,76),(620,74),(700,80),(726,95),(722,120),(702,190),(715,188),(735,176),(757,185),(757,212),(772,225),(768,240),(735,250),(712,312),(700,318),(690,304),(482,303),(484,318),(440,334),(266,326),(264,304),(298,288),(302,230),(296,200),(250,190),(240,168),(205,170),(195,186),(140,197),(130,165),(100,200),(85,224)])
  m=big(nd.binary_opening(k&P,iterations=1),1); m=nd.binary_closing(m,iterations=1); save('vq',a,m)
S=Image.new('RGB',(1300,760),(110,40,110)); x=y=0
for n,p in(('mpi',(0,0)),('aa',(640,0)),('esc',(0,330)),('vq',(500,330))):
    f=os.environ.get('CUT','cut')+'/%s.png'%n
    if os.path.exists(f): i=Image.open(f); S.paste(i,p,i)
S.save('tmp/cutsheet.png')
