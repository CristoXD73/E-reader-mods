# Kernel log straight from the emulator's memory, for when the device itself does not answer.
import socket,json,re,os,sys
R='/tmp/kobosim-android-501/'; s=socket.socket(socket.AF_UNIX); s.settimeout(20); s.connect(R+'qmp'); f=s.makefile('rw'); f.readline()
def a(**c):
    f.write(json.dumps(c)+'\n'); f.flush()
    while True:
        r=json.loads(f.readline())
        if 'return' in r or 'error' in r: return r
a(execute='qmp_capabilities'); a(execute='pmemsave',arguments={'val':0x40000000,'size':0x3000000,'filename':R+'ram.bin'}); d=open(R+'ram.bin','rb').read(); os.unlink(R+'ram.bin')
i=[m.start() for m in re.finditer(rb'Linux version 4\.9\.77 \(',d)][-1]
L=[re.sub(r'^.{0,3}\(\d\)\[(\d+:[^\]]*)\]',r'[\1] ',x.decode(errors='replace')) for x in re.findall(rb'[\x09\x20-\x7e]{5,}',d[i-60:i+500000])]
L=[x for x in L if '[' in x and not re.search(r'gpio_keys_probe|BOOTPROF|\] +[0-9a-f]{4}:? ',x)]
print('\n'.join(x[:170] for x in L[-int(sys.argv[1]):]))
