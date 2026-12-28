import ext4,struct,io
from elftools.elf.elffile import ELFFile
f=open('../work/raw.img','rb'); f.seek(1024); sb=f.read(1024)
print('blocks',struct.unpack('<I',sb[4:8])[0],'bs',1024<<struct.unpack('<I',sb[24:28])[0],'compat/incompat/rocompat',[hex(x) for x in struct.unpack('<III',sb[92:104])],'state',struct.unpack('<H',sb[58:60])[0])
v=ext4.Volume(f); libs={}
def ls(p):
    i=v.root
    for c in p.split('/'):
        i=next(v.inodes[e.inode] for e,_ in i.opendir() if e.name_str==c)
    return {e.name_str:v.inodes[e.inode] for e,_ in i.opendir()}
B=ls('bin'); L=ls('lib'); print('modes',oct(B['dalvikvm32'].i_mode.value if hasattr(B['dalvikvm32'].i_mode,'value') else 0))
def need(i):
    e=ELFFile(io.BytesIO(i.open().read())); interp=[s.get_interp_name() for s in e.iter_segments() if s['p_type']=='PT_INTERP']
    d=e.get_section_by_name('.dynamic'); return e['e_machine'],interp,[t.needed for t in d.iter_tags() if t.entry.d_tag=='DT_NEEDED']
seen=set(); todo=['libart.so','libjavacore.so','libopenjdk.so','libopenjdkjvm.so','libjavacrypto.so','libicuuc.so','libicui18n.so','libexpat.so','libz.so']; miss=[]
for b in('toybox','dalvikvm32'): m,i,n=need(B[b]); print(b,m,i,n); todo+=n
while todo:
    n=todo.pop()
    if n in seen: continue
    seen.add(n)
    if n not in L: miss.append(n); continue
    todo+=need(L[n])[2]
print(len(seen),'libraries needed, missing:',miss)
a=v.root
art=ls('framework/arm')
for n in ('boot.art','boot-framework.art'):
    h=art[n].open().read(64); print(n,h[:8],'base',hex(struct.unpack('<I',h[8:12])[0]),'size',struct.unpack('<I',h[12:16])[0],[hex(x) for x in struct.unpack('<8I',h[16:48])])
print('reserved span', [hex(x) for x in struct.unpack('<16I',art['boot.art'].open().read(64))])
