# Text blocks of every page in reading order, from text.tsv: "#b page x0,y0,x1,y1,chars;..." (parts of the page, 0..1)
import re,statistics as st
from sort import P
def starts(n):   # where columns begin: the same left edge again and again
    c=[]
    for x in sorted(x for x,y,w,h,s in P[n] if h<0.03 and len(s)>8):
        if c and x-c[-1][-1]<0.004: c[-1].append(x)
        else: c.append([x])
    return [st.median(k) for k in c if len(k)>=4]
def lines(n):
    S=starts(n)
    def new(a,z): return any(abs(z-c)<0.007 and z-a>0.1 for c in S)
    b=[]
    for x,y,w,h,s in P[n]:
        if h>=0.03 or not re.search(r'\w',s): continue
        for k in S:   # read as one line right over the gap between two columns
            if x+0.1<k<x+w-0.03 and any(abs(x-c)<0.02 for c in S):
                i=round(len(s)*(k-x)/w); j=min((j for j,c in enumerate(s) if c==' '),key=lambda j:abs(j-i),default=i)
                b.append((x,y,k-0.012,y+h,s[:j])); s=s[j:].strip(); w-=k-x; x=k
        b.append((x,y,x+w,y+h,s))
    out=[]
    for l in sorted(b,key=lambda l:(l[1]+l[3])/2):
        for o in out:
            ov=min(o[3],l[3])-max(o[1],l[1])
            if ov>0.55*min(o[3]-o[1],l[3]-l[1]) and ((-0.01<l[0]-o[2]<0.018 and not new(o[0],l[0])) or (-0.01<o[0]-l[2]<0.018 and not new(l[0],o[0]))):
                a,c=(o,l) if o[0]<l[0] else (l,o); o[:]=[min(o[0],l[0]),min(o[1],l[1]),max(o[2],l[2]),max(o[3],l[3]),a[4]+' '+c[4]]; break
        else: out.append(list(l))
    return out
def blocks(n):
    B=[]
    for l in sorted(lines(n),key=lambda l:l[1]):
        best=None
        for b in B:
            last=b[-1]; left=min(k[0] for k in b[-4:]); right=max(k[2] for k in b); gap=l[1]-last[3]
            near=abs(l[0]-left)<0.02 and gap<0.032 and gap>-0.006
            near=near and (l[2]-l[0]<1.35*(right-left)+0.03 and (len(b)<2 or l[2]<right+0.05))
            # A first line that starts later, behind a name
            near=near or (len(b)==1 and -0.006<gap<0.012 and l[0]<last[0]<l[2] and abs(l[2]-last[2])<0.05)
            # A last line that ends where the others end
            near=near or (-0.006<gap<0.012 and l[0]>last[0] and abs(l[2]-last[2])<0.012)
            if near and (best is None or abs(l[0]-left)<abs(l[0]-min(k[0] for k in best))): best=b
        if best is not None: best.append(l)
        else: B.append([l])
    return [b for b in B if sum(len(l[4]) for l in b)>=(45 if len(b)>1 else 60)]
def box(b): return min(l[0] for l in b),b[0][1],max(l[2] for l in b),max(l[3] for l in b)
def order(B):
    if len(B)<2: return B
    R=[(box(b),b) for b in B]
    def cut(i,least):   # the widest clear lane along an axis
        s=sorted(R,key=lambda r:r[0][i]); end=s[0][0][i+2]; best=(least,None)
        for r in s[1:]:
            if r[0][i]-end>best[0]: best=(r[0][i]-end,(end+r[0][i])/2)
            end=max(end,r[0][i+2])
        return best
    v=cut(0,0.004)
    if v[1] is not None: i,c=0,v[1]
    else:
        h=cut(1,-0.004)
        if h[1] is None: return [b for _,b in sorted(R,key=lambda r:(r[0][1],r[0][0]))]
        i,c=1,h[1]
    a=[b for r,b in R if (r[i]+r[i+2])/2<c]; z=[b for r,b in R if (r[i]+r[i+2])/2>=c]
    return order(a)+order(z) if a and z else B
def text(n):
    B=order(blocks(n)); return B if sum(len(l[4]) for b in B for l in b)>=110 else []
if __name__=='__main__':
    import sys
    T={n:text(n) for n in P}; print(sum(1 for t in T.values() if t),'pages with text;',sum(len(l[4]) for t in T.values() for b in t for l in b),'characters of',sum(len(l[4]) for p in P.values() for l in p))
    for n in map(int,sys.argv[1:]):
        print('=====',n)
        for b in T[n]: print([round(v,3) for v in box(b)],len(b),'|',' / '.join(l[4] for l in b[:3])[:110],'...',b[-1][4][:40])
