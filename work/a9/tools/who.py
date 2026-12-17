"""who.py FILE [SECONDS] : processor time per thread group and per part of the program (first own-package frame on the stack) in a sampled recording"""
import sys,struct,collections,re
d=open(sys.argv[1],'rb').read(); lim=float(sys.argv[2])*1e6 if len(sys.argv)>2 else 1e18; e=d.index(b'*end\n')+5; M={}; T={}; sec=''
for l in d[:e].decode('utf8','replace').splitlines():
    if l[0:1]=='*': sec=l; continue
    if sec=='*threads': t,n=l.split('\t',1); T[int(t)]=n
    elif sec=='*methods': w=l.split('\t'); M[int(w[0],16)]=w[1]+'.'+w[2]
b=d[e:]; p=struct.unpack('<H',b[6:8])[0]; rec=struct.unpack('<H',b[16:18])[0]; S=collections.defaultdict(list); L={}; th=collections.Counter(); part=collections.Counter(); leaf=collections.Counter()
def own(st):
    for m in reversed(st):
        n=M.get(m,'?')
        if n.startswith(('java.','android.','com.android.','dalvik.','kotlin','libcore.','sun.','androidx.','jdk.')): continue
        q=n.split('.'); return '.'.join(q[:4]) if q[0] in('com','io','org') else '(shortened name) '+n.split('.')[0]
    return M.get(st[0],'?').rsplit('.',1)[0] if st else '-'
while p+rec<=len(b):
    t,a,c,w=struct.unpack('<HIII',b[p:p+14]); p+=rec
    if w>lim: continue
    s=S[t]
    if t in L and c>L[t]: dc=c-L[t]; th[re.sub(r'\d+','#',T.get(t,'?'))]+=dc; part[own(s)]+=dc; leaf[M.get(s[-1],'?') if s else '-']+=dc
    L[t]=c; m=a&~3
    if a&3==0: s.append(m)
    else:
        while s and s.pop()!=m: pass
for n,c in(('thread',th),('part',part),('function',leaf)):
    print(f'-- by {n} (total {sum(c.values())/1e6:.0f} s)'); [print(f'{v/1e6:6.1f} s  {k[:110]}') for k,v in c.most_common(22)]
