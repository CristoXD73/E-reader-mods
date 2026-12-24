# view.py FILE.xtc SCREEN(0-based)... : writes real-size PNGs next to this file
import sys,struct,zlib,os
f=open(sys.argv[1],'rb'); h=f.read(0x38); n=struct.unpack('<H',h[6:8])[0]; table=struct.unpack('<Q',h[0x18:0x20])[0]
lv={0:255,1:43,2:125,3:0}
for a in sys.argv[2:]:
    i=int(a); f.seek(table+16*i); off,size,w,hh=struct.unpack('<QIHH',f.read(16)); f.seek(off+22); d=f.read(size-22); cb=hh//8; p2=w*cb
    rows=[]
    for y in range(hh):
        r=bytearray([0])
        for x in range(w):
            at=(w-1-x)*cb+y//8; b=7-y%8; r.append(lv[((d[at]>>b)&1)<<1|((d[p2+at]>>b)&1)])
        rows.append(bytes(r))
    def ch(t,b): return struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b))
    open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'v%04d.png'%i),'wb').write(b'\x89PNG\r\n\x1a\n'+ch(b'IHDR',struct.pack('>IIBBBBB',w,hh,8,0,0,0,0))+ch(b'IDAT',zlib.compress(b''.join(rows)))+ch(b'IEND',b''))
print(n)
