import sys; sys.path.insert(0,'/Users/cristo/kobo-android/kobo/work/a9/loadbar')
from mock import *
import re
BF=('/System/Library/Fonts/Supplemental/Futura.ttc',0)
def strip(A,top=None): 
    while A and not A[0].strip(): A=A[1:]
    while A and not A[-1].strip(): A=A[:-1]
    return A
def trim(A): k=min(len(l)-len(l.lstrip()) for l in A if l.strip()); return [l[k:] for l in A]
BAN=trim(strip([l.replace('`',' ') if not l.strip(' `\'') else l for l in ascii_text('LOADING ANDROID',BF,86,9,4)]))
DW=dict(zip('0123456789%',[11,11,11,11,11,11,11,11,11,11,15]))
def digit(c):
    A=ascii_text(c,BF,86 if c!='%' else 80,9,0)[1:8]; A=[l.replace('`',' ') for l in A]; k=min(len(l)-len(l.lstrip()) for l in A if l.strip()); A=[l[k:] for l in A]; w=max(map(len,A)); pad=max(0,(DW[c]-1-w)//2); return [(' '*pad+l).ljust(DW[c])[:DW[c]] for l in A]
DIG={c:digit(c) for c in '0123456789%'}
G14={c:glyph(spf,c,14,8) for c in range(95)}
class Scr:
    def __init__(s): s.im=Image.new('1',(W,H),1); s.p=s.im.load()
    def cell(s,x,y,c,g,w,h,opaque=True):
        b=g[c]
        for j in range(h):
            for i in range(w):
                if 0<=x+i<W and 0<=y+j<H:
                    if b[j][i]: s.p[x+i,y+j]=0
                    elif opaque: s.p[x+i,y+j]=1
    def small(s,x,y,lines):
        for r,l in enumerate(lines):
            for k,ch in enumerate(l):
                if ch!=' ': s.cell(x+k*6,y+r*10,ord(ch)-32,G,6,10,False)
def anim(s,n):
    thr,fl=arr('lg_thr'),un(arr('fl_data'),3*134); seq=re.search(r'sp_seq\[196\]=\{(.*?)\};',t,re.S).group(1); pose,mid=[tuple(map(int,q)) for q in re.findall(r'\{(\d+),(-?\d+)\}',seq)][n]
    SY0=3+17*14; LX=(W-LG_C*6)//2//8*8; LY=3+50*14-LG_R*10//2
    for r in range(3):
        for c in range(134): s.cell(c*8,SY0+(67+r)*14,fl[r*134+c],G14,8,14)
    if pose==255: return
    for r in range(LG_R):
        for c in range(LG_C):
            if mid+10<thr[r*LG_C+c]: s.cell(LX+c*6,LY+r*10,lg[r*LG_C+c],G,6,10,False)
    d=arr('sp_data')[arr('sp_off')[pose]:]; cell=un(d,SP_R*SP_C)
    for r in range(SP_R):
        for c in range(SP_C):
            v=cell[r*SP_C+c]
            if v&128: s.cell((mid-50+c)*8,SY0+r*14,v&127,G14,8,14)
Y0=72; BN=149-11*3-15-3
def bar(s,p):
    cols=149; x0=(W-cols*6)//2; s.small(x0,Y0,BAN); y=Y0+len(BAN)*10+20
    n=BN; k=p*n/100; f=int(k); tip=' ;ia'[int((k-f)*4)]; tip='!' if tip==' ' else tip
    T=' '+('_'*f+','*(n-f))+' '; M='['+'@'*f+(tip+'!'*(n-f-1) if f<n else '')+']'; L=' '+('"'*f+"'"*(n-f))+' '
    s.small(x0,y,[T,M,M,M,L]); ds=str(p)+'%'; w=sum(DW[c] for c in ds); x=x0+(cols-w)*6
    for c in ds: s.small(x,y-10,DIG[c]); x+=DW[c]*6
if __name__=='__main__':
    ims=[]
    for n,p in ((60,37),(120,64),(20,5),(150,100)):
        s=Scr(); anim(s,n); bar(s,p); ims.append(s.im.convert('L').crop((0,0,W,700)))
    o=Image.new('L',(W*2+40,1440),128)
    for q,im in enumerate(ims): o.paste(im,((q%2)*(W+40),(q//2)*740))
    o.save('/Users/cristo/kobo-android/kobo/work/a9/loadbar/two.png')
    for r in range(7): print(' '.join(DIG[c][r] for c in '0123456789%'))
