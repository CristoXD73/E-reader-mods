import subprocess,socket,json,time,sys,re,os
extra=sys.argv[2:]; secs=float(sys.argv[1])
for f in('q.sock','ram.bin'):
    if os.path.exists(f): os.unlink(f)
q=subprocess.Popen(['qemu-system-arm','-M','virt,highmem=off,gic-version=2','-cpu','max','-smp','2','-m','512','-display','none','-nic','none','-kernel','kobo-kernel.elf','-device','loader,file=rd.gz,addr=0x4a000000,force-raw=on','-device','loader,file=sim.dtb,addr=0x44000000,force-raw=on','-qmp','unix:q.sock,server=on,wait=off','-serial','none']+extra,stderr=subprocess.PIPE)
time.sleep(secs); s=socket.socket(socket.AF_UNIX); s.connect('q.sock'); f=s.makefile('rw'); f.readline()
def a(**c):
    f.write(json.dumps(c)+'\n'); f.flush()
    while True:
        r=json.loads(f.readline())
        if 'return' in r or 'error' in r: return r
a(execute='qmp_capabilities'); print(a(execute='human-monitor-command',arguments={'command-line':'info registers'})['return'][:420])
print(a(execute='screendump',arguments={'filename':os.path.abspath('shot.png'),'format':'png'})); a(execute='pmemsave',arguments={'val':0x40000000,'size':0x3000000,'filename':os.path.abspath('ram.bin')}); a(execute='quit'); q.wait(5); print(q.stderr.read().decode()[:500])
