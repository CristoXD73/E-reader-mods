set -e
L=$1; G=$PWD/gen; rm -rf $G; mkdir -p $G/generated/uapi/linux $G/arm/generated/asm $G/arm/generated/uapi/asm $G/generated
python3 - "$L" "$G" <<'E'
import re,sys
L,G=sys.argv[1:]; o=[]
for l in open('../../probe/out/live.config'):
    m=re.match(r'CONFIG_(\w+)=(.*)',l.strip())
    if m: k,v=m.groups(); o.append('#define CONFIG_%s%s'%(k,'_MODULE 1' if v=='m' else ' 1' if v=='y' else ' '+v))
open(G+'/generated/autoconf.h','w').write('\n'.join(o)+'\n')
for f,d in(('arch/arm/include/asm/Kbuild','arm/generated/asm'),('arch/arm/include/uapi/asm/Kbuild','arm/generated/uapi/asm')):
    for l in open(L+'/'+f):
        m=re.match(r'generic-y\s*\+=\s*(\S+)',l)
        if m: open(f'{G}/{d}/{m[1]}','w').write('#include <asm-generic/%s>\n'%m[1])
open(G+'/generated/uapi/linux/version.h','w').write('#define LINUX_VERSION_CODE %d\n#define KERNEL_VERSION(a,b,c) (((a) << 16) + ((b) << 8) + (c))\n'%(4*65536+9*256+77))
open(G+'/generated/utsrelease.h','w').write('#define UTS_RELEASE "4.9.77"\n')
E
awk -f $L/arch/arm/tools/gen-mach-types $L/arch/arm/tools/mach-types > $G/arm/generated/asm/mach-types.h 2>/dev/null || true
