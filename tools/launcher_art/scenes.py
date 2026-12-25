# scenes.py: the picture behind the page of each game, from its own files: name, (left, top, right, bottom: its usable part)
import os
from PIL import Image,ImageFilter,ImageOps
from own import EX,EXD
SC={'mpi':('sc_townfair_background',(0,0,1,.92)),'mpveg':('sc_casinoneon_background',(0,.02,1,.9)),'mpny':('sc_timessquare_background',(0,0,1,.85)),
'mpla':('sc_premiere_background',(0,0,1,1)),'mplon':('sc_bigben_background',(0,0,1,.95)),'mpsf':('title03a',(.02,.02,.98,.98)),'mpine':('miss_background',(0,0,1,.42)),
'aa1':('sc_goldmask_background',(.02,.05,.98,.95)),'aa2':('sc_petra_background',(.02,.02,.98,.98)),'aa3':('sc_coral_background',(.02,.04,.98,.98)),'aa4':('sc_smallboat_background',(0,0,1,1)),
'aa5':('sc_catacombs_background',(.01,.01,.99,.93)),'eri':('sc_gate_background',(.02,.02,.98,.94)),'ewv':('sc_gondola_background',(.02,.02,.98,.97)),'ees':('sc_engine_background',(.01,.01,.99,.98)),
'vqa':('sc_shark_background',(0,0,1,1)),'vqh':('sc_luau_background',(0,0,1,1))}
def scene(g,w=800,h=452): # None: this copy of the game does not have the file
    n,b=SC[g]
    for d,_,F in os.walk(EX+EXD[g]):
        for f in F:
            if f.lower() in (n+'.jpg',n+'.png'):
                i=Image.open(os.path.join(d,f)).convert('RGB'); i=i.crop((round(b[0]*i.width),round(b[1]*i.height),round(b[2]*i.width),round(b[3]*i.height)))
                return ImageOps.fit(i,(w,h),Image.LANCZOS).filter(ImageFilter.UnsharpMask(1.5,50,2))
