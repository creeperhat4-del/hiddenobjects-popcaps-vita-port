# pack.py <baked folder> <the package's launcher folder>: every picture unpacked to RGBA and pressed with zlib into one file, pics.pak (the
# launcher unpacks it on two cores; PNG and JPEG took 5.8 s before the first picture on a Vita), and the sounds as they are.
# pics.pak: "HOP1", number, then per picture: name (24 bytes, without its ending), width, height, packed size, place; the packed pictures
import os,shutil,struct,sys,zlib
from concurrent.futures import ThreadPoolExecutor
from PIL import Image
S,D=sys.argv[1],sys.argv[2]; P=sorted(f for f in os.listdir(S) if f.endswith(('.png','.jpg')))
def one(f): i=Image.open(os.path.join(S,f)).convert('RGBA'); return i.size,zlib.compress(i.tobytes(),9)
with ThreadPoolExecutor(4) as e: R=list(e.map(one,P))
at=8+40*len(P); h=struct.pack('<4sI',b'HOP1',len(P))
for f,((w,hh),z) in zip(P,R):
    n=f[:-4].encode(); assert len(n)<24; h+=struct.pack('<24sIIII',n,w,hh,len(z),at); at+=len(z)
with open(os.path.join(D,'pics.pak'),'wb') as o:
    o.write(h)
    for _,z in R: o.write(z)
for f in os.listdir(S):
    if f not in P: shutil.copy(os.path.join(S,f),D)
print(len(P),'pictures in pics.pak,',at>>10,'KB')
