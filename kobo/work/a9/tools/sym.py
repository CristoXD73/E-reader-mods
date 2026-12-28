"""sym.py FILE : turns "lib.so 0xOFF" lines into function names, using the libraries in ../lib (fetched from system9.img when missing)"""
import sys,os,subprocess,bisect
H=os.path.dirname(os.path.abspath(__file__)); L=H+'/../lib/'; D='/opt/homebrew/opt/e2fsprogs/sbin/debugfs'; C={}
def load(n):
    if n in C: return C[n]
    p=L+n
    if n.endswith('.so') and not os.path.exists(p): subprocess.run([D,'-R',f'dump /lib/{n} {p}',H+'/../slim/system9.img'],capture_output=True)
    if not n.endswith('.so') and not os.path.exists(p): subprocess.run([D,'-R',f'dump /bin/{n} {p}',H+'/../slim/system9.img'],capture_output=True)
    s=[]
    if os.path.exists(p) and os.path.getsize(p):
        r=subprocess.run(['xcrun','llvm-nm','-D','-n','--defined-only',p],capture_output=True,text=True).stdout
        for l in r.splitlines():
            w=l.split()
            if len(w)==3 and w[1] in 'TtWwVi': s.append((int(w[0],16)&~1,w[2].split('@')[0]))
    s.sort(); C[n]=s; return s
def name(lib,off):
    s=load(lib); i=bisect.bisect_right(s,(off,'~'))-1
    return (s[i][1],off-s[i][0]) if i>=0 else ('?',off)
def dem(ns):
    r=subprocess.run(['xcrun','llvm-cxxfilt'],input='\n'.join(ns),capture_output=True,text=True).stdout.splitlines(); return r if len(r)==len(ns) else ns
if __name__=='__main__':
    out=[]
    for l in open(sys.argv[1]):
        w=l.split()
        if len(w)==2 and w[1].startswith('0x') and '.' in w[0] or (len(w)==2 and w[0] in('linker','app_process32')): n,o=name(w[0],int(w[1],16)); out.append((w[0],n,o))
        else: print(l.rstrip()[:160])
    for (a,_,o),d in zip(out,dem([x[1] for x in out])): print(f'{a:38s} {d[:110]} +{o:x}')
