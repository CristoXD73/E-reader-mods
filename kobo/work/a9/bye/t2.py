import seq, fall as F, numpy as np
from PIL import Image
W=[Image.fromarray((F.draw(k)[0]*255).astype(np.uint8)) for k in seq.T]; w,h=W[0].size; c=5; r=-(-len(W)//c); o=Image.new("L",(c*(w//3+6),r*(h//3+6)),170)
for i,x in enumerate(W): o.paste(x.resize((w//3,h//3)),((i%c)*(w//3+6),(i//c)*(h//3+6)))
o.save("t2.png"); print(len(W),o.size)
