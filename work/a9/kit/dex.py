# Assembles a tiny hello program in Android's DEX format.
import struct,hashlib,zlib
H="Hello from Android 9 on your Kobo!"
props=["java.vm.name","java.vm.version","os.arch","java.vm.specification.version"]
strs=sorted(set([H,"LHello;","Ljava/lang/Object;","Ljava/lang/String;","Ljava/lang/System;","Ljava/io/PrintStream;","V","VL","LL","[Ljava/lang/String;","main","out","println","getProperty"]+props))
si=strs.index
types=sorted([si(t) for t in ["LHello;","Ljava/io/PrintStream;","Ljava/lang/Object;","Ljava/lang/String;","Ljava/lang/System;","V","[Ljava/lang/String;"]]); T=lambda n:types.index(si(n))
Str="Ljava/lang/String;"
protos=sorted([("V",(Str,),"VL"),("V",("["+Str,),"VL"),(Str,(Str,),"LL")],key=lambda p:(T(p[0]),[T(x) for x in p[1]])); P=lambda r,a:[(p[0],p[1]) for p in protos].index((r,a))
fields=[(T("Ljava/lang/System;"),T("Ljava/io/PrintStream;"),si("out"))]
meths=sorted([(T("LHello;"),P("V",("["+Str,)),si("main")),(T("Ljava/io/PrintStream;"),P("V",(Str,)),si("println")),(T("Ljava/lang/System;"),P(Str,(Str,)),si("getProperty"))],key=lambda m:(m[0],m[2],m[1]))
M=lambda n:[m[2] for m in meths].index(si(n))
u=lambda *w:struct.pack('<%dH'%len(w),*w)
code=u(0x0062,0)                                           # sget-object v0, System.out
pr=u(0x206e,M("println"),0x0010)                           # invoke-virtual {v0,v1}, println
code+=u(0x011a,si(H))+pr
for p in props: code+=u(0x011a,si(p))+u(0x1071,M("getProperty"),0x0001)+u(0x010c)+pr   # const-string, getProperty, move-result, println
code+=u(0x000e)
def uleb(n):
    b=b''
    while True:
        c=n&0x7f; n>>=7; b+=bytes([c|(0x80 if n else 0)])
        if not n: return b
hs=0x70; o_str=hs; o_typ=o_str+4*len(strs); o_pro=o_typ+4*len(types); o_fld=o_pro+12*len(protos); o_met=o_fld+8*len(fields); o_cls=o_met+8*len(meths); o_data=o_cls+32
data=b''; pos=lambda:o_data+len(data)
def al():
    global data
    data+=b'\0'*(-len(data)%4)
mp=[(0,1,0),(1,len(strs),o_str),(2,len(types),o_typ),(3,len(protos),o_pro),(4,len(fields),o_fld),(5,len(meths),o_met),(6,1,o_cls)]
al(); o_code=pos(); data+=struct.pack('<HHHHII',3,1,2,0,0,len(code)//2)+code; mp.append((0x2001,1,o_code))
al(); tl={}; first=pos()
for p in protos: al(); tl[p[1]]=pos(); data+=struct.pack('<I',len(p[1]))+b''.join(u(T(x)) for x in p[1])
mp.append((0x1001,len(protos),first)); al(); so=[]; first=pos()
for s in strs: so.append(pos()); data+=uleb(len(s))+s.encode()+b'\0'
mp.append((0x2002,len(strs),first)); o_cd=pos(); data+=uleb(0)+uleb(0)+uleb(1)+uleb(0)+uleb(M("main"))+uleb(9)+uleb(o_code); mp.append((0x2000,1,o_cd))
al(); o_map=pos(); mp.append((0x1000,1,o_map)); data+=struct.pack('<I',len(mp))+b''.join(struct.pack('<HHII',t,0,n,o) for t,n,o in mp)
ids=b''.join(struct.pack('<I',x) for x in so)+b''.join(struct.pack('<I',x) for x in types)+b''.join(struct.pack('<III',si(p[2]),T(p[0]),tl[p[1]]) for p in protos)+b''.join(struct.pack('<HHI',*f) for f in fields)+b''.join(struct.pack('<HHI',*m) for m in meths)+struct.pack('<8I',T("LHello;"),1,T("Ljava/lang/Object;"),0,0xffffffff,0,o_cd,0)
size=o_data+len(data)
hd=struct.pack('<20I',size,hs,0x12345678,0,0,o_map,len(strs),o_str,len(types),o_typ,len(protos),o_pro,len(fields),o_fld,len(meths),o_met,1,o_cls,len(data),o_data)
body=hd+ids+data; sha=hashlib.sha1(body).digest(); out=b'dex\n035\0'+struct.pack('<I',zlib.adler32(sha+body)&0xffffffff)+sha+body
assert len(out)==size; open('hello.dex','wb').write(out); print('hello.dex',size,'bytes')
