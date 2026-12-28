#!/bin/bash
# build.sh : makes a9usb.ko (the USB-C host switch, see a9usb.c) for the Kobo's own kernel, with the recipe of work/ks/mod (clang + labels from crc.json).
# Needs the kernel source: the disk image work/ks/src.sparseimage mounted so that work/ks/m/linux/v4.9 is there.
set -e
U=$(cd "$(dirname "$0")" && pwd); M=$U/../mod; L=$M/../m/linux/v4.9; P=$U/../../v/bin/python
[ -d $L/drivers/usb/mtu3 ] || { echo "kernel source missing: mount work/ks/src.sparseimage"; exit 1; }
cd $M; [ -f gen/generated/autoconf.h ] || bash gen.sh $L
MOD=a9usb bash cc.sh $U/a9usb.o $U/a9usb.c -c -I$L/drivers/usb/mtu3
cd $U; $P - <<'E'
import json,subprocess
from elftools.elf.elffile import ELFFile
Z=['../../v/bin/python','-m','ziglang','ld.lld']; crc=json.load(open('../mod/crc.json'))
und=sorted({s.name for s in ELFFile(open('a9usb.o','rb')).get_section_by_name('.symtab').iter_symbols() if s['st_shndx']=='SHN_UNDEF' and s.name and s.name!='__this_module'})
miss=[u for u in und if u not in crc]
if miss: raise SystemExit('not available in the Kobo kernel: %s'%miss)
o='#include <linux/module.h>\n#include <linux/vermagic.h>\n#include <linux/compiler.h>\nMODULE_INFO(vermagic,VERMAGIC_STRING);\n'
o+='__visible struct module __this_module __attribute__((section(".gnu.linkonce.this_module")))={.name="a9usb",.init=init_module,.exit=cleanup_module,.arch=MODULE_ARCH_INIT,};\n'
o+='static const struct modversion_info v[] __used __attribute__((section("__versions")))={\n'+''.join('{%#x,"%s"},\n'%(crc[u],u) for u in ['module_layout']+und)+'};\n'
o+='static const char dep[] __used __attribute__((section(".modinfo")))="depends=";\n'
open('modinfo.c','w').write(o)
subprocess.run('cd ../mod && MOD=a9usb bash cc.sh ../usb/modinfo.o ../usb/modinfo.c -c',shell=True,check=True)
subprocess.run(Z+['-r','-T','../m/linux/v4.9/scripts/module-common.lds','-o','a9usb.ko','a9usb.o','modinfo.o'],check=True)
e=ELFFile(open('a9usb.ko','rb')); print('a9usb.ko:',len(und),'kernel functions;',[x.decode() for x in e.get_section_by_name('.modinfo').data().split(b'\0') if x])
E
rm -f a9usb.o modinfo.o modinfo.c; ls -l a9usb.ko
