# Join the parts and add the labels Kobo's kernel checks: version text and one fingerprint per function used.
import json,subprocess,struct
from elftools.elf.elffile import ELFFile
parts=['w_%s.o'%n for n in 'main virtio virtio_ring virtio_mmio virtio_input virtio_blk virtio_console virtio_net fb'.split()]
Z=['../../v/bin/python','-m','ziglang','ld.lld']; subprocess.run(Z+['-r','-o','all.o']+parts,check=True)
crc=json.load(open('crc.json')); und=sorted({s.name for s in ELFFile(open('all.o','rb')).get_section_by_name('.symtab').iter_symbols() if s['st_shndx']=='SHN_UNDEF' and s.name})
miss=[u for u in und if u not in crc]; print(len(und),'kernel functions used; not available:',miss)
o='#include <linux/module.h>\n#include <linux/vermagic.h>\n#include <linux/compiler.h>\nMODULE_INFO(vermagic,VERMAGIC_STRING);\n__visible struct module __this_module __attribute__((section(".gnu.linkonce.this_module")))={.name="simdrv",.init=init_module,.arch=MODULE_ARCH_INIT,};\nstatic const struct modversion_info v[] __used __attribute__((section("__versions")))={\n'
o+=''.join('{%#x,"%s"},\n'%(crc[u],u) for u in ['module_layout']+und if u in crc and (u!='module_layout' or 1))+'};\nstatic const char dep[] __used __attribute__((section(".modinfo")))="depends=";\n'
open('mod.c','w').write(o); subprocess.run('MOD=simdrv bash cc.sh mod.o mod.c -c',shell=True,check=True)
subprocess.run(Z+['-r','-T','../m/linux/v4.9/scripts/module-common.lds','-o','simdrv.ko','all.o','mod.o'],check=True)
e=ELFFile(open('simdrv.ko','rb')); print([x for x in e.get_section_by_name('.modinfo').data().split(b'\0') if x]); m=e.get_section_by_name('.gnu.linkonce.this_module'); print('module struct',m['sh_size'])
r={}
for s in e.iter_sections():
    if s['sh_type'] in('SHT_REL','SHT_RELA'):
        for x in s.iter_relocations(): r[x['r_info_type']]=r.get(x['r_info_type'],0)+1
print('relocation kinds',r,[ (s.name,s['sh_size']) for s in e.iter_sections() if s['sh_flags']&2][:30])
