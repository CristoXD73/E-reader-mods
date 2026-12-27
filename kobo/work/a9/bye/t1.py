import fall as F, numpy as np
from PIL import Image
ks=[F.K(walk=0,smoke=0),F.K(lean=12,arm=50,arm2=-60,sway=6,eye="O",flop=-10,kick=(0,15)),F.K(lean=38,arm=85,arm2=-110,sway=24,eye="O",flop=-25,kick=(5,35),cig=(250,330,40)),F.K(lean=65,arm=95,arm2=-130,sway=36,eye="O",flop=-35,kick=(15,55),cig=(200,290,130)),F.K(lean=90,lift=24,arm=88,arm2=-150,sway=42,eye="x",flop=20,kick=(45,70),cig=(170,330,200),fx=(("lines",70,600,60,95,20,160,6),)),F.K(lean=90,lift=22,arm=88,arm2=-20,sway=44,eye="x",flop=0,cig=(90,629,175),fx=("puff",))]
W=[Image.fromarray((F.draw(k)[0]*255).astype(np.uint8)) for k in ks]; w,h=W[0].size; o=Image.new("L",(3*(w//2+8),2*(h//2+8)),180)
for i,x in enumerate(W): o.paste(x.resize((w//2,h//2)),((i%3)*(w//2+8),(i//3)*(h//2+8)))
o.save("t1.png"); print(o.size)
