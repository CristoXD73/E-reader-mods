/* a9hello DIR : run one tiny program with Android 9's app engine, then clean up.
 * Everything is mounted in a private mount namespace on top of a small RAM disk,
 * so when this program ends (or is killed) the kernel removes every trace.
 * DIR holds system9.img (opened read-only), hello.dex and receives "hello-report". */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/loop.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#define ROOT "/tmp/a9root"
#define LIMIT 90
static int rep=-1, budget=200000; static struct timespec t0;
static int shim;   /* simulator only: DIR/shim.so exists */
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (t.tv_sec-t0.tv_sec)+(t.tv_nsec-t0.tv_nsec)/1e9; }
static void put(const char *b,int n){ if(rep>=0&&budget>0&&n>0){ if(n>budget) n=budget; budget-=n; if(write(rep,b,n)<0){} } }
static void say(const char *f,...){ char b[700]; int n=snprintf(b,sizeof b,"[%6.2f] ",now()); va_list a; va_start(a,f); int k=vsnprintf(b+n,sizeof b-n-1,f,a); va_end(a); n+=k; if(n>(int)sizeof b-2) n=sizeof b-2; b[n++]='\n'; put(b,n); fsync(rep); }
static void die(const char *what){ say("FAILED at: %s (%s)",what,strerror(errno)); say("RESULT: FAIL"); _exit(1); }
static void mem(const char *when){ char b[4096]; int f=open("/proc/meminfo",O_RDONLY|O_CLOEXEC); if(f<0) return; int n=read(f,b,sizeof b-1); close(f); if(n<0) return; b[n]=0; char *p=strstr(b,"MemAvailable:"); long kb=p?atol(p+13):0; say("memory free %s: %ld MB",when,kb/1024); }
static void dir(const char *p){ if(mkdir(p,0755)&&errno!=EEXIST) die(p); }
static void node(const char *name){ struct stat s; char a[64],b[96]; snprintf(a,sizeof a,"/dev/%s",name); snprintf(b,sizeof b,ROOT "/dev/%s",name); if(stat(a,&s)){ say("note: no %s",a); return; } if(mknod(b,S_IFCHR|0666,s.st_rdev)) die(b); chmod(b,0666); }
static void copy(const char *a,const char *b){ char t[8192]; int n,i=open(a,O_RDONLY|O_CLOEXEC),o=open(b,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0644); if(i<0||o<0) die(a); while((n=read(i,t,sizeof t))>0) if(write(o,t,n)!=n) die(b); close(i); close(o); }
static int logsock(void){ struct sockaddr_un a={.sun_family=AF_UNIX}; strcpy(a.sun_path,ROOT "/dev/socket/logdw"); int s=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0); if(s<0||bind(s,(void*)&a,sizeof a)){ say("note: no log socket (%s)",strerror(errno)); return -1; } chmod(a.sun_path,0666); return s; }
static void drain_log(int s){ char b[5000],o[5200]; int n; while((n=recv(s,b,sizeof b-1,0))>12){ b[n]=0; const char *tag=b+12,*end=b+n; const char *msg=tag+strnlen(tag,end-tag)+1; if(msg>=end) continue; int p=(unsigned char)b[11]; if(p<4) continue; int k=snprintf(o,sizeof o,"   log %c/%s: %s\n","??VDIWEFS"[p>8?0:p],tag,msg); put(o,k<(int)sizeof o?k:(int)sizeof o-1); } }
/* True when the Kobo's own system no longer has its storage mounted (USB connected). */
static int storage_gone(void){ char b[8192]; int f=open("/proc/1/mounts",O_RDONLY|O_CLOEXEC); if(f<0) return 0; int n=0,k; while(n<(int)sizeof b-1&&(k=read(f,b+n,sizeof b-1-n))>0) n+=k; close(f); if(n<=0) return 0; b[n]=0; return strstr(b," /mnt/onboard ")==0; }
/* Run one command inside the Android folder; returns its exit code or -signal. */
static int run(const char *title,char *const argv[],int ls){
    char *env[]={"PATH=/system/bin","ANDROID_ROOT=/system","ANDROID_DATA=/data","ANDROID_STORAGE=/storage","LD_LIBRARY_PATH=/system/lib",
      "BOOTCLASSPATH=" BCP,"TMPDIR=/data","HOME=/data",shim?"LD_PRELOAD=/data/shim.so":0,0};
    int pp[2]; if(pipe2(pp,O_CLOEXEC)) die("pipe"); say("START %s",title);
    pid_t p=fork(); if(p<0) die("fork");
    if(p==0){
        setpgid(0,0); prctl(PR_SET_PDEATHSIG,SIGKILL); signal(SIGTERM,SIG_DFL); signal(SIGPIPE,SIG_DFL); signal(SIGHUP,SIG_DFL); struct rlimit c={0,0}; setrlimit(RLIMIT_CORE,&c);
        int f=open("/proc/self/oom_score_adj",O_WRONLY|O_CLOEXEC); if(f>=0){ if(write(f,"1000",4)<0){} close(f); }
        if(nice(5)<0){}
        if(chroot(ROOT)||chdir("/")) _exit(120);
        int z=open("/dev/null",O_RDONLY); if(z>=0) dup2(z,0); dup2(pp[1],1); dup2(pp[1],2);
        for(int i=3;i<256;i++) close(i);
        execve(argv[0],argv,env); dprintf(2,"cannot start %s: %s\n",argv[0],strerror(errno)); _exit(121);
    }
    setpgid(p,p); close(pp[1]); fcntl(pp[0],F_SETFL,O_NONBLOCK); double until=now()+LIMIT; int st=0,done=0,late=0; struct rusage ru; memset(&ru,0,sizeof ru); char b[4096];
    while(!done){
        struct pollfd q[2]={{pp[0],POLLIN,0},{ls,POLLIN,0}}; poll(q,2,200); int n;
        if(wait4(p,&st,WNOHANG,&ru)==p) done=1;
        while((n=read(pp[0],b,sizeof b))>0){ put("   out ",7); put(b,n); if(b[n-1]!='\n') put("\n",1); }
        if(ls>=0) drain_log(ls);
        if(!done&&storage_gone()){ budget=0; kill(-p,SIGKILL); _exit(3); }
        if(!done&&!late&&now()>until){ late=1; say("time limit reached, stopping it"); kill(-p,SIGKILL); }
    }
    kill(-p,SIGKILL); close(pp[0]);
    int r=WIFEXITED(st)?WEXITSTATUS(st):-WTERMSIG(st);
    say("END %s: %s %d, used %ld MB at most",title,r<0?"killed by signal":"exit code",r<0?-r:r,ru.ru_maxrss/1024); return r;
}
int main(int c,char **v){
    if(c!=2) return 2;
    if(fork()) _exit(0);
    clock_gettime(CLOCK_MONOTONIC,&t0); for(int i=3;i<1024;i++) close(i); setsid(); if(chdir("/")) return 1;
    sigset_t none; sigemptyset(&none); sigprocmask(SIG_SETMASK,&none,0); signal(SIGHUP,SIG_IGN); signal(SIGPIPE,SIG_IGN); signal(SIGCHLD,SIG_DFL);
    int n=open("/dev/null",O_RDWR); if(n>=0){ dup2(n,0); dup2(n,1); dup2(n,2); if(n>2) close(n); }
    int lk=open("/tmp/a9hello.lock",O_RDWR|O_CREAT|O_CLOEXEC,0644); if(lk<0||flock(lk,LOCK_EX|LOCK_NB)) return 0;
    char path[300]; snprintf(path,sizeof path,"%s/hello-report",v[1]); rep=open(path,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0644); if(rep<0) return 1;
    say("a9hello 1"); mem("before"); if(storage_gone()) _exit(3);
    if(unshare(CLONE_NEWNS)) die("private space"); if(mount(0,"/",0,MS_REC|MS_PRIVATE,0)) die("make private");
    dir(ROOT); if(mount("a9",ROOT,"tmpfs",MS_NOSUID,"size=16m,mode=755")) die("RAM disk");
    const char *d[]={"system","vendor","data","data/dalvik-cache","data/dalvik-cache/arm","dev","dev/socket","proc","sys","storage",0}; for(int i=0;d[i];i++){ snprintf(path,sizeof path,ROOT "/%s",d[i]); dir(path); }
    snprintf(path,sizeof path,"%s/hello.dex",v[1]); copy(path,ROOT "/data/hello.dex");
    snprintf(path,sizeof path,"%s/shim.so",v[1]); if(!access(path,R_OK)){ copy(path,ROOT "/data/shim.so"); shim=1; say("note: simulator memory stand-in in use"); }
    const char *k[]={"null","zero","full","random","urandom","tty","ashmem",0}; for(int i=0;k[i];i++) node(k[i]);
    if(mount("proc",ROOT "/proc","proc",MS_NOSUID|MS_NODEV|MS_NOEXEC,0)) die("proc");
    snprintf(path,sizeof path,"%s/system9.img",v[1]); int img=open(path,O_RDONLY|O_CLOEXEC); if(img<0) die("open system9.img");
    int ctl=open("/dev/loop-control",O_RDWR|O_CLOEXEC); if(ctl<0) die("loop-control"); int id=ioctl(ctl,LOOP_CTL_GET_FREE); if(id<0) die("free loop");
    char lp[32]; snprintf(lp,sizeof lp,"/dev/loop%d",id); int lo=open(lp,O_RDONLY|O_CLOEXEC); if(lo<0) die(lp); if(ioctl(lo,LOOP_SET_FD,img)) die("attach image");
    struct loop_info64 li; memset(&li,0,sizeof li); li.lo_flags=LO_FLAGS_AUTOCLEAR|LO_FLAGS_READ_ONLY; if(ioctl(lo,LOOP_SET_STATUS64,&li)){ int e=errno; ioctl(lo,LOOP_CLR_FD,0); errno=e; die("loop flags"); }
    if(mount(lp,ROOT "/system","ext4",MS_RDONLY|MS_NOATIME|MS_NODEV|MS_NOSUID,"noload")) die("mount Android image"); close(lo); close(img); close(ctl); say("Android image mounted read-only on %s",lp);
    int ls=logsock();
    char *a1[]={"/system/bin/toybox","uname","-a",0}; int r1=run("basic program",a1,ls);
    int r2=-999; if(r1==0){ char *a2[]={"/system/bin/dalvikvm32","-Xnorelocate","-Xnodex2oat","-Xusejit:false","-Xms4m","-Xmx48m","-cp","/data/hello.dex","Hello",0}; r2=run("app engine hello",a2,ls); }
    mem("after"); say("RESULT: %s",r1?"FAIL (basic program)":r2?"FAIL (app engine)":"PASS"); return 0;
}
