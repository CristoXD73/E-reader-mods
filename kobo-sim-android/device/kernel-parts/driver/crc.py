# Read the kernel's own list of exported functions and their fingerprints.
import struct,json,glob,io
from elftools.elf.elffile import ELFFile
d=open('../../rk/Image','rb').read(); B=0xc0008000; N=len(d)
def s(a):
    o=a-B
    if not 0<=o<N: return None
    e=d.find(b'\0',o,o+80)
    if e<=o: return None
    t=d[o:e]
    return t.decode() if all(48<=c<58 or 65<=c<91 or c==95 or 97<=c<123 for c in t) else None
w=struct.unpack('<%dI'%(N//4),d[:N//4*4]); runs=[]; i=0
while i<len(w)-1:
    if B<=w[i]<B+0x1000000 and s(w[i+1]):
        j=i; names=[]
        while j<len(w)-1 and w[j]>=B and (n:=s(w[j+1])): names.append(n); j+=2
        if len(names)>200: runs.append((i,names)); i=j; continue
    i+=1
known={}; ex=None
for f in glob.glob('*.ko'):
    e=ELFFile(open(f,'rb')); v=e.get_section_by_name('__versions').data()
    for k in range(0,len(v),64): known[v[k+4:k+64].split(b'\0')[0].decode()]=struct.unpack('<I',v[k:k+4])[0]
    m=e.get_section_by_name('.gnu.linkonce.this_module'); print(f,'struct module size',m['sh_size'],'| vermagic',[x for x in e.get_section_by_name('.modinfo').data().split(b'\0') if x.startswith(b'vermagic')]); r=e.get_section_by_name('.rel.gnu.linkonce.this_module'); st=e.get_section_by_name('.symtab'); print('  ',[(hex(x['r_offset']),st.get_symbol(x['r_info_sym']).name) for x in r.iter_relocations()])
print([(hex(B+i*4),len(n),n[0],n[-1]) for i,n in runs]); names=[x for _,n in runs for x in n]; end=runs[-1][0]+2*len(runs[-1][1])
best=None
for off in range(end-4,end+4000):
    for probe in ('printk',):
        pass
    c=w[off:off+len(names)]
    hit=sum(known.get(n)==v for n,v in zip(names[:400]+names[-400:],c[:400]+c[-400:]))
    if best is None or hit>best[0]: best=(hit,off)
c=w[best[1]:best[1]+len(names)]; m=dict(zip(names,c)); ok=sum(m.get(k)==v for k,v in known.items() if k in m); tot=sum(k in m for k in known)
print('exported functions:',len(m),'| checked against Kobo\'s own Wi-Fi/Bluetooth drivers:',ok,'of',tot,'match')
json.dump(m,open('crc.json','w'))
