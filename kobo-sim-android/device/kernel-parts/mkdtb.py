# The pretend board: QEMU's parts, plus the Kobo's own memory reservations.
import re,sys
s=open('virt.dts').read()
res='''	reserved-memory {
		#address-cells = <2>; #size-cells = <2>; ranges;
		a@43000000 { reg = <0 0x43000000 0 0x30000>; no-map; };
		b@43030000 { reg = <0 0x43030000 0 0x3d0000>; no-map; };
		c@43400000 { reg = <0 0x43400000 0 0x100000>; no-map; };
		d@50000000 { reg = <0 0x50000000 0 0x3ea600>; no-map; };
		e@56000000 { reg = <0 0x56000000 0 0x2200000>; no-map; };
		consys { no-map; size = <0 0x400000>; alignment = <0 0x1000000>; alloc-ranges = <0 0x40000000 0 0x50000000>; };
		wifi { no-map; size = <0 0x300000>; alignment = <0 0x1000000>; alloc-ranges = <0 0x40000000 0 0x50000000>; };
		rest { no-map; size = <0 0x611000>; alignment = <0 0x1000>; alloc-ranges = <0 0x40000000 0 0x50000000>; };  /* brings the total to the 448868 kB the real Kobo reports */
	};
'''
args,ird=sys.argv[1],int(sys.argv[2])
s=re.sub(r'\tchosen \{.*?\};\n','\tchosen { bootargs = "%s"; linux,initrd-start = <0x4a000000>; linux,initrd-end = <%#x>; };\n'%(args,0x4a000000+ird)+res,s,flags=re.S)
cpu=lambda n:'\t\tcpu@%d { device_type = "cpu"; compatible = "arm,cortex-a53"; reg = <%d>; enable-method = "psci"; phandle = <%#x>; };\n'%(n,n,0x45+n)
cpus='\tcpus {\n\t\t#address-cells = <1>; #size-cells = <0>;\n'+cpu(0)+cpu(1)+'\t\tcpu-map { cluster0 { core0 { cpu = <0x45>; }; core1 { cpu = <0x46>; }; }; };\n\t\tenergy-costs { mt8512-core-cost0 { busy-cost-data = <0 0>; idle-cost-data = <0>; }; mt8512-cluster-cost0 { busy-cost-data = <0 0>; idle-cost-data = <0>; }; };\n\t};\n'
s=re.sub(r'\tcpus \{.*?\n\t\};\n',lambda m:cpus,s,flags=re.S)
s=re.sub(r'\tpmu \{.*?\n\t\};\n','',s,flags=re.S)
open('sim.dts','w').write(s)
