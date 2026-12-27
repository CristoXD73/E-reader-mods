#!/usr/bin/env python3
"""a9boot_lmk.py IN.c OUT.c : add a small low-memory manager to a9boot.c (Android's lmkd, cut down).

Kobo's kernel has no low-memory killer, no memory cgroups and no memory-pressure events. Android still
tells "lmkd" each app's importance (its oom_adj) and its memory levels, but a9boot only read and dropped
those messages, so every Android process had the same priority: when memory ran out, Linux killed the
biggest process, usually the system itself. With this patch a9boot:
  - writes each app's importance to /proc/PID/oom_score_adj, as lmkd does, so Linux's own out-of-memory
    killer picks an idle app, never the system or the app on screen;
  - closes the least important cached app (importance 900 or more: nothing on screen or playing) when
    both free and cache memory fall under Android's own levels, at most one per second;
  - answers lmkd's kill-count question, so Android never waits on it;
  - protects itself (oom_score_adj -1000), as Android's own init does: it is what holds Android together.
Apps on screen, visible, playing sound or running a service are never closed by it.

It also makes the start faster: a9boot found the Kobo's reading app (nickel) and its watchdog (sickel)
by trying every process number from 2 to 99999 twice, 200,000 file opens, which took 17-25 seconds on
the emulator before Android even began. Now it reads the list of running processes once.
"""
import sys

src, dst = sys.argv[1], sys.argv[2]
s = open(src).read()

CODE = r'''
/* lmk: a cut-down lmkd (see a9boot_lmk.py). Android sends {cmd, ...} as big-endian ints. */
#define LMK_MIN_ADJ 900                       /* only cached apps: nothing on screen, playing or serving */
static int lmk_n, lmk_free[6], lmk_adj[6], lmk_kills; static double lmk_last;
static struct { int pid, adj; } lmk_p[1024]; static int lmk_np;
static uint32_t lmk_be(const unsigned char *b){ return (uint32_t)b[0]<<24|b[1]<<16|b[2]<<8|b[3]; }
static void lmk_cmd(int fd,const unsigned char *b,int len){
    int n=len/4; if(n<1) return; int cmd=(int)lmk_be(b);
    if(cmd==0){ lmk_n=0; for(int i=1;i+1<n&&lmk_n<6;i+=2){ lmk_free[lmk_n]=(int)lmk_be(b+4*i); lmk_adj[lmk_n++]=(int)lmk_be(b+4*i+4); } say("lmk: %d memory levels from Android",lmk_n); }
    else if(cmd==1&&n>=4){ int pid=(int)lmk_be(b+4),adj=(int)lmk_be(b+12); char f[40],v[16]; snprintf(f,sizeof f,"/proc/%d/oom_score_adj",pid); snprintf(v,sizeof v,"%d",adj);
        int h=open(f,O_WRONLY|O_CLOEXEC); if(h>=0){ if(write(h,v,strlen(v))<0){} close(h); }
        int i=0; while(i<lmk_np&&lmk_p[i].pid!=pid) i++; if(i==lmk_np&&lmk_np<1024) lmk_np++; if(i<lmk_np){ lmk_p[i].pid=pid; lmk_p[i].adj=adj; } }
    else if(cmd==2&&n>=2){ int pid=(int)lmk_be(b+4); for(int i=0;i<lmk_np;i++) if(lmk_p[i].pid==pid){ lmk_p[i]=lmk_p[--lmk_np]; break; } }
    else if(cmd==4){ unsigned char r[8]={0,0,0,4,(unsigned char)(lmk_kills>>24),(unsigned char)(lmk_kills>>16),(unsigned char)(lmk_kills>>8),(unsigned char)lmk_kills}; if(send(fd,r,8,MSG_DONTWAIT)<0){} } }
static long lmk_kb(const char *m,const char *k){ const char *p=strstr(m,k); return p?atol(p+strlen(k)):0; }
static void lmk_check(void){
    static int self; if(!self){ self=1; int h=open("/proc/self/oom_score_adj",O_WRONLY|O_CLOEXEC); if(h>=0){ if(write(h,"-1000",5)<0){} close(h); } } /* like Android's init: never the one killed */
    if(!lmk_n||!lmk_np||now()-lmk_last<1) return;
    char m[2048]; int h=open("/proc/meminfo",O_RDONLY|O_CLOEXEC); if(h<0) return; int r=read(h,m,sizeof m-1); close(h); if(r<=0) return; m[r]=0;
    long fr=lmk_kb(m,"MemFree:")/4, fi=(lmk_kb(m,"\nCached:")+lmk_kb(m,"Buffers:")-lmk_kb(m,"Shmem:"))/4, min=1001;   /* pages, as the levels */
    for(int i=0;i<lmk_n;i++) if(fr<lmk_free[i]&&fi<lmk_free[i]){ min=lmk_adj[i]; break; }
    if(min<LMK_MIN_ADJ) min=LMK_MIN_ADJ; if(min>1000) return;
    int best=-1; long bestrss=0;
    for(int i=0;i<lmk_np;i++){ if(lmk_p[i].adj<min) continue; char f[40]; long a=0,rss=0; snprintf(f,sizeof f,"/proc/%d/statm",lmk_p[i].pid); FILE *s=fopen(f,"re"); if(!s){ lmk_p[i--]=lmk_p[--lmk_np]; continue; } if(fscanf(s,"%ld %ld",&a,&rss)!=2) rss=0; fclose(s);
        if(best<0||lmk_p[i].adj>lmk_p[best].adj||(lmk_p[i].adj==lmk_p[best].adj&&rss>bestrss)){ best=i; bestrss=rss; } }
    if(best<0) return; lmk_last=now();
    if(kill(lmk_p[best].pid,SIGKILL)==0){ lmk_kills++; say("lmk: low memory (free %ld MB, cache %ld MB): closed cached app %d, importance %d, %ld MB",fr/256,fi/256,lmk_p[best].pid,lmk_p[best].adj,bestrss/256); } }
'''

def swap(old, new):
    global s
    if s.count(old) != 1: sys.exit(f"anchor not found exactly once: {old[:70]!r}")
    s = s.replace(old, new)

wf = "static void wfile(const char *p,const char *v){"
i = s.index(wf); j = s.index("\n", i) + 1
s = s[:j] + CODE + s[j:]
swap("else if(q[5].revents){ char j[256]; int r; while((r=recv(lc,j,sizeof j,0))>0){}",
     "else if(q[5].revents){ char j[256]; int r; while((r=recv(lc,j,sizeof j,0))>0) lmk_cmd(lc,(unsigned char *)j,r);")
swap("for(int i=0;i<nsv;i++) if(sv[i].again&&now()>sv[i].again) start(sv+i); }",
     "for(int i=0;i<nsv;i++) if(sv[i].again&&now()>sv[i].again) start(sv+i); lmk_check(); }")
FREEZE = r'''
/* pause the Kobo's own apps: one pass over /proc (was: every number up to 99999, once per name) */
static void freeze2(const char *a,const char *b){ int pa[8],pb[8],na=0,nb=0; DIR *d=opendir("/proc"); struct dirent *e; if(!d) return;
    while((e=readdir(d))){ int i=atoi(e->d_name); if(i<2) continue; char p[40],c[64]; snprintf(p,sizeof p,"/proc/%d/comm",i); int f=open(p,O_RDONLY|O_CLOEXEC); if(f<0) continue; int n=read(f,c,63); close(f); if(n<1) continue; c[n-1]=0;
        if(!strcmp(c,a)&&na<8) pa[na++]=i; else if(!strcmp(c,b)&&nb<8) pb[nb++]=i; } closedir(d);
    for(int i=0;i<na&&nfrz<8;i++){ kill(pa[i],SIGSTOP); frz[nfrz++]=pa[i]; say("paused %s (%d)",a,pa[i]); }   /* the watchdog first, as before */
    for(int i=0;i<nb&&nfrz<8;i++){ kill(pb[i],SIGSTOP); frz[nfrz++]=pb[i]; say("paused %s (%d)",b,pb[i]); } }
'''
i = s.index("static void freeze(const char *name){"); j = s.index("\n", i) + 1
s = s[:i] + FREEZE.lstrip() + s[j:]                     # replaces the old one-name scan
swap('freeze("sickel"); freeze("nickel");', 'freeze2("sickel","nickel");')
swap("#include <errno.h>", "#include <dirent.h>\n#include <errno.h>")
open(dst, "w").write(s)
print(f"patched: {dst}")
