/* a9boot DIR : the startup program this Android image lacks. Prepares Android's folders in a private mount
 * namespace, keeps its settings ("properties"), starts what DIR/android.conf lists and collects the log.
 * DIR: system9.img (read-only), data9.img (Android's own storage). Stop with: kill $(cat /tmp/a9boot.pid) */
#include <sys/time.h>
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <linux/futex.h>
#include <linux/input.h>
#include <linux/loop.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <grp.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/ptrace.h>
#include <sys/resource.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "hwtcon_ioctl_cmd.h"
#include "steps.h"
#define ROOT "/tmp/a9root"
static int lg=-1; static long budget=6000000; static struct timespec t0;
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (t.tv_sec-t0.tv_sec)+(t.tv_nsec-t0.tv_nsec)/1e9; }
static void put(const char *b,int n){ if(lg>=0&&budget>0&&n>0){ budget-=n; if(write(lg,b,n)<0){} } }
static void say(const char *f,...){ char b[900]; int n=snprintf(b,sizeof b,"[%7.2f] boot: ",now()); va_list a; va_start(a,f); int k=vsnprintf(b+n,sizeof b-n-1,f,a); va_end(a); n+=k; if(n>(int)sizeof b-2) n=sizeof b-2; b[n++]='\n'; put(b,n); }
static int stf=-1; static void status(int p,const char *f,...){ char b[160]; int n=snprintf(b,sizeof b,"%d ",p); va_list a; va_start(a,f); n+=vsnprintf(b+n,sizeof b-n-1,f,a); va_end(a); if(n>(int)sizeof b-2) n=sizeof b-2; b[n++]='\n'; if(stf>=0&&write(stf,b,n)<0){} }
/* Screen off and on, read from Android's log ("light PATH" and "idleoff MINUTES" in android.conf). E-ink keeps its picture, so the front light going out is the
 * only sign that the Kobo is asleep. Android cannot put this Kobo into deep sleep; after MINUTES asleep without sound it is switched off, and Kobo's reader returns. */
static struct { int f,v; } li_[4]; static int nli,idlemin,idlenap; static double asleep; static int quit;
static int rdint(int f){ char b[24]; int n=pread(f,b,23,0); if(n<=0) return -1; b[n]=0; return atoi(b); }
static void wrint(int f,int v){ char b[24]; int n=snprintf(b,sizeof b,"%d\n",v); if(pwrite(f,b,n,0)<0) say("front light: %s",strerror(errno)); }
static void light(int on){ for(int i=0;i<nli;i++){ if(!on){ int v=rdint(li_[i].f); if(v>0){ li_[i].v=v; wrint(li_[i].f,0); } } else if(li_[i].v>0){ wrint(li_[i].f,li_[i].v); li_[i].v=0; } } }
static void idle_check(void){ static double last; if(!idlemin||!asleep||now()-asleep<idlemin*60.0||now()-last<60) return; last=now(); int play=0; char b[300]; FILE *f=fopen("/proc/net/unix","re");
    if(f){ while(fgets(b,sizeof b,f)) if(strstr(b," 03 ")&&strstr(b,"@kobo-sound")) play=1; fclose(f); } if(play){ asleep=now(); return; } if(idlenap){ say("asleep for %d minutes without sound: nap",idlemin); idlenap=2; asleep=now(); return; } say("asleep for %d minutes without sound: switching Android off",idlemin); quit=1; }
/* The loading bar: is this message one of the steps in steps.h? A * in the pattern stands for anything. */
static void step(const char *tag,const char *m){ static int best; if(best>=97) return; for(unsigned i=0;STEPS[i].p<100;i++){ if(STEPS[i].p<=best||strcmp(STEPS[i].tag,tag)) continue;
    const char *w=STEPS[i].m,*s=strchr(w,'*'); if(strncmp(m,w,s?(size_t)(s-w):strlen(w))||(s&&!strstr(m,s+1))) continue; best=STEPS[i].p; status(best,"%s",STEPS[i].say); say("step %d%%: %s",best,STEPS[i].say); } }
/* turn Android's own startup messages into readable steps */
static void watch(const char *tag,const char *m){ char w[90]; int k=0; const char *q; step(tag,m);
    if(!strcmp(tag,"PowerManagerService")){ if(!strncmp(m,"Sleeping",8)||!strncmp(m,"Dozing",6)||!strncmp(m,"Going to sleep",14)){ if(!asleep){ light(0); asleep=now(); } }   /* power button: "Sleeping", timer: only "Dozing" */ else if(!strncmp(m,"Waking up",9)){ light(1); asleep=0; } return; }
    if(!strcmp(tag,"Zygote")){ if(!strncmp(m,"Preloading classes",18)) status(0,"App engine: loading Android's 6,535 classes"); else if(!strncmp(m,"Preloading resources",20)) status(0,"App engine: loading pictures and text"); else if(!strncmp(m,"System server process",21)) status(0,"System server: born"); }
    else if(!strcmp(tag,"SystemServer")&&!strncmp(m,"Entered",7)) status(0,"System server: %s",m);
    else if(!strcmp(tag,"SystemServer")&&!strncmp(m,"Start",5)&&m[5]>='A'){ for(const char *c=m+5;*c>' '&&k<80;c++){ if(c>m+5&&*c>='A'&&*c<='Z'&&c[-1]>='a') w[k++]=' '; w[k++]=*c; } w[k]=0; status(0,"Service: %s",w); }
    else if(!strcmp(tag,"PackageManager.DexOptimizer")&&(q=strstr(m,".apk pkg="))){ const char *c=q; while(c>m&&c[-1]!='/') c--; status(0,"Preparing app: %.*s",(int)(q-c),c); }
    else if(!strcmp(tag,"ActivityManager")&&!strncmp(m,"Start proc ",11)){ const char *c=strchr(m+11,':'); if(c){ snprintf(w,sizeof w,"%.*s",(int)strcspn(c+1,"/ "),c+1); status(0,"App running: %s",w); } }
    else if(!strcmp(tag,"PackageManager")&&(q=strstr(m," changed; collecting"))){ const char *c=q; while(c>m&&c[-1]!='/') c--; snprintf(w,sizeof w,"%.*s",(int)(q-c),c); status(0,"Setting up app: %s",w); } }
static void putback(void);
static void setp(const char *n,const char *v);
static void late(const char *pkg){ const char *f="data/system/users/0/package-restrictions.xml",*t="data/system/users/0/package-restrictions.kobo"; struct stat st; int i=open(f,O_RDONLY|O_CLOEXEC); if(i<0) return; if(fstat(i,&st)||st.st_size<40||st.st_size>1<<20){ close(i); return; }
    char *b=calloc(1,st.st_size+80),*o=calloc(1,st.st_size+80); int n=read(i,b,st.st_size); close(i); if(n!=st.st_size||!strstr(b,"</package-restrictions>")) return; char k[200]; int kl=snprintf(k,sizeof k,"<pkg name=\"%s\"",pkg); char *q=strstr(b,k); if(!q) return; char *e=strchr(q,'>'); if(!e) return;
    char *a=strstr(q," enabled=\""); int l; if(a&&a<e){ char *z=strchr(a+10,'"'); if(!z||z>e) return; l=snprintf(o,st.st_size+80,"%.*s enabled=\"2\"%s",(int)(a-b),b,z+1); } else l=snprintf(o,st.st_size+80,"%.*s enabled=\"2\"%s",(int)(q+kl-b),b,q+kl);
    int w=open(t,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0660); if(w<0) return; int ok=write(w,o,l)==l&&!fsync(w); fchown(w,st.st_uid,st.st_gid); fchmod(w,st.st_mode&07777); close(w); if(!ok||rename(t,f)){ unlink(t); say("late %s: %s",pkg,strerror(errno)); return; } setp("kobo.late",pkg); say("%s waits until the first app is on the screen",pkg); free(b); free(o); }
static void die(const char *w){ putback(); say("FAILED at %s (%s)",w,strerror(errno)); _exit(1); }
static void mk(const char *p,int m,int u,int g){ if(mkdir(p,m)&&errno!=EEXIST) say("mkdir %s: %s",p,strerror(errno)); chown(p,u,g); chmod(p,m); }
/* ---- settings store: one bionic prop_area file; bionic's "pre-split" reader accepts a single file ---- */
struct pi_{ _Atomic uint32_t serial; char value[92]; char name[]; };
struct bt{ uint32_t namelen; _Atomic uint32_t prop,left,right,children; char name[]; };
struct area{ uint32_t used; _Atomic uint32_t serial; uint32_t magic,version,res[28]; char data[]; };
#define PA 262144
static struct area *pa;
static void *obj(uint32_t sz,uint32_t *off){ sz=(sz+3)&~3u; if(pa->used+sz>PA-sizeof *pa) return 0; *off=pa->used; pa->used+=sz; return pa->data+*off; }
static int cmpn(const char *a,uint32_t al,const char *b,uint32_t bl){ return al<bl?-1:al>bl?1:strncmp(a,b,al); }
static struct bt *newbt(const char *n,uint32_t l,_Atomic uint32_t *at){ uint32_t o; struct bt *b=obj(sizeof *b+l+1,&o); if(!b) return 0; b->namelen=l; memcpy(b->name,n,l); b->name[l]=0; *at=o; return b; }
static struct pi_ *prop(const char *name,int make){
    struct bt *cur=(struct bt*)pa->data; const char *r=name;
    for(;;){ const char *sep=strchr(r,'.'); uint32_t l=sep?(uint32_t)(sep-r):strlen(r); if(!l) return 0; struct bt *n;
        if(cur->children) n=(struct bt*)(pa->data+cur->children); else { if(!make) return 0; n=newbt(r,l,&cur->children); if(!n) return 0; }
        for(;;){ int c=cmpn(r,l,n->name,n->namelen); if(!c) break; _Atomic uint32_t *s=c<0?&n->left:&n->right; if(*s) n=(struct bt*)(pa->data+*s); else { if(!make) return 0; n=newbt(r,l,s); if(!n) return 0; break; } }
        cur=n; if(!sep) break; r=sep+1; }
    if(cur->prop) return (struct pi_*)(pa->data+cur->prop); if(!make) return 0;
    uint32_t o; struct pi_ *p=obj(sizeof *p+strlen(name)+1,&o); if(!p) return 0; strcpy(p->name,name); p->serial=0; cur->prop=o; return p; }
static void wake(_Atomic uint32_t *a){ syscall(SYS_futex,a,FUTEX_WAKE,0x7fffffff,0,0,0); }
static const char *getp(const char *n){ struct pi_ *p=prop(n,0); return p?p->value:""; }
static void setp(const char *n,const char *v){
    size_t l=strlen(v); if(l>91){ say("setting %s too long, cut",n); l=91; }
    int nw=!prop(n,0); struct pi_ *p=prop(n,1); if(!p){ say("settings store full (%s)",n); return; } if(!nw&&!strncmp(n,"ro.",3)) return;
    uint32_t s=p->serial|1; p->serial=s; memcpy(p->value,v,l); p->value[l]=0; p->serial=(uint32_t)(l<<24)|((s+1)&0xffffff); wake(&p->serial); pa->serial++; wake(&pa->serial); }
static void loadprops(const char *f){ FILE *h=fopen(f,"re"); char b[700]; int n=0; if(!h){ say("no %s",f); return; } while(fgets(b,sizeof b,h)){ char *p=b; while(*p==' ') p++; if(*p=='#'||!strchr(p,'=')) continue; p[strcspn(p,"\r\n")]=0; char *e=strchr(p,'='); *e=0; setp(p,e+1); n++; } fclose(h); say("%d settings from %s",n,f); }
/* ---- services ---- */
struct svc{ char name[40],line[1200]; int pid,starts,off,oneshot; double at,again; } sv[40]; static int nsv; static int outp[2];
static char *envv[40]; static int nenv;
static struct { char path[120],old[120],val[120]; } wr[20]; static int nwr;
static void wfile(const char *p,const char *v){ int f=open(p,O_WRONLY|O_CLOEXEC); if(f<0||write(f,v,strlen(v))<0) say("write %s: %s",p,strerror(errno)); if(f>=0) close(f); }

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
/* "nice NAME VALUE" in android.conf: threads of the app on screen whose name starts with NAME get this priority (19 = only when nothing else wants to run).
 * For Audible's own logging and statistics, which otherwise take as much processor time as drawing the page. Nothing is switched off. */
static struct { char n[20]; int v; } pr[40]; static int npr;
static void prio_check(void){ static double last; static int seen[512],k; if(!npr||now()-last<2) return; last=now();
    for(int i=0;i<lmk_np;i++){ if(lmk_p[i].adj!=0) continue; char f[64]; snprintf(f,sizeof f,"/proc/%d/task",lmk_p[i].pid); DIR *d=opendir(f); if(!d) continue; struct dirent *e;
        while((e=readdir(d))){ int t=atoi(e->d_name),h=0; if(t<=0) continue; for(int j=0;j<512;j++) if(seen[j]==t) h=1; if(h) continue; char c[20]=""; snprintf(f,sizeof f,"/proc/%d/comm",t); int q=open(f,O_RDONLY|O_CLOEXEC); if(q<0) continue; int n=read(q,c,19); close(q); if(n<=0) continue;
            for(int j=0;j<npr;j++) if(!strncmp(c,pr[j].n,strlen(pr[j].n))){ setpriority(PRIO_PROCESS,t,pr[j].v); seen[k++%512]=t; break; } } closedir(d); } }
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
static void wset(const char *p,const char *v){ int f=open(p,O_RDONLY|O_CLOEXEC),n=f<0?-1:read(f,wr[nwr].old,119); if(f>=0) close(f); if(n>0&&nwr<19){ wr[nwr].old[n]=0; snprintf(wr[nwr].path,120,"%s",p); snprintf(wr[nwr].val,120,"%s",v); nwr++; } wfile(p,v); } /* put back when Android stops */
static int usock(const char *name,int type,int mode,int u,int g,int lis){ struct sockaddr_un a={.sun_family=AF_UNIX}; snprintf(a.sun_path,sizeof a.sun_path,"/dev/socket/%s",name); int s=socket(AF_UNIX,type,0); unlink(a.sun_path); if(s<0||bind(s,(void*)&a,sizeof a)){ say("socket %s: %s",name,strerror(errno)); return -1; } chown(a.sun_path,u,g); chmod(a.sun_path,mode); if(lis) listen(s,8); return s; }
static int frp=-1;   /* the freezer group (see nap) */
/* Touch panel and buttons are opened here once, and a9touch gets the same open files (600 + number of the device). Its claim on them is then also ours: when Android is
 * frozen there is no moment in which a touch can slip through to the reader. */
static int evfd[16],evno[16],nev;
static void start(struct svc *s){
    s->off=0; if(s->pid) return; s->starts++; s->at=now(); s->again=0; pid_t p=fork(); if(p<0){ say("fork: %s",strerror(errno)); return; }
    if(p){ s->pid=p; setpgid(p,p); status(2,"%s: %s",s->starts>1?"Starting again":"Starting",s->name); say("start %s (process %d)",s->name,p); return; }
    if(frp>=0&&write(frp,"0",1)<0) dprintf(outp[1],"nap: not in the freezer group: %s\n",strerror(errno));
    setpgid(0,0); sigset_t n; sigemptyset(&n); sigprocmask(SIG_SETMASK,&n,0); for(int i=1;i<32;i++) signal(i,SIG_DFL);
    /* uid gid groups sockets -- argv ; sockets: name:type:mode:uid:gid,... or - */
    char *w[60]; int c=0; for(char *t=strtok(s->line," ");t&&c<59;t=strtok(0," ")) w[c++]=t; w[c]=0; int uid=atoi(w[0]),gid=atoi(w[1]); gid_t gr[32]; int ng=0;
    if(w[2][0]!='-') for(char *q=w[2];q&&*q;){ gr[ng++]=strtol(q,&q,10); if(*q==',') q++; else break; }
    int z=open("/dev/null",O_RDWR),o=strcmp(s->name,"zygote")?outp[1]:z; dup2(z,0); dup2(o,1); dup2(o,2); if(!strcmp(s->name,"touch")) for(int i=0;i<nev;i++) dup2(evfd[i],600+evno[i]); for(int i=3;i<512;i++) close(i);
    if(w[3][0]!='-'){ char *sp=0; for(char *q=strtok_r(w[3],",",&sp);q;q=strtok_r(0,",",&sp)){ char nm[40],ty[12]; int m,u,g; if(sscanf(q,"%39[^:]:%11[^:]:%o:%d:%d",nm,ty,&m,&u,&g)!=5) continue; int fd=usock(nm,ty[0]=='d'?SOCK_DGRAM:ty[0]=='q'?SOCK_SEQPACKET:SOCK_STREAM,m,u,g,0); char *e; if(asprintf(&e,"ANDROID_SOCKET_%s=%d",nm,fd)<0) _exit(1); envv[nenv++]=e; } }
    envv[nenv]=0; int f=open("/proc/self/oom_score_adj",O_WRONLY|O_CLOEXEC); if(f>=0){ if(write(f,"-100",4)<0){} close(f); }
    f=open("/acct/tasks",O_WRONLY|O_CLOEXEC); if(f>=0){ if(write(f,"0",1)<0){} close(f); }
    if(setgroups(ng,gr)||setgid(gid)) dprintf(2,"groups: %s\n",strerror(errno)); if(uid){ if(setuid(uid)) _exit(122); }
    execve(w[5],w+5,envv); dprintf(2,"cannot start %s: %s\n",w[5],strerror(errno)); _exit(121); }
/* ---- nap: instead of switching Android off, all of it is frozen (the kernel's "freezer" group), and Linux moves its memory to the swap file while Kobo's reader runs.
 * Frozen programs use no processor time and no battery. Waking up takes a few seconds, starting again more than a minute.
 *   in : the round Home button (a9touch tells us with SIGUSR1), `kill -USR1` from outside, or "idleoff" minutes asleep without sound
 *   out: SIGUSR2, from start-android.sh ("Audible" in Kobo's menu)
 * While it naps, /data is frozen too (clean on the disk, so even pulling the battery does no harm). /tmp/a9boot.state says "awake" or "nap". */
static int frs=-1,nap,napok,napask,datafd=-1,andfd=-1,stfd=-1; static double napat,napend;
static void frzopen(void){ mk("oem/.z",0700,0,0); if(mount("cgroup","oem/.z","cgroup",MS_NOSUID|MS_NODEV|MS_NOEXEC,"freezer")){ say("nap: this kernel has no freezer (%s)",strerror(errno)); return; }
    mkdir("oem/.z/a9",0700); frp=open("oem/.z/a9/cgroup.procs",O_RDWR|O_CLOEXEC); frs=open("oem/.z/a9/freezer.state",O_RDWR|O_CLOEXEC); umount2("oem/.z",MNT_DETACH); /* hidden from Android; the open files keep it */
    if(frp<0||frs<0) say("nap: freezer: %s",strerror(errno)); else napok=1; }
static int frz_(const char *v){ char b[24]; for(int i=0;i<100;i++){ if(pwrite(frs,v,strlen(v),0)<0&&!i) say("nap: %s: %s",v,strerror(errno)); int n=pread(frs,b,23,0); if(n>0&&!strncmp(b,v,strlen(v))) return 1; usleep(20000); } return 0; }
static void state(const char *v){ if(stfd>=0&&!ftruncate(stfd,0)&&pwrite(stfd,v,strlen(v),0)<0){} }
static struct svc *find(const char *n){ for(int i=0;i<nsv;i++) if(!strcmp(sv[i].name,n)) return sv+i; return 0; }
static int frz[8],nfrz; static char *shot; static int shotfd=-1; static int fbh=-1; static char shotf[300];
/* Kobo's reader claims the power button and the cover switch for itself (EVIOCGRAB) and would keep that claim while it is paused: the button would be dead in Android,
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
/* pause the Kobo's own apps: one pass over /proc (was: every number up to 99999, once per name) */
static void freeze2(const char *a,const char *b){ int pa[8],pb[8],na=0,nb=0; DIR *d=opendir("/proc"); struct dirent *e; if(!d) return;
    while((e=readdir(d))){ int i=atoi(e->d_name); if(i<2) continue; char p[40],c[64]; snprintf(p,sizeof p,"/proc/%d/comm",i); int f=open(p,O_RDONLY|O_CLOEXEC); if(f<0) continue; int n=read(f,c,63); close(f); if(n<1) continue; c[n-1]=0;
        if(!strcmp(c,a)&&na<8) pa[na++]=i; else if(!strcmp(c,b)&&nb<8) pb[nb++]=i; } closedir(d);
    for(int i=0;i<na&&nfrz<8;i++){ kill(pa[i],SIGSTOP); frz[nfrz++]=pa[i]; say("paused %s (%d)",a,pa[i]); }   /* the watchdog first, as before */
    for(int i=0;i<nb&&nfrz<8;i++){ ungrab(pb[i]); kill(pb[i],SIGSTOP); frz[nfrz++]=pb[i]; say("paused %s (%d)",b,pb[i]); } }
static void savescreen(const char *d){ fbh=open("/dev/fb0",O_RDWR|O_CLOEXEC); if(fbh<0) return; snprintf(shotf,sizeof shotf,"%s/screen.raw",d); shot=mmap(0,1072*1448*4,PROT_READ|PROT_WRITE,MAP_SHARED,fbh,0); int f=open(shotf,O_RDWR|O_CREAT|O_TRUNC|O_CLOEXEC,0644); if(f<0||shot==MAP_FAILED) return; for(int i=0;i<1448;i++) if(write(f,shot+i*4288,4288)<0) break; close(f); shotfd=open(shotf,O_RDWR|O_CLOEXEC); snprintf(shotf,sizeof shotf,"%s/android.raw",d); unlink(shotf); /* until 14 Dec: Audible's picture */ }
static void grabpic(int f){ if(f>=0) for(int i=0;i<1448;i+=8) if(pwrite(f,shot+i*4288,8*4288,i*4288)<0) break; }
static void showpic(int f){ if(f>=0){ uint32_t w=0; if(f==andfd&&pread(f,&w,4,0)==4&&!(w>>24)) memset(shot,255,1072*1448*4); /* nothing drawn yet: see a9screen */ else for(int i=0;i<1448;i+=8) if(pread(f,shot+i*4288,8*4288,i*4288)<0) break; struct hwtcon_update_data u; memset(&u,0,sizeof u); u.update_region.width=1072; u.update_region.height=1448; u.waveform_mode=WAVEFORM_MODE_AUTO; u.update_mode=UPDATE_MODE_FULL; u.update_marker=9999; ioctl(fbh,HWTCON_SEND_UPDATE,&u); } }
static void putback(void){ if(nap) return; showpic(shotfd); for(int i=nfrz-1;i>=0;i--) kill(frz[i],SIGCONT); }
static int touchpid(void){ struct svc *s=find("touch"); return s?s->pid:0; }
static double byeat;
#include "bye.h"
/* Leaving with the Home button, in this order: a9touch tells us at once (SIGUSR2) and the farewell starts (bye.h), while a9touch lets the book pause. Then (SIGUSR1) Android is
 * frozen and the reader, still paused, gets its memory back from the storage, so that it answers the first tap. Taps meanwhile go nowhere: the reader would carry out all of them later. */
static int byepid;  static int screenpid(void){ struct svc *s=find("surfaceflinger"); return s?s->pid:0; }
/* Letting go: only when no finger is on the panel. Otherwise the reader sees half a touch, waits for the other half and is deaf to every tap after it. */
static void hold(int on){ if(!on) for(int t=0;t<100;t++){ int down=0; for(int i=0;i<nev;i++){ unsigned long k[(KEY_MAX+8*sizeof(long))/(8*sizeof(long))]={0}; if(ioctl(evfd[i],EVIOCGKEY(sizeof k),k)>=0&&(k[BTN_TOUCH/(8*sizeof(long))]>>(BTN_TOUCH%(8*sizeof(long)))&1)) down=1; } if(!down) break; usleep(10000); }
    for(int i=0;i<nev;i++) ioctl(evfd[i],EVIOCGRAB,on); }
static int byep=-1,byew;   /* he waits in memory from the start (bye_ready): starting him only at the tap took 0.4 s, because memory is full by then */
static void bye_ready(void){ int p[2]; if(byew||byepid||!napok||!nfrz||!shot||shot==MAP_FAILED||pipe2(p,O_CLOEXEC)) return; int f=fork();
    if(!f){ prctl(PR_SET_PDEATHSIG,SIGKILL); close(p[1]); bye_warm(); mlockall(MCL_CURRENT); setpriority(PRIO_PROCESS,0,-10); if(read(p[0],&byeat,sizeof byeat)==sizeof byeat) bye_play(fbh,(uint32_t*)shot); _exit(0); }
    close(p[0]); if(f>0){ byew=f; byep=p[1]; } else close(p[1]); }
static void bye_start(void){ if(nap||byepid||!byew) return; byeat=now(); if(screenpid()) kill(screenpid(),SIGUSR2); usleep(15000); if(write(byep,&byeat,sizeof byeat)==sizeof byeat) byepid=byew; close(byep); byep=-1; byew=0; }
static void bye_end(void){ if(!byepid) return; kill(byepid,SIGTERM); double t=now(); while(waitpid(byepid,0,WNOHANG)==0){ if(now()-t>8){ kill(byepid,SIGKILL); waitpid(byepid,0,0); break; } usleep(10000); } byepid=0; }
/* The reader's memory that went to the storage: read one byte of every such page, and Linux fetches it. */
static void warm_(int pid,double most,int part,int of){ char f[40],l[400]; long turn=0; double t=now(); long got=0,left=0; snprintf(f,sizeof f,"/proc/%d/maps",pid); FILE *h=fopen(f,"re"); snprintf(f,sizeof f,"/proc/%d/pagemap",pid); int pm=open(f,O_RDONLY|O_CLOEXEC); snprintf(f,sizeof f,"/proc/%d/mem",pid); int mem=open(f,O_RDONLY|O_CLOEXEC);
    if(h&&pm>=0&&mem>=0) while(fgets(l,sizeof l,h)){ unsigned long a,b; char m[8]; if(sscanf(l,"%lx-%lx %7s",&a,&b,m)!=3||m[0]!='r') continue;
        for(;a<b;a+=512*4096UL){ uint64_t e[512]; long k=(b-a)/4096; if(k>512) k=512; if(turn++%of!=part){ if(b-a<512*4096UL) break; continue; } ssize_t n=pread(pm,e,k*8,(off_t)(a/4096)*8); for(long i=0;i<n/8;i++) if(e[i]>>62&1){ char c; if(now()-t>most){ left++; continue; } if(pread(mem,&c,1,(off_t)(a+i*4096))==1) got++; } if(b-a<512*4096UL) break; } }
    if(h) fclose(h); if(pm>=0) close(pm); if(mem>=0) close(mem); if(got+left) say("nap: %ld MB of the reader fetched from the storage in %.2f s, %ld MB left",got/256,now()-t,left/256); }
static void warm(int pid,double most){ if(most<.5) most=.5; int c[4]; for(int i=0;i<4;i++) if(!(c[i]=fork())){ warm_(pid,most,i,4); _exit(0); } for(int i=0;i<4;i++) if(c[i]>0) waitpid(c[i],0,0); }
static int mute(void){ int play=0; char b[300]; FILE *f=fopen("/proc/net/unix","re"); if(f){ while(fgets(b,sizeof b,f)) if(strstr(b," 03 ")&&strstr(b,"@kobo-sound")) play=1; fclose(f); } return !play; }
static void nap_in(void){ double t=now(); napask=0; if(!napok||nap||!nfrz) return; int bye=byepid; hold(1); 
    if(!frz_("FROZEN")){ frz_("THAWED"); bye_end(); hold(0); if(bye){ showpic(andfd); if(screenpid()) kill(screenpid(),SIGWINCH); } say("nap: Android could not be frozen, it stays on"); if(touchpid()) kill(touchpid(),SIGUSR2); return; }
    if(datafd>=0&&ioctl(datafd,FIFREEZE,0)) say("nap: storage: %s",strerror(errno));
    for(int i=nwr-1;i>=0;i--) wfile(wr[i].path,wr[i].old); light(1); state("nap\n"); double z=now();
    if(bye){ warm(frz[nfrz-1],byeat+3.4-now()); bye_end(); say("nap: farewell over %.2f s after the tap",now()-byeat); } hold(0); putback(); nap=1; napat=now(); say("nap: Android sleeps, Kobo's reader is back (%.2f s, frozen after %.2f s, %.2f s since the tap)",now()-t,z-t,bye?now()-byeat:now()-t); }
static void nap_out(void){ double t=now(); if(!nap) return; nfrz=0; freeze2("sickel","nickel"); grabpic(shotfd); showpic(andfd); double p=now();
    for(int i=0;i<nwr;i++) wfile(wr[i].path,wr[i].val); if(datafd>=0&&ioctl(datafd,FITHAW,0)) say("nap: storage: %s",strerror(errno)); frz_("THAWED"); if(screenpid()) kill(screenpid(),SIGWINCH); if(touchpid()) kill(touchpid(),SIGUSR2); nap=0; asleep=0; napend=now(); state("awake\n"); bye_ready();
    say("nap: awake again after %.0f s (picture after %.2f s, running after %.2f s)",now()-napat,p-t,now()-t); }
/* While Android naps, its two image files lie open on the part of the storage that Kobo hands to a computer over USB. The reader lets go of that part first
 * (it unmounts it): then Android must let go too, at once, or the computer and the Kobo would both write there. The next start is a full one. */
static void nap_watch(void){ if(!nap||!nfrz) return; char f[40],b[400]; int on=0; snprintf(f,sizeof f,"/proc/%d/mounts",frz[nfrz-1]); FILE *h=fopen(f,"re"); if(!h) return; while(fgets(b,sizeof b,h)) if(strstr(b," /mnt/onboard ")) on=1; fclose(h); if(!on){ say("nap: the storage is going to a computer: ending Android"); quit=1; } }
static int oldtmp=-1;
static void ctl(const char *c,const char *n){ struct svc *s=find(n); say("asked to %s %s%s",c,n,s?"":" (not used here)"); if(!s) return;
    if(!strcmp(c,"start")) start(s); else if(!strcmp(c,"stop")){ s->off=1; if(s->pid) kill(-s->pid,SIGKILL); } else if(!strcmp(c,"restart")){ if(s->pid) kill(-s->pid,SIGKILL); else start(s); } }
static void req(const char *n,const char *v){ if(!strncmp(n,"ctl.",4)){ ctl(n+4,v); return; } if(!strcmp(n,"sys.powerctl")){ say("Android asked for %s",v); quit=1; return; } if(!strcmp(n,"qemu.gles")){ say("kept qemu.gles=0 (asked for %s): no graphics chip, apps must draw with the CPU",v); return; } if(strncmp(n,"debug.",6)) say("setting %s=%s",n,v); setp(n,v); if(!strcmp(n,"sys.boot_completed")&&*v=='1') step("boot","completed"); }
static int rd(int s,void *b,int n){ int k=0; while(k<n){ int r=recv(s,(char*)b+k,n-k,0); if(r<=0) return 0; k+=r; } return 1; }
static void propconn(int ls){ int s=accept4(ls,0,0,SOCK_CLOEXEC); if(s<0) return; struct timeval tv={2,0}; setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv); uint32_t c,r=0,l; char n[300],v[8200];
    if(rd(s,&c,4)){ if(c==1){ char b[124]; if(rd(s,b,124)){ b[31]=0; b[123]=0; req(b,b+32); } }
      else if(c==0x20001){ if(rd(s,&l,4)&&l<sizeof n&&rd(s,n,l)){ n[l]=0; if(rd(s,&l,4)&&l<sizeof v&&rd(s,v,l)){ v[l]=0; req(n,v); send(s,&r,4,MSG_NOSIGNAL); } } } } close(s); }
static void logs(int s){ static char b[5000]; char o[5300]; int n,i=0; while(i++<200&&(n=recv(s,b,sizeof b-1,MSG_DONTWAIT))>12){ if(b[0]!=0&&b[0]!=3&&b[0]!=4) continue; b[n]=0; const char *tag=b+12,*e=b+n,*m=tag+strnlen(tag,e-tag)+1; if(m>=e) continue; int p=(unsigned char)b[11]; if(p<4) continue; watch(tag,m); int k=snprintf(o,sizeof o,"[%7.2f] %c/%s: %s",now(),"??VDIWEFS"[p>8?0:p],tag,m); if(k>=(int)sizeof o) k=sizeof o-1; if(o[k-1]!='\n') o[k++]='\n'; put(o,k); } }
static int loopdev(const char *file,int ro){ int img=open(file,(ro?O_RDONLY:O_RDWR)|O_CLOEXEC); if(img<0) die(file); int c=open("/dev/loop-control",O_RDWR|O_CLOEXEC),id=ioctl(c,LOOP_CTL_GET_FREE); char lp[32]; snprintf(lp,sizeof lp,"/dev/loop%d",id); int lo=open(lp,(ro?O_RDONLY:O_RDWR)|O_CLOEXEC); if(lo<0||ioctl(lo,LOOP_SET_FD,img)) die(lp); struct loop_info64 li; memset(&li,0,sizeof li); li.lo_flags=LO_FLAGS_AUTOCLEAR|(ro?LO_FLAGS_READ_ONLY:0); if(ioctl(lo,LOOP_SET_STATUS64,&li)) die("loop flags");
    if(ioctl(lo,0x4C08/*LOOP_SET_DIRECT_IO*/,1)) say("%s: no direct reading (%s), so it is kept in memory twice",lp,strerror(errno)); /* else every block is cached as part of the image file and again as Android's file */
    close(img); close(c); return lo<<8|id; }
static void copyf(const char *a,const char *b,int mode){ char t[8192]; int n,i=open(a,O_RDONLY|O_CLOEXEC),o=open(b,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,mode); if(i<0||o<0){ say("copy %s: %s",a,strerror(errno)); return; } while((n=read(i,t,sizeof t))>0) if(write(o,t,n)!=n) break; fchmod(o,mode); close(i); close(o); }
/* a9boot squeeze MB : leave this much memory free: asks for it, so that Linux moves what nobody uses (a paused reader, a napping Android) to the swap file, and gives it back */
static int squeeze(long mb){ wfile("/proc/self/oom_score_adj","1000"); char m[2048]; int h=open("/proc/meminfo",O_RDONLY); int r=h<0?0:read(h,m,sizeof m-1); m[r>0?r:0]=0; if(lmk_kb(m,"MemFree:")>=mb<<10) return 0; long n=mb<<20; char *p=mmap(0,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); if(p==MAP_FAILED) return 1; for(long i=0;i<n;i+=4096) p[i]=1; return 0; }
int main(int c,char **v){
    if(c==3&&!strcmp(v[1],"squeeze")) return squeeze(atol(v[2])); if(c!=2) return 2; if(fork()) _exit(0); clock_gettime(CLOCK_MONOTONIC,&t0); for(int i=3;i<1024;i++) close(i); setsid(); umask(0);
    lg=open("/tmp/a9boot.log",O_WRONLY|O_CREAT|O_TRUNC|O_APPEND|O_CLOEXEC,0644); int z=open("/dev/null",O_RDWR); dup2(z,0); dup2(z,1); dup2(z,2);
    /* Linux moves the clock by the time zone the first time a program tells it the zone without a time ("the clock chip must run on local time"). Android does
     * exactly that: 8 hours into the future for Vancouver, until the internet time arrives. Audible's tracker (Kochava) stored such a future time and then
     * repeated one job without a pause until the real clock had caught up: 60% of the Kobo's processor, for hours. Setting both together once prevents it.
     * Raw call: musl's settimeofday leaves the time zone out. */
    { struct timeval tv; gettimeofday(&tv,0); int32_t t[2]={(int32_t)tv.tv_sec,(int32_t)tv.tv_usec},tz[2]={0,0}; syscall(79,t,tz); }
    { FILE *f=fopen("/tmp/a9boot.pid","we"); if(f){ fprintf(f,"%d\n",getpid()); fclose(f); } }
    char dirp[200],p[400]; if(!realpath(v[1],dirp)) die("folder"); prctl(PR_SET_CHILD_SUBREAPER,1); oldtmp=open("/tmp",O_PATH|O_DIRECTORY|O_CLOEXEC);
    stfd=openat(oldtmp,"a9boot.state",O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0644); freeze2("sickel","nickel"); savescreen(dirp);
    if(unshare(CLONE_NEWNS)||mount(0,"/",0,MS_REC|MS_PRIVATE,0)) die("private space");
    mk(ROOT,0755,0,0); if(mount("a9",ROOT,"tmpfs",0,"size=64m,mode=755")) die("RAM disk"); if(chdir(ROOT)) die("chdir");
    const char *d[]={"system","vendor","vendor/etc","vendor/etc/vintf","vendor/lib","vendor/lib/hw","vendor/lib/egl","vendor/overlay","vendor/bin","vendor/bin/hw","data","cache","dev","dev/socket","dev/pts","dev/input","dev/block","dev/cpuset","dev/cpuset/foreground","dev/stune","dev/memcg","proc","sys","acct","config","mnt","storage","sbin","oem","odm","dev/graphics",0}; for(int i=0;d[i];i++) mk(d[i],0755,0,0);
    if(symlink("/system/etc","etc")||symlink("/system/product","product")||symlink("/system/bin","bin")){} 
    const char *k[]={"null","zero","full","random","urandom","tty","ptmx","ashmem","binder","hwbinder","vndbinder","fuse","uhid","uinput","xt_qtaguid","alarm","kmsg","fb0",0};
    for(int i=0;k[i];i++){ struct stat s; snprintf(p,sizeof p,"/dev/%s",k[i]); if(stat(p,&s)){ say("note: no %s",p); continue; } char o[60]; snprintf(o,sizeof o,"dev/%s%s",strcmp(k[i],"fb0")?"":"graphics/",k[i]); if(mknod(o,S_IFCHR|0666,s.st_rdev)) say("mknod %s: %s",o,strerror(errno)); chmod(o,0666); }
    for(int i=0;i<16;i++){ struct stat s; snprintf(p,sizeof p,"/dev/input/event%d",i); if(stat(p,&s)) continue; char o[40]; snprintf(o,sizeof o,"dev/input/event%d",i); if(mknod(o,S_IFCHR|0660,s.st_rdev)) say("mknod %s: %s",o,strerror(errno)); chown(o,0,1004); chmod(o,0660); int ef=nev<16?open(p,O_RDONLY|O_NONBLOCK|O_CLOEXEC):-1; if(ef>=0){ evno[nev]=i; evfd[nev++]=ef; } /* see hold() */ } /* touch and keys for Android */
    if(mount("proc","proc","proc",0,0)||mount("sysfs","sys","sysfs",0,0)) die("proc"); if(mount("devpts","dev/pts","devpts",0,"mode=620,gid=5")) say("devpts: %s",strerror(errno));
    if(mount("cgroup","acct","cgroup",0,"cpuacct")) say("cpuacct: %s",strerror(errno));
    /* configfs: PackageManager tells the kernel here which app owns which folder on /sdcard; without it every app folder belongs to root */
    mk("config",0755,0,0); if(mount("configfs","config","configfs",MS_NOSUID|MS_NODEV|MS_NOEXEC,0)) say("configfs: %s",strerror(errno)); else { chown("config/sdcardfs",1000,1027); chmod("config/sdcardfs",0770); }
    snprintf(p,sizeof p,"%s/system9.img",dirp); int l=loopdev(p,1); char lp[32]; snprintf(lp,sizeof lp,"/dev/loop%d",l&255); if(mount(lp,"system","ext4",MS_RDONLY|MS_NOATIME,"noload")) die("mount system"); close(l>>8);
    snprintf(p,sizeof p,"%s/data9.img",dirp); l=loopdev(p,0); snprintf(lp,sizeof lp,"/dev/loop%d",l&255); if(mount(lp,"data","ext4",MS_NOATIME|MS_NOSUID|MS_NODEV,0)) die("mount data"); close(l>>8); mk("data",0771,1000,1000);
    andfd=open("dev/.a9pic",O_RDWR|O_CREAT|O_CLOEXEC,0600); if(andfd>=0&&(ftruncate(andfd,1072*1448*4)||fchown(andfd,1000,1000))) say("picture: %s",strerror(errno)); /* what a9screen has on the screen: shown again after a nap */
    datafd=open("data",O_RDONLY|O_DIRECTORY|O_CLOEXEC); frzopen(); idlenap=napok&&nfrz>0;
    mount("tmpfs","mnt","tmpfs",MS_NOSUID|MS_NODEV,"mode=755,gid=1000,size=1m"); mount("tmpfs","storage","tmpfs",MS_NOSUID|MS_NODEV,"mode=755,size=1m");
    { int f=open("dev/__properties__",O_RDWR|O_CREAT|O_EXCL|O_CLOEXEC,0444); if(f<0||ftruncate(f,PA)) die("settings store"); pa=mmap(0,PA,PROT_READ|PROT_WRITE,MAP_SHARED,f,0); if(pa==MAP_FAILED) die("mmap"); pa->magic=0x504f5250; pa->version=0xfc6ed0ab; pa->used=sizeof(struct bt); close(f); }
    snprintf(p,sizeof p,"%s/android.conf",dirp); FILE *h=fopen(p,"re"); if(!h) die("android.conf"); char b[1500]; say("Android folders ready"); stf=open("dev/a9status",O_WRONLY|O_CREAT|O_TRUNC|O_APPEND|O_CLOEXEC,0644);
    while(fgets(b,sizeof b,h)){ b[strcspn(b,"\r\n")]=0; char a1[300],a2[300]; int m,u,g,n=0;
        if(b[0]=='#'||!b[0]) continue; if(sscanf(b,"prop %299s %n",a1,&n)==1) setp(a1,n?b+n:"");
        else if(sscanf(b,"dir %o %d %d %299s",&m,&u,&g,a1)==4) mk(a1+1,m,u,g);
        else if(sscanf(b,"link %299s %299s",a1,a2)==2){ unlink(a2+1); if(symlink(a1,a2+1)&&errno!=EEXIST) say("link %s: %s",a2,strerror(errno)); }
        else if(sscanf(b,"copy %o %299s %299s",&m,a1,a2)==3){ char s[600]; snprintf(s,sizeof s,"%s/%s",dirp,a1); copyf(s,a2+1,m); }
        else if(sscanf(b,"bind %299s %299s",a1,a2)==2){ char s[600]; if(a1[0]=='/') snprintf(s,sizeof s,"%s",a1+1); else snprintf(s,sizeof s,"%s/%s",dirp,a1); if(mount(s,a2+1,0,MS_BIND,0)) say("bind %s: %s",a2,strerror(errno)); }
        else if(sscanf(b,"write %299s %299[^\n]",a1,a2)==2) wset(a1,a2);
        else if(sscanf(b,"light %99s",a1)==1){ if(nli<4&&(li_[nli].f=open(a1,O_RDWR|O_CLOEXEC))>=0) nli++; /* opened here, before Android gets its own root */ }
        else if(sscanf(b,"idleoff %299s",a1)==1) idlemin=atoi(a1);
        else if(sscanf(b,"late %299s",a1)==1) late(a1);
        else if(sscanf(b,"nice %299s %299s",a1,a2)==2){ if(npr<40){ snprintf(pr[npr].n,sizeof pr[0].n,"%.15s",a1); pr[npr++].v=atoi(a2); } }
        else if(sscanf(b,"keep %299s %n",a1,&n)==1){ /* show only these folders of a directory */
            char hid[60]; static int hk; snprintf(hid,sizeof hid,"oem/h%d",hk++); mk(hid,0700,0,0); if(mount(a1+1,hid,0,MS_BIND,0)||mount("tmpfs",a1+1,"tmpfs",0,"mode=755,size=256k")){ say("keep %s: %s",a1,strerror(errno)); continue; }
            int kn=0; for(char *q=strtok(b+n," ");q;q=strtok(0," ")){ char f[400],g2[400]; snprintf(f,sizeof f,"%s/%s",hid,q); snprintf(g2,sizeof g2,"%s/%s",a1+1,q); mk(g2,0755,0,0); if(mount(f,g2,0,MS_BIND,0)) say("keep %s: %s",g2,strerror(errno)); else kn++; } say("%s: %d apps kept",a1,kn); }
        else if(sscanf(b,"load %299s",a1)==1) loadprops(a1+1);
        else if(!strncmp(b,"env ",4)) envv[nenv++]=strdup(b+4);
        else if(sscanf(b,"svc %39s %n",a1,&n)==1||sscanf(b,"once %39s %n",a1,&n)==1||sscanf(b,"off %39s %n",a1,&n)==1){ struct svc *s=sv+nsv++; strcpy(s->name,a1); snprintf(s->line,sizeof s->line,"%s",b+n); s->oneshot=b[0]=='o'&&b[1]=='n'; s->off=b[0]=='o'&&b[1]=='f'; }
        else say("config? %s",b); }
    { struct rlimit r={40,40}; if(setrlimit(RLIMIT_NICE,&r)) say("nice limit: %s",strerror(errno)); } /* as Android's own init: lets apps raise thread priority */
    fclose(h); if(chdir(ROOT)||mount(".","/",0,MS_MOVE,0)||chroot(".")||chdir("/")) die("own root");
    if(mount(0,"/",0,MS_REC|MS_SHARED,0)) say("share mounts: %s",strerror(errno)); /* as Android's init: storage that vold mounts must reach the apps */
    if(mount("/mnt/runtime/default","/storage",0,MS_BIND|MS_REC,0)||mount(0,"/storage",0,MS_REC|MS_SLAVE,0)) say("storage view: %s",strerror(errno)); /* and the same view of it for vold and the other services */
    int ps=usock("property_service",SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0666,0,0,1),ld=usock("logdw",SOCK_DGRAM|SOCK_CLOEXEC,0666,0,0,0); int big=1<<20; setsockopt(ld,SOL_SOCKET,SO_RCVBUFFORCE,&big,sizeof big); setp("ro.property_service.version","2"); { int u=open("/dev/a9up",O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0644); if(u>=0){ fchown(u,1000,1000); close(u); } } /* a9screen writes here when the first app shows */ int lk=usock("lmkd",SOCK_SEQPACKET|SOCK_CLOEXEC|SOCK_NONBLOCK,0660,1000,1000,1),lc=-1; /* Android sends app priorities here; this kernel has no memory-pressure events, so they are only read */
    if(pipe2(outp,O_CLOEXEC)) die("pipe"); fcntl(outp[0],F_SETFL,O_NONBLOCK); sigset_t ss; sigemptyset(&ss); sigaddset(&ss,SIGCHLD); sigaddset(&ss,SIGTERM); sigaddset(&ss,SIGINT); sigaddset(&ss,SIGUSR1); sigaddset(&ss,SIGUSR2); sigprocmask(SIG_SETMASK,&ss,0); signal(SIGPIPE,SIG_IGN); int sf=signalfd(-1,&ss,SFD_CLOEXEC|SFD_NONBLOCK);
    for(int i=0;i<nsv;i++) if(!sv[i].off){ start(sv+i); if(sv[i].oneshot){ for(int t=0;t<600;t++){ int st; if(waitpid(sv[i].pid,&st,WNOHANG)==sv[i].pid){ say("%s finished (%d)",sv[i].name,WIFEXITED(st)?WEXITSTATUS(st):-WTERMSIG(st)); sv[i].pid=0; sv[i].off=1; break; } struct pollfd q={ps,POLLIN,0}; if(poll(&q,1,50)>0) propconn(ps); logs(ld); } } }
    bye_ready();
    while(!quit){ struct pollfd q[6]={{ps,POLLIN,0},{ld,POLLIN,0},{outp[0],POLLIN,0},{sf,POLLIN,0},{lk,POLLIN,0},{lc,POLLIN,0}}; poll(q,6,500); if(q[4].revents){ int a=accept4(lk,0,0,SOCK_CLOEXEC|SOCK_NONBLOCK); if(a>=0){ if(lc>=0) close(lc); lc=a; } } else if(q[5].revents){ char j[256]; int r; while((r=recv(lc,j,sizeof j,0))>0) lmk_cmd(lc,(unsigned char *)j,r); if(r==0){ close(lc); lc=-1; } } char t[4096]; int n;
        if(q[1].revents) logs(ld); if(q[0].revents) propconn(ps); while((n=read(outp[0],t,sizeof t))>0){ put("   out ",7); put(t,n); if(t[n-1]!='\n') put("\n",1); }
        struct signalfd_siginfo si; int bye=0,in=0; while(read(sf,&si,sizeof si)==sizeof si) { if(si.ssi_signo==SIGUSR1){ if((int)si.ssi_pid==touchpid()) in=1; else if(touchpid()&&!nap){ napask=1; kill(touchpid(),SIGUSR1); } } else if(si.ssi_signo==SIGUSR2){ if((int)si.ssi_pid==touchpid()) bye=1; else nap_out(); } else if(si.ssi_signo!=SIGCHLD) quit=1; }
        if(bye) bye_start(); if(in) nap_in();   /* in this order: Linux hands over the lower number (USR1) first when both are waiting */   /* asked from outside: a9touch must let go of the screen and the buttons first, and then tells us */
        int st,w; struct rusage ru; while((w=wait4(-1,&st,WNOHANG,&ru))>0){ if(w==byew){ byew=0; close(byep); byep=-1; } for(int i=0;i<nsv;i++) if(sv[i].pid==w){ struct svc *s=sv+i; kill(-w,SIGKILL); s->pid=0; say("%s ended: %s %d after %.1f s, %ld MB at most",s->name,WIFEXITED(st)?"code":"signal",WIFEXITED(st)?WEXITSTATUS(st):WTERMSIG(st),now()-s->at,ru.ru_maxrss/1024); if(!s->off&&s->starts<6) s->again=now()+(s->starts<2?1:4); else if(!s->off) say("%s keeps failing, giving up",s->name); } }
        for(int i=0;i<nsv;i++) if(sv[i].again&&now()>sv[i].again) start(sv+i); if(nap){ nap_watch(); continue; } if(byepid&&now()-byeat>9){ say("nap: it was announced but never came"); bye_end(); showpic(andfd); if(screenpid()) kill(screenpid(),SIGWINCH); } lmk_check(); prio_check(); idle_check(); if(idlenap==2&&touchpid()){ idlenap=1; kill(touchpid(),SIGUSR1); } }
    if(nap){ nap=0; if(datafd>=0) ioctl(datafd,FITHAW,0); for(int i=0;i<nsv;i++) if(sv[i].pid) kill(-sv[i].pid,SIGKILL); frz_("THAWED"); nfrz=0; shotfd=-1; } /* it ends without waking up; the reader is already there */
    if(datafd>=0) close(datafd);
    state("off\n"); say("stopping Android"); light(1); for(int i=0;i<nsv;i++) sv[i].off=1;
    if(frp>=0) for(int r=0;r<60;r++){ char l[4096]; int n=pread(frp,l,sizeof l-1,0); if(n<=0) break; l[n]=0; for(char *q=l;*q;){ int k=strtol(q,&q,10); if(k>1) kill(k,SIGKILL); while(*q&&(*q<'0'||*q>'9')) q++; } while(waitpid(-1,0,WNOHANG)>0){} usleep(50000); } /* the freezer group knows every one of them */
    else for(int r=0;r<40;r++){ /* everything we started, directly or not, is our descendant */
        char cf[64]; int any=0; FILE *f; snprintf(cf,sizeof cf,"/proc/%d/task/%d/children",getpid(),getpid()); f=fopen(cf,"re"); int q; if(f){ while(fscanf(f,"%d",&q)==1){ any=1; kill(-q,SIGKILL); kill(q,SIGKILL); } fclose(f); } else for(int i=0;i<nsv;i++) if(sv[i].pid){ any=1; kill(-sv[i].pid,SIGKILL); }
        while(waitpid(-1,0,WNOHANG)>0){} if(!any) break; usleep(100000); }
    while(nwr--) wfile(wr[nwr].path,wr[nwr].old);
    sync(); umount2("/data",0)&&umount2("/data",MNT_DETACH); sync(); if(!nap) hold(0); putback(); say("stopped"); unlinkat(oldtmp,"a9boot.pid",0); return 0; }
