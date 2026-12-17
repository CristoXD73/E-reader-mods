"""trace.py FILE [N] : reads an Android method trace (am profile --sampling) and lists where the main thread's time goes"""
import sys,struct,collections
d=open(sys.argv[1],'rb').read(); N=int(sys.argv[2]) if len(sys.argv)>2 else 45
e=d.index(b'*end\n')+5; head=d[:e].decode('utf8','replace'); b=d[e:]
sec=None; M={}; T={}; clock=''
for l in head.splitlines():
    if l.startswith('*'): sec=l; continue
    if sec=='*version': clock+=l+' '
    elif sec=='*threads': t,n=l.split('\t',1); T[int(t)]=n
    elif sec=='*methods':
        w=l.split('\t'); M[int(w[0],16)]=(w[1],w[2])
magic,ver,off,start=struct.unpack('<IHHQ',b[:16]); rec=struct.unpack('<H',b[16:18])[0] if ver>=3 else (9 if ver==1 else 10); p=off
dual='clock=dual' in clock; WALL='wall' in sys.argv[3:]; main=min(T) if T else None
main=next((t for t,n in T.items() if n=='main'),main)
st=collections.defaultdict(list); selfc=collections.Counter(); inc=collections.Counter(); last={}; tot=collections.Counter(); stacks=collections.Counter()
while p+rec<=len(b):
    tid,a,t=struct.unpack('<HII',b[p:p+10]); t=struct.unpack('<I',b[p+10:p+14])[0] if WALL and rec>=14 else t; p+=rec; m=a&~3; act=a&3; s=st[tid]
    if tid in last and s:
        dt=t-last[tid]
        if 0<=dt<1<<31:
            tot[tid]+=dt
            if tid==main:
                selfc[s[-1]]+=dt
                for x in set(s): inc[x]+=dt
                stacks[tuple(s)]+=dt
    last[tid]=t
    if act==0: s.append(m)
    elif s:
        while s:
            if s.pop()==m: break
nm=lambda m:'.'.join(M.get(m,('?',hex(m))))
print(clock.strip()[:300]); print('threads:',', '.join(f'{T.get(t,t)} {v/1e6:.1f}s' for t,v in tot.most_common(8)))
z=max(1,tot[main]); print('--- self'); [print(f'{v*100/z:5.1f}% {nm(m)}') for m,v in selfc.most_common(N)]
print('--- including what it calls'); [print(f'{v*100/z:5.1f}% {nm(m)}') for m,v in inc.most_common(N*2)]
print('--- heaviest stacks')
for s,v in stacks.most_common(4): print(f'{v*100/z:.1f}%:',' > '.join(nm(m).split('.')[-2]+'.'+nm(m).split('.')[-1] for m in s[-26:]))
