import struct,zlib,lzma,gzip,re,sys
d=open('boot-on.img','rb').read()
def fdt(d,off=0):
    m,tot,so,sto,_,v=struct.unpack('>6I',d[off:off+24]); p=off+so; path=[]; out={}
    while 1:
        t=struct.unpack('>I',d[p:p+4])[0]; p+=4
        if t==1: e=d.index(b'\0',p); path.append(d[p:e].decode()); p=(e+4)&~3 if off%4==0 else p+((e-p+4)&~3)
        elif t==2: path.pop()
        elif t==3:
            l,n=struct.unpack('>II',d[p:p+8]); n0=off+sto+n; nm=d[n0:d.index(b'\0',n0)].decode(); out['/'.join(path)+'/'+nm]=d[p+8:p+8+l]; p+=8+((l+3)&~3)
        elif t==9: return out
i=d.find(b'\xd0\x0d\xfe\xed')
print('magic',d[:16],'first fdt at',i)
if i==0:
    o=fdt(d)
    for k,v in o.items(): print(k,len(v), v[:60] if len(v)<200 else '')
for sig,n in((b'\x1f\x8b\x08','gzip'),(b'\xfd7zXZ','xz'),(b'\x04\x22\x4d\x18','lz4'),(b'\x02\x21\x4c\x18','lz4-legacy'),(b'\x18\x28\x6f\x01','zImage magic')): print(n,[m.start() for m in re.finditer(re.escape(sig),d)][:8])
open('Image','wb').write(o['/images/kernel@1/data']); open('real.dtb','wb').write(o['/images/fdt@1/data'])
import hashlib; print('kernel checksum in boot file matches:',hashlib.sha256(o['/images/kernel@1/data']).digest()==o['/images/kernel@1/hash@1/value'])
k=o['/images/kernel@1/data']; print(re.findall(rb'Linux version [^\n\0]+',k)); i=k.find(b'IKCFG_ST'); c=gzip.decompress(k[i+8:k.find(b'IKCFG_ED')]); open('fw.config','wb').write(c)
