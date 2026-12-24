import re,collections
P={}
for l in open('text.tsv',encoding='utf8'):
    f=l.rstrip('\n').split('\t'); n=int(f[0][5:8]); b=[]
    for t in f[1:]:
        x,y,w,h,s=t.split(',',4); b.append((float(x),float(y),float(w),float(h),s))
    P[n]=b
def body(n): return sum(len(s) for x,y,w,h,s in P[n] if h<0.03 and len(s)>12)
if __name__=='__main__':
    hist=collections.Counter(min(20,body(n)//100) for n in P); print('chars/100:',sorted(hist.items()))
    for n in range(6,14): print(n,body(n),[s for x,y,w,h,s in P[n]][:45 if n in(7,8,9,10) else 4])
    print('--- big headings')
    for n in sorted(P):
        big=[(round(h,3),s) for x,y,w,h,s in P[n] if h>0.032 and len(s)>3 and re.search('[A-Za-z]{3}',s)]
        if big and body(n)<700: print(n,body(n),big[:3])
