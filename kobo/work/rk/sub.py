# A small copy of only what the hello test uses, taken from the same Android image.
import ext4,os,re,io,shutil
from elftools.elf.elffile import ELFFile
v=ext4.Volume(open('../a9/work/raw.img','rb')); R='sys9'; shutil.rmtree(R,ignore_errors=True)
def node(p):
    i=v.root
    for c in p.split('/'): i=next(v.inodes[e.inode] for e,_ in i.opendir() if e.name_str==c)
    return i
T=[l.rstrip('\n').split(' ',2) for l in open('../a9/work/tree.txt')]; libs={p[5:] for m,s,p in T if re.fullmatch(r'/lib/[^/]+',p)}
want={'/bin/linker','/bin/toybox','/bin/dalvikvm32','/usr/icu/icudt60l.dat','/etc/public.libraries.txt','/build.prop'}|{p for m,s,p in T if re.match(r'/usr/share/zoneinfo/',p)}
want|={p for m,s,p in T if re.match(r'/framework/(arm/)?boot[^/]*\.(art|oat|vdex)$',p)}|{x[len('/system'):] for x in open('../a9/kit/bcp').read().split(':')}
todo=['libart.so','libjavacore.so','libopenjdk.so','libopenjdkjvm.so','libjavacrypto.so','libicuuc.so','libicui18n.so','libexpat.so','libz.so','libnativehelper.so','liblog.so','libc++.so','libc.so','libm.so','libdl.so','libselinux.so','libcutils.so','libcrypto.so']; seen=set()
while todo:
    n=todo.pop()
    if n in seen: continue
    seen.add(n); want.add('/lib/'+n); e=ELFFile(io.BytesIO(node('lib/'+n).open().read())); todo+=[t.needed for t in e.get_section_by_name('.dynamic').iter_tags() if t.entry.d_tag=='DT_NEEDED']
tot=0
for m,s,p in T:
    if p not in want or m[:2]=='40': continue
    o=R+p; os.makedirs(os.path.dirname(o),exist_ok=True); n=node(p[1:])
    if m.startswith('12'): b=n.open().read() if hasattr(n,'open') else b''; os.symlink(b.decode().rstrip('\0'),o)
    else: open(o,'wb').write(n.open().read()); os.chmod(o,0o755 if '/bin/' in p else 0o644); tot+=int(s)
print(len(want),'files',tot//10**6,'MB')
