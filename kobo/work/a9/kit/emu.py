import faulthandler; faulthandler.dump_traceback_later(25,exit=True)
# Runs the real ARM launcher with pretend kernel answers and prints what it asks the kernel to do.
import sys,struct
from unicorn import *; from unicorn.arm_const import *
from elftools.elf.elffile import ELFFile
mode=sys.argv[1]; u=Uc(UC_ARCH_ARM,UC_MODE_ARM); e=ELFFile(open('a9hello','rb')); end=0
u.mem_map(0,0x400000)
for s in e.iter_segments():
    if s['p_type']=='PT_LOAD': u.mem_write(s['p_vaddr'],s.data()); end=max(end,s['p_vaddr']+s['p_memsz'])
ph=e['e_phoff']+min(s['p_vaddr']-s['p_offset'] for s in e.iter_segments() if s['p_type']=='PT_LOAD')
ST=0x7f000000; u.mem_map(ST,0x200000); u.mem_map(0x50000000,0x1000000); hp=[0x50000000]; brk=[(end+0xfff)&~0xfff]
u.reg_write(UC_ARM_REG_C1_C0_2,u.reg_read(UC_ARM_REG_C1_C0_2)|(0xf<<20)); u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
p=ST+0x1f0000; u.mem_write(p,b'a9hello\0/K\0'+b'\x11'*16)
sp=p-0x400; v=[2,p,p+8,0,0,3,ph,4,e['e_phentsize'],5,e['e_phnum'],6,4096,9,e['e_entry'],16,0x1fb0d6,11,0,12,0,13,0,14,0,23,0,25,p+11,0,0]; u.mem_write(sp,struct.pack('<%dI'%len(v),*v)); u.reg_write(UC_ARM_REG_SP,sp)
log=[]; fds={}; nf=[3]; forks=[0]; clk=[0]; rd={}; out=[b'']; gone=[0]; waits=[0]
def cs(a):
    b=b''
    while a:
        c=bytes(u.mem_read(a,1))
        if c==b'\0': break
        b+=c; a+=1
    return b.decode()
def opened(n,fl):
    if mode=='noimage' and n.endswith('.img'): return -2
    f=nf[0]; nf[0]+=1; fds[f]=n; rd[f]=0; return f
def data(n):
    if n=='/proc/meminfo': return b'MemTotal: 448868 kB\nMemAvailable:   280880 kB\n'
    if n=='/proc/1/mounts': gone[0]+=1; return b'/dev/root / ext4 rw 0 0\n'+(b'' if mode=='usb' and gone[0]>2 else b'/dev/x /mnt/onboard vfat rw 0 0\n')
    if n.endswith('hello.dex'): return b'dex\n'
    return b''
def stat_rdev(a):
    u.mem_write(a,b'\0'*104); u.mem_write(a+16,struct.pack('<I',0o20666)); u.mem_write(a+32,struct.pack('<Q',0x103))
def sysc(n,a):
    if n in(5,322):
        i=0 if n==5 else 1; q=cs(a[i]); r=opened(q,a[i+1]); log.append(f'open {q} = {r}'); return r
    if n==6: return 0 if fds.pop(a[0],None) else -9
    if n==4:
        d=bytes(u.mem_read(a[1],a[2])); 
        if fds.get(a[0],'').endswith('report'): out[0]+=d
        return a[2]
    if n==146: return 0
    if n==3:
        if a[0] in rd:
            d=data(fds.get(a[0],''))[rd[a[0]]:][:a[2]]; rd[a[0]]+=len(d); u.mem_write(a[1],d); return len(d) if d or 'pipe' not in fds.get(a[0],'') else -11
        return -9
    if n in(2,120,190):
        forks[0]+=1; 
        return 0 if forks[0]==1 else 4000+forks[0]
    if n==337: log.append(f'UNSHARE {hex(a[0])}'); return -1 if mode=='nounshare' else 0
    if n==21:
        log.append(f'MOUNT {cs(a[0])} on {cs(a[1])} type {cs(a[2])} flags {hex(a[3])} opts {cs(a[4])}'); return -22 if mode=='badmount' and cs(a[2])=='ext4' else 0
    if n in(39,323): log.append('mkdir '+cs(a[0] if n==39 else a[1])); return 0
    if n in(14,324): log.append('mknod '+cs(a[0] if n==14 else a[1])); return 0
    if n in(195,196): stat_rdev(a[1]); return 0
    if n==327: stat_rdev(a[2]); return 0
    if n==397: return -38
    if n==54: log.append(f'ioctl {fds.get(a[0])} {hex(a[1])}'); return 2 if a[1]==0x4c82 else 0
    if n==359: r=[opened('pipe',0),opened('pipe',0)]; u.mem_write(a[0],struct.pack('<2I',*r)); return 0
    if n==281: return opened('socket',0)
    if n==292: return -11
    if n==114:
        waits[0]+=1
        if waits[0]<(6 if mode=='usb' else 3) or mode=='hang' and forks[0]==3 and 0x80000000>a[0] and clk[0]<140: return 0
        waits[0]=0; st=9 if mode=='hang' and clk[0]>=100 else 0x0100 if mode=='fail2' and forks[0]==3 else 0
        u.mem_write(a[1],struct.pack('<I',st)); u.mem_write(a[3],b'\0'*72); return a[0] if a[0]<0x80000000 else 1
    if n in(263,403): clk[0]+=1; u.mem_write(a[1],struct.pack('<2I',clk[0],0) if n==263 else struct.pack('<2q',clk[0],0)); return 0
    if n in(168,336): return 0
    if n==192: r=hp[0]; hp[0]+=(a[1]+0xfff)&~0xfff; return r
    if n==45:
        if a[0]>brk[0]: brk[0]=a[0]
        return brk[0]
    if n==0xf0005: u.reg_write(UC_ARM_REG_C13_C0_3,a[0]); return 0
    if n==37 and a[0]>>31 and clk[0]>=100: clk[0]=max(clk[0],200)
    if n==37: log.append(f'kill {a[0]-(1<<32) if a[0]>>31 else a[0]} sig {a[1]}'); return 0
    if n in(1,248): log.append(f'EXIT {a[0]}'); u.emu_stop(); raise SystemExit
    if n in(12,15,20,57,60,63,66,91,118,125,126,143,174,175,220,221,224,256,282,306,333,358,199,256,94): return 0
    log.append(f'?? syscall {n}'); return 0
trace=[]
def intr(uc,no,_):
    trace.append((u.reg_read(UC_ARM_REG_R7),hex(u.reg_read(UC_ARM_REG_R0)),hex(u.reg_read(UC_ARM_REG_R1))))
    if len(trace)>60000: log.append('LOOP '+str(trace[-12:])); u.emu_stop(); return
    if no!=2: log.append(f'CRASH int {no} pc {hex(u.reg_read(UC_ARM_REG_PC))}'); u.emu_stop(); return
    a=[u.reg_read(r) for r in(UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3,UC_ARM_REG_R4,UC_ARM_REG_R5)]
    try: u.reg_write(UC_ARM_REG_R0,sysc(u.reg_read(UC_ARM_REG_R7),a)&0xffffffff)
    except SystemExit: pass
u.hook_add(UC_HOOK_INTR,intr)
if len(sys.argv)>2:
    import threading,time
    def w():
        time.sleep(10); print('syscalls',len(trace),trace[-15:],log[-8:],'pc',hex(u.reg_read(UC_ARM_REG_PC)),flush=True)
    threading.Thread(target=w,daemon=True).start()
try: u.emu_start(e['e_entry'],0xfffffff0,timeout=20_000_000)
except UcError as x: log.append(f'CRASH {x} pc {hex(u.reg_read(UC_ARM_REG_PC))}')
if mode=='ok': print('\n'.join(l for l in log if '/proc/1/mounts' not in l))
else: print('  '+' | '.join(l for l in log if l.startswith(('UNSHARE','MOUNT','kill','EXIT','CRASH','??')) )[-520:])
print('--- report'); print(out[0].decode())
