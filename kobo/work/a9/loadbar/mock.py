import sys; sys.path.insert(0,'/Users/cristo/kobo-android/kobo/work/a9/loadbar')
from spl import *
from PIL import Image, ImageDraw, ImageFont
def glyph(F,ch,h,w): return [[(F[ch*h+j]>>i)&1 for i in range(w)] for j in range(h)]
G={c:glyph(lgf,c,10,6) for c in range(95)}
ok=[ord(c)-32 for c in " @&8BEFLPYabdmruw9_'\"`~^*#/\\|,.-=J[]4kz"]
def feat(a,w,h,nx=3,ny=5):
    o=[]
    for y in range(ny):
        for x in range(nx):
            x0,x1,y0,y1=x*w//nx,(x+1)*w//nx,y*h//ny,(y+1)*h//ny; o.append(sum(a[j][i] for j in range(y0,y1) for i in range(x0,x1))/((x1-x0)*(y1-y0)))
    return o
GF={c:feat(G[c],6,10) for c in ok}; full=max(sum(f) for f in GF.values())/15
def ascii_text(s,font,size,rows,track=0,stretch=1.0,up=4):
    # draw large, then pick for every 6x10 cell the character that covers it best
    f=ImageFont.truetype(font[0],size*up,index=font[1]); x=0; pos=[]
    for c in s: pos.append(x); x+=f.getlength(c)+track*up
    im=Image.new('L',(int(x)+up*12,rows*10*up),0); d=ImageDraw.Draw(im); a,b=f.getbbox('H')[1],f.getbbox('H')[3]
    y=(rows*10*up-(b-a))//2-a
    for c,p in zip(s,pos): d.text((p+up*3,y),c,font=f,fill=255)
    im=im.resize((int(im.width*stretch/up),rows*10),Image.LANCZOS); cols=im.width//6; px=im.load(); out=[]
    for r in range(rows):
        l=''
        for c in range(cols):
            t=feat([[px[c*6+i,r*10+j]/255 for i in range(6)] for j in range(10)],6,10); cov=sum(t)/15
            if cov<.06: l+=' '; continue
            if cov>.93: l+='@'; continue
            best=min(ok,key=lambda g:sum((u*full*1.15-v)**2 for u,v in zip(t,GF[g]))); l+=chr(32+best)
        out.append(l.rstrip())
    return out
if __name__=='__main__':
    for name,font,size,tr in (('Futura',('/System/Library/Fonts/Supplemental/Futura.ttc',0),92,5),('Copperplate',('/System/Library/Fonts/Supplemental/Copperplate.ttc',1),92,2)):
        try: A=ascii_text('LOADING ANDROID',font,size,9,tr)
        except Exception as e: print(name,e); continue
        print(name,max(map(len,A)),'columns'); print('\n'.join(A)); print()
