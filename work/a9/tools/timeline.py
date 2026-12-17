"""timeline.py FILE : the main thread second by second: processor use, and for every long wait what it was in (stack, top first)"""
import sys,struct,collections
d=open(sys.argv[1],'rb').read(); e=d.index(b'*end\n')+5; M={}; T={}; sec=''
for l in d[:e].decode('utf8','replace').splitlines():
    if l[0:1]=='*': sec=l; continue
    if sec=='*threads': t,n=l.split('\t',1); T[int(t)]=n
    elif sec=='*methods': w=l.split('\t'); M[int(w[0],16)]=w[1].split('.')[-1]+'.'+w[2]
b=d[e:]; off=struct.unpack('<H',b[6:8])[0]; rec=struct.unpack('<H',b[16:18])[0]; main=next(t for t,n in T.items() if n=='main'); p=off; s=[]; last=None; cpu=collections.Counter(); g=[]
while p+rec<=len(b):
    tid,a,c,w=struct.unpack('<HIII',b[p:p+14]); p+=rec
    if tid!=main: continue
    if last:
        dc,dw=c-last[0],w-last[1]; cpu[int(last[1]/1e6)]+=dc
        if dw>400000: g.append((last[1],dw,dc,[M.get(x,'?') for x in s]))
    last=(c,w); m=a&~3
    if a&3==0: s.append(m)
    else:
        while s and s.pop()!=m: pass
print('busy per second (%):',' '.join(f'{i}:{cpu[i]/1e4:.0f}' for i in range(max(cpu)+1)))
for at,dw,dc,st in g: print(f'\nat {at/1e6:.1f} s: {dw/1e6:.1f} s long, working {dc/1e6:.1f} s of it\n   '+' < '.join(reversed(st[-14:])))
