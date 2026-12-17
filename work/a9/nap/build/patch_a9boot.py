"""patch_a9boot.py FILE : adds the nap to a9boot.c (freeze all of Android, give the screen and the memory back to Kobo's reader, and wake it again)"""
import sys; p=sys.argv[1]; s=open(p).read()
def rep(a,b,n=1):
    global s
    assert s.count(a)==n,(s.count(a),a[:80]); s=s.replace(a,b)
rep('#include <linux/futex.h>\n','#include <linux/fs.h>\n#include <linux/futex.h>\n')
# settings written at the start: remember the new value too, to set it again after a nap
rep('static struct { char path[120],old[120]; } wr[20]; static int nwr;','static struct { char path[120],old[120],val[120]; } wr[20]; static int nwr;')
rep('snprintf(wr[nwr].path,120,"%s",p); nwr++; }','snprintf(wr[nwr].path,120,"%s",p); snprintf(wr[nwr].val,120,"%s",v); nwr++; }')
# every service joins the freezer group before it starts, so all of Android is in it
rep('static struct svc *find(','''/* ---- nap: instead of switching Android off, all of it is frozen (the kernel's "freezer" group), and Linux moves its memory to the swap file while Kobo's reader runs.
 * Frozen programs use no processor time and no battery. Waking up takes a few seconds, starting again more than a minute.
 *   in : the round Home button (a9touch tells us with SIGUSR1), `kill -USR1` from outside, or "idleoff" minutes asleep without sound
 *   out: SIGUSR2, from start-android.sh ("Audible" in Kobo's menu)
 * While it naps, /data is frozen too (clean on the disk, so even pulling the battery does no harm). /tmp/a9boot.state says "awake" or "nap". */
static int frs=-1,nap,napok,napask,datafd=-1,andfd=-1,stfd=-1; static double napat,napend;
static void frzopen(void){ mk("oem/.z",0700,0,0); if(mount("cgroup","oem/.z","cgroup",MS_NOSUID|MS_NODEV|MS_NOEXEC,"freezer")){ say("nap: this kernel has no freezer (%s)",strerror(errno)); return; }
    mkdir("oem/.z/a9",0700); frp=open("oem/.z/a9/cgroup.procs",O_WRONLY|O_CLOEXEC); frs=open("oem/.z/a9/freezer.state",O_RDWR|O_CLOEXEC); umount2("oem/.z",MNT_DETACH); /* hidden from Android; the open files keep it */
    if(frp<0||frs<0) say("nap: freezer: %s",strerror(errno)); else napok=1; }
static int frz_(const char *v){ char b[24]; for(int i=0;i<100;i++){ if(pwrite(frs,v,strlen(v),0)<0&&!i) say("nap: %s: %s",v,strerror(errno)); int n=pread(frs,b,23,0); if(n>0&&!strncmp(b,v,strlen(v))) return 1; usleep(20000); } return 0; }
static void state(const char *v){ if(stfd>=0&&!ftruncate(stfd,0)&&pwrite(stfd,v,strlen(v),0)<0){} }
static struct svc *find(''')
rep('static void start(struct svc *s){','static int frp=-1;   /* the freezer group (see nap) */\nstatic void start(struct svc *s){')
rep('    setpgid(0,0); sigset_t n;','    if(frp>=0&&write(frp,"0",1)<0) dprintf(outp[1],"nap: not in the freezer group: %s\\n",strerror(errno));\n    setpgid(0,0); sigset_t n;')
# the reader's picture: keep the file open for writing, and one more file for Android's picture
rep('close(f); shotfd=open(shotf,O_RDONLY|O_CLOEXEC); }','close(f); shotfd=open(shotf,O_RDWR|O_CLOEXEC); snprintf(shotf,sizeof shotf,"%s/android.raw",d); andfd=open(shotf,O_RDWR|O_CREAT|O_CLOEXEC,0644); }')
rep('static void putback(void){ if(shotfd>=0){ for(int i=0;i<1448;i++) if(read(shotfd,shot+i*4288,4288)<0) break; struct','''static void grabpic(int f){ if(f>=0) for(int i=0;i<1448;i+=8) if(pwrite(f,shot+i*4288,8*4288,i*4288)<0) break; }
static void showpic(int f){ if(f>=0){ for(int i=0;i<1448;i+=8) if(pread(f,shot+i*4288,8*4288,i*4288)<0) break; struct''')
rep('ioctl(fbh,HWTCON_SEND_UPDATE,&u); } for(int i=nfrz-1','ioctl(fbh,HWTCON_SEND_UPDATE,&u); } }\nstatic void putback(void){ if(nap) return; showpic(shotfd); for(int i=nfrz-1')
rep('static int oldtmp=-1;','''static int touchpid(void){ struct svc *s=find("touch"); return s?s->pid:0; }
static int mute(void){ int play=0; char b[300]; FILE *f=fopen("/proc/net/unix","re"); if(f){ while(fgets(b,sizeof b,f)) if(strstr(b," 03 ")&&strstr(b,"@kobo-sound")) play=1; fclose(f); } return !play; }
static void nap_in(void){ double t=now(); napask=0; if(!napok||nap||!nfrz) return; grabpic(andfd);
    if(!frz_("FROZEN")){ frz_("THAWED"); say("nap: Android could not be frozen, it stays on"); if(touchpid()) kill(touchpid(),SIGUSR2); return; }
    if(datafd>=0&&ioctl(datafd,FIFREEZE,0)) say("nap: storage: %s",strerror(errno));
    for(int i=nwr-1;i>=0;i--) wfile(wr[i].path,wr[i].old); light(1); putback(); nap=1; napat=now(); state("nap\\n"); say("nap: Android sleeps, Kobo's reader is back (%.2f s)",now()-t); }
static void nap_out(void){ double t=now(); if(!nap) return; nfrz=0; freeze2("sickel","nickel"); grabpic(shotfd); showpic(andfd); double p=now();
    for(int i=0;i<nwr;i++) wfile(wr[i].path,wr[i].val); if(datafd>=0&&ioctl(datafd,FITHAW,0)) say("nap: storage: %s",strerror(errno)); frz_("THAWED"); if(touchpid()) kill(touchpid(),SIGUSR2); nap=0; asleep=0; napend=now(); state("awake\\n");
    say("nap: awake again after %.0f s (picture after %.2f s, running after %.2f s)",now()-napat,p-t,now()-t); }
/* While Android naps, its two image files lie open on the part of the storage that Kobo hands to a computer over USB. The reader lets go of that part first
 * (it unmounts it): then Android must let go too, at once, or the computer and the Kobo would both write there. The next start is a full one. */
static void nap_watch(void){ if(!nap||!nfrz) return; char f[40],b[400]; int on=0; snprintf(f,sizeof f,"/proc/%d/mounts",frz[nfrz-1]); FILE *h=fopen(f,"re"); if(!h) return; while(fgets(b,sizeof b,h)) if(strstr(b," /mnt/onboard ")) on=1; fclose(h); if(!on){ say("nap: the storage is going to a computer: ending Android"); quit=1; } }
static int oldtmp=-1;''')
rep('''    if(f){ while(fgets(b,sizeof b,f)) if(strstr(b," 03 ")&&strstr(b,"@kobo-sound")) play=1; fclose(f); } if(play){ asleep=now(); return; } say("asleep for %d minutes without sound: switching Android off",idlemin); quit=1; }''',
'''    if(f){ while(fgets(b,sizeof b,f)) if(strstr(b," 03 ")&&strstr(b,"@kobo-sound")) play=1; fclose(f); } if(play){ asleep=now(); return; } if(idlenap){ say("asleep for %d minutes without sound: nap",idlemin); idlenap=2; asleep=now(); return; } say("asleep for %d minutes without sound: switching Android off",idlemin); quit=1; }''')
rep('static int nli,idlemin;','static int nli,idlemin,idlenap;')
rep('    freeze2("sickel","nickel"); savescreen(dirp);','    stfd=openat(oldtmp,"a9boot.state",O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0644); freeze2("sickel","nickel"); savescreen(dirp);')
rep('    mount("tmpfs","mnt","tmpfs"','    datafd=open("data",O_RDONLY|O_DIRECTORY|O_CLOEXEC); frzopen(); idlenap=napok&&nfrz>0;\n    mount("tmpfs","mnt","tmpfs"')
rep('sigaddset(&ss,SIGINT);','sigaddset(&ss,SIGINT); sigaddset(&ss,SIGUSR1); sigaddset(&ss,SIGUSR2);')
rep('if(si.ssi_signo!=SIGCHLD) quit=1;','{ if(si.ssi_signo==SIGUSR1){ if((int)si.ssi_pid==touchpid()) nap_in(); else if(touchpid()&&!nap){ napask=1; kill(touchpid(),SIGUSR1); } } else if(si.ssi_signo==SIGUSR2) nap_out(); else if(si.ssi_signo!=SIGCHLD) quit=1; }   /* asked from outside: a9touch must let go of the screen and the buttons first, and then tells us */')
rep('lmk_check(); prio_check(); idle_check(); }','if(nap){ nap_watch(); continue; } lmk_check(); prio_check(); idle_check(); if(idlenap==2&&touchpid()){ idlenap=1; kill(touchpid(),SIGUSR1); } }')
rep('    say("stopping Android"); light(1);','    if(nap){ nap=0; if(datafd>=0) ioctl(datafd,FITHAW,0); for(int i=0;i<nsv;i++) if(sv[i].pid) kill(-sv[i].pid,SIGKILL); frz_("THAWED"); nfrz=0; shotfd=-1; } /* it ends without waking up; the reader is already there */\n    if(datafd>=0) close(datafd);\n    state("off\\n"); say("stopping Android"); light(1);')
open(p,'w').write(s)

s=open(p).read()
rep('int main(int c,char **v){\n    if(c!=2) return 2;','''/* a9boot squeeze MB : leave this much memory free: asks for it, so that Linux moves what nobody uses (a paused reader, a napping Android) to the swap file, and gives it back */
static int squeeze(long mb){ wfile("/proc/self/oom_score_adj","1000"); char m[2048]; int h=open("/proc/meminfo",O_RDONLY); int r=h<0?0:read(h,m,sizeof m-1); m[r>0?r:0]=0; if(lmk_kb(m,"MemFree:")>=mb<<10) return 0; long n=mb<<20; char *p=mmap(0,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); if(p==MAP_FAILED) return 1; for(long i=0;i<n;i+=4096) p[i]=1; return 0; }
int main(int c,char **v){
    if(c==3&&!strcmp(v[1],"squeeze")) return squeeze(atol(v[2])); if(c!=2) return 2;''')
open(p,'w').write(s)

s=open(p).read()
rep('#include <sys/prctl.h>\n','#include <sys/prctl.h>\n#include <sys/ptrace.h>\n')
rep('/* pause the Kobo\'s own apps: one pass over /proc','''/* Kobo's reader claims the power button and the cover switch for itself (EVIOCGRAB) and would keep that claim while it is paused: the button would be dead in Android,
 * and every press would wait for the reader. So before it is paused, let it call ioctl(file, EVIOCGRAB, 0) itself, the way a debugger would. It does not need the claim back. */
static void ungrab(int pid){ char f[64],l[64]; int fds[8],n=0; snprintf(f,sizeof f,"/proc/%d/fd",pid); DIR *d=opendir(f); struct dirent *e; if(!d) return;
    while((e=readdir(d))&&n<8){ char q[320]; snprintf(q,sizeof q,"/proc/%d/fd/%s",pid,e->d_name); int k=readlink(q,l,63); if(k<=0) continue; l[k]=0; if(!strncmp(l,"/dev/input/event",16)) fds[n++]=atoi(e->d_name); } closedir(d); if(!n) return;
    int st,ok=0,free_=0,let=0; if(ptrace(PTRACE_ATTACH,pid,0,0)){ say("buttons: %s",strerror(errno)); return; } if(waitpid(pid,&st,__WALL)!=pid||!WIFSTOPPED(st)){ ptrace(PTRACE_DETACH,pid,0,0); return; }
    unsigned long was[18],r[18],at=0; if(!ptrace(PTRACE_GETREGS,pid,0,was)){ int thumb=was[16]>>5&1;      /* it waits in a system call: the "svc" instruction is at its program counter or just before */
        for(int o=0;o<=8&&!at;o+=2){ errno=0; unsigned long a=was[15]-o,w=ptrace(PTRACE_PEEKTEXT,pid,(void*)(a&~3UL),0); if(errno) continue; if(thumb){ if((w>>((a&2)*8)&0xffff)==0xdf00) at=a; } else if(!(a&3)&&w==0xef000000) at=a; }
        if(!at) say("buttons: no way in (pc %lx)",was[15]);
        for(int t=0;t<4&&at&&ok+free_<n;t++) for(int i=0;i<n;i++){ if(!i){ let+=ok; ok=free_=0; } /* again until every one answers: the first call can get lost in the stop itself */ memcpy(r,was,sizeof r); r[0]=fds[i]; r[1]=0x40044590; r[2]=0; r[7]=54; r[12]=0; r[15]=at; r[17]=(unsigned long)-1; if(ptrace(PTRACE_SETREGS,pid,0,r)) break;
            for(int k=0;k<10;k++){ if(ptrace(PTRACE_SYSCALL,pid,0,0)||waitpid(pid,&st,__WALL)!=pid||!WIFSTOPPED(st)) break;       /* stops at every begin and end of a system call; register 12 says which: 1 = end */
                if((WSTOPSIG(st)&0x7f)!=SIGTRAP||ptrace(PTRACE_GETREGS,pid,0,r)||r[12]!=1||r[7]!=54||r[15]==at) continue; if(!r[0]) ok++; else if((long)r[0]==-EINVAL) free_++; break; } }
        ptrace(PTRACE_SETREGS,pid,0,was); }
    ptrace(PTRACE_DETACH,pid,0,(void*)SIGSTOP); say("buttons: the reader let go of %d; %d of %d devices are free",let+ok,ok+free_,n); }
/* pause the Kobo\'s own apps: one pass over /proc''')
rep('for(int i=0;i<nb&&nfrz<8;i++){ kill(pb[i],SIGSTOP);','for(int i=0;i<nb&&nfrz<8;i++){ ungrab(pb[i]); kill(pb[i],SIGSTOP);')
open(p,'w').write(s)

s=open(p).read()
rep('frp=open("oem/.z/a9/cgroup.procs",O_WRONLY|O_CLOEXEC);','frp=open("oem/.z/a9/cgroup.procs",O_RDWR|O_CLOEXEC);')
rep('    for(int r=0;r<40;r++){ /* everything','''    if(frp>=0) for(int r=0;r<60;r++){ char l[4096]; int n=pread(frp,l,sizeof l-1,0); if(n<=0) break; l[n]=0; for(char *q=l;*q;){ int k=strtol(q,&q,10); if(k>1) kill(k,SIGKILL); while(*q&&(*q<'0'||*q>'9')) q++; } while(waitpid(-1,0,WNOHANG)>0){} usleep(50000); } /* the freezer group knows every one of them */
    else for(int r=0;r<40;r++){ /* everything''')
open(p,'w').write(s)

# late PKG : keep this app switched off until kobo-settings.sh switches it on, once Audible is on the screen (System UI: 30 s of a 110 s start)
s=open(p).read()
rep('static void putback(void);\n','''static void putback(void);
static void setp(const char *n,const char *v);
static void late(const char *pkg){ const char *f="data/system/users/0/package-restrictions.xml",*t="data/system/users/0/package-restrictions.kobo"; struct stat st; int i=open(f,O_RDONLY|O_CLOEXEC); if(i<0) return; if(fstat(i,&st)||st.st_size<40||st.st_size>1<<20){ close(i); return; }
    char *b=calloc(1,st.st_size+80),*o=calloc(1,st.st_size+80); int n=read(i,b,st.st_size); close(i); if(n!=st.st_size||!strstr(b,"</package-restrictions>")) return; char k[200]; int kl=snprintf(k,sizeof k,"<pkg name=\\"%s\\"",pkg); char *q=strstr(b,k); if(!q) return; char *e=strchr(q,'>'); if(!e) return;
    char *a=strstr(q," enabled=\\""); int l; if(a&&a<e){ char *z=strchr(a+10,'"'); if(!z||z>e) return; l=snprintf(o,st.st_size+80,"%.*s enabled=\\"2\\"%s",(int)(a-b),b,z+1); } else l=snprintf(o,st.st_size+80,"%.*s enabled=\\"2\\"%s",(int)(q+kl-b),b,q+kl);
    int w=open(t,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0660); if(w<0) return; int ok=write(w,o,l)==l&&!fsync(w); fchown(w,st.st_uid,st.st_gid); fchmod(w,st.st_mode&07777); close(w); if(!ok||rename(t,f)){ unlink(t); say("late %s: %s",pkg,strerror(errno)); return; } setp("kobo.late",pkg); say("%s waits until the first app is on the screen",pkg); free(b); free(o); }
''')
rep('''        else if(sscanf(b,"idleoff %299s",a1)==1) idlemin=atoi(a1);''','''        else if(sscanf(b,"idleoff %299s",a1)==1) idlemin=atoi(a1);
        else if(sscanf(b,"late %299s",a1)==1) late(a1);''')
rep('''setp("ro.property_service.version","2");''','''setp("ro.property_service.version","2"); { int u=open("/dev/a9up",O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0644); if(u>=0){ fchown(u,1000,1000); close(u); } } /* a9screen writes here when the first app shows */''')
open(p,'w').write(s)
