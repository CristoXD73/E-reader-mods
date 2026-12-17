"""gaps.py FILE [N] : the longest stretches of the main thread between two samples: when (wall s), how long (wall/cpu ms), where"""
import sys,struct,collections
d=open(sys.argv[1],'rb').read(); N=int(sys.argv[2]) if len(sys.argv)>2 else 15; e=d.index(b'*end\n')+5; M={}; T={}; sec=''
for l in d[:e].decode('utf8','replace').splitlines():
    if l[0:1]=='*': sec=l; continue
    if sec=='*threads': t,n=l.split('\t',1); T[int(t)]=n
    elif sec=='*methods': w=l.split('\t'); M[int(w[0],16)]=w[1].split('.')[-1]+'.'+w[2]
b=d[e:]; off=struct.unpack('<H',b[6:8])[0]; rec=struct.unpack('<H',b[16:18])[0]; main=next(t for t,n in T.items() if n=='main'); p=off; s=[]; last=None; g=[]; end=0
while p+rec<=len(b):
    tid,a,c,w=struct.unpack('<HIII',b[p:p+14]); p+=rec; end=max(end,w)
    if tid!=main: continue
    if last: g.append((c-last[0],w-last[1],last[1],[M.get(x,'?') for x in s[-5:]]))
    last=(c,w); m=a&~3
    if a&3==0: s.append(m)
    else:
        while s and s.pop()!=m: pass
print(f'total {end/1e6:.1f} s')
for c,w,at,s in sorted(g,key=lambda x:-x[0])[:N]: print(f'at {at/1e6:5.2f} s  cpu {c/1e3:6.0f} ms  wall {w/1e3:6.0f} ms  ',' > '.join(s))
