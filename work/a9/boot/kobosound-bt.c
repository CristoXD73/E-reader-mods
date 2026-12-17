/* kobosound-bt: for the real Kobo. Takes the sound Android's driver (audio.primary.default.so) produces and gives it to Kobo's own Bluetooth
 * sound driver, /usr/lib/libaudio.a2dp.default.so, the same way Kobo's audiobook player does (libgstmtkbtmwrpc.so, read 2026-12-14):
 *     adev_open(0,"audio_hw_if",&dev); dev->open_output_stream(dev,0,0,0,0,&out); dev->set_parameters(dev,"A2dpSuspended=false"); out->write(...)
 * Runs outside Android (it needs Kobo's glibc), started before a9boot. The headphones must already be connected by Kobo's Bluetooth service.
 * Sound format: 48 kHz, stereo, 16-bit, which is what that driver takes. Without headphones the sound is dropped in real time, so the app keeps going.
 *   kobosound-bt [DRIVER.so]        kobosound-bt --check : only open and close the driver, say what happened */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <signal.h>
#include <dlfcn.h>
#include <pthread.h>
#include <sched.h>
#include <sys/socket.h>
#include <sys/un.h>
typedef void *P; static FILE *lg; static P dev,out; static int (*aopen)(P,const char*,P*);
#define AT(o,off) (*(P*)((char*)(o)+(off)))      /* Android 8 sound driver tables; offsets checked in the driver itself */
static long long now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000000000LL+t.tv_nsec; }
static void nap(long long ns){ if(ns<=0) return; struct timespec t={ns/1000000000,ns%1000000000}; nanosleep(&t,0); }
static void param(const char*s){ ((int(*)(P,const char*))AT(dev,0x60))(dev,s); }
static int btopen(void){ if(!dev&&aopen(0,"audio_hw_if",&dev)<0){ dev=0; return -1; } if(out) return 0;
    if(((int(*)(P,int,unsigned,unsigned,P,P*,const char*))AT(dev,0x6c))(dev,0,0,0,0,&out,0)<0||!out){ out=0; return -1; } param("A2dpSuspended=false"); return 0; }
static void btclose(void){ if(!dev) return; param("A2dpSuspended=true"); if(out) ((void(*)(P,P))AT(dev,0x70))(dev,out); out=0; ((int(*)(P))AT(dev,0x3c))(dev); dev=0; }
int main(int c,char**v){ signal(SIGPIPE,SIG_IGN); lg=fdopen(fcntl(2,F_DUPFD_CLOEXEC,3),"w"); setvbuf(lg,0,_IOLBF,0); int check=c>1&&!strcmp(v[1],"--check"); const char*so=c>1&&!check?v[1]:"/usr/lib/libaudio.a2dp.default.so";
    if(!check){ int z=open("/dev/null",O_WRONLY); dup2(z,1); }      /* the driver prints every step */
    { pthread_mutexattr_t x; pthread_mutexattr_init(&x); pthread_mutexattr_settype(&x,PTHREAD_MUTEX_RECURSIVE); }   /* keeps libpthread loaded for the driver */
    P h=dlopen(so,RTLD_NOW); if(!h||!(aopen=(int(*)(P,const char*,P*))dlsym(h,"adev_open"))){ fprintf(lg,"kobosound-bt: %s\n",dlerror()); return 1; }
    if(check){ int r=btopen(); fprintf(lg,"kobosound-bt: driver %s\n",r?"did not open":"opened, stream ready"); if(!r) fprintf(lg,"kobosound-bt: %u Hz, buffer %u bytes, delay %u ms\n",((unsigned(*)(P))AT(out,0))(out),((unsigned(*)(P))AT(out,8))(out),((unsigned(*)(P))AT(out,0x38))(out)); btclose(); return r!=0; }
    int l=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0); struct sockaddr_un a={.sun_family=AF_UNIX}; memcpy(a.sun_path+1,"kobo-sound",10);
    if(bind(l,(void*)&a,13)||listen(l,2)){ fprintf(lg,"kobosound-bt: %s\n",strerror(errno)); return 1; } fprintf(lg,"kobosound-bt: ready\n");
    { struct sched_param sp={5}; sched_setscheduler(0,SCHED_FIFO,&sp); }   /* a moment of work every 20 ms, but always on time */
    static char b[16384]; for(;;){ int s=accept(l,0,0); if(s<0){ nap(200000000LL); continue; } fcntl(s,F_SETFD,FD_CLOEXEC); /* not accept4: in Kobo's C library it always fails */ int z=16384; setsockopt(s,SOL_SOCKET,SO_RCVBUF,&z,4);
        int have=0,ok=btopen()==0,said=-1; long long next=now(),retry=0,total=0;
        for(;;){ int n=read(s,b+have,sizeof b-have); if(n<=0) break; have+=n; int k=have&~3; if(!k) continue; total+=k; next+=k*1000000000LL/192000; int r=-1;
            if(ok||now()>retry){ ok=btopen()==0; if(ok){ r=((int(*)(P,const void*,size_t))AT(out,0x40))(out,b,k); ok=r>0; } if(!ok) retry=now()+2000000000LL; }
            if(ok!=said){ said=ok; fprintf(lg,"kobosound-bt: %s\n",ok?"playing":"no headphones, dropping the sound"); }
            if(!ok) nap(next-now()); if(!ok&&now()-next>500000000LL) next=now(); if(ok) next=now();    /* the driver waits by itself while it plays */
            memmove(b,b+k,have-k); have-=k; }
        close(s); btclose(); fprintf(lg,"kobosound-bt: stopped after %.1f s of sound\n",total/192000.0); } }
