/* kobosound-bt: for the real Kobo. Takes the sound Android's driver (audio.primary.default.so) produces and gives it to Kobo's own Bluetooth
 * sound driver, /usr/lib/libaudio.a2dp.default.so, the same way Kobo's audiobook player does (libgstmtkbtmwrpc.so, read 2026-12-14):
 *     adev_open(0,"audio_hw_if",&dev); dev->open_output_stream(dev,0,0,0,0,&out); dev->set_parameters(dev,"A2dpSuspended=false"); out->write(...)
 * Runs outside Android (it needs Kobo's glibc), started before a9boot. The headphones must already be connected by Kobo's Bluetooth service.
 * Sound format: 48 kHz, stereo, 16-bit, which is what that driver takes. Without headphones the sound is dropped in real time, so the app keeps going.
 * USB headphones come first when they are there (as on a phone): a USB-C to 3.5 mm adapter with its own sound chip, or USB-C earphones, in the
 * USB-C port once that is a host (work/ks/usb/a9usb.c, usbaudio.sh). The kernel's USB sound driver makes them a sound card; this plays to it directly.
 *   kobosound-bt [DRIVER.so]        kobosound-bt --check : only open and close the driver, say what happened
 *   kobosound-bt --tone : three short notes on the USB headphones, to try them */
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
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sound/asound.h>
#include <math.h>
typedef void *P; static FILE *lg; static P dev,out; static int (*aopen)(P,const char*,P*);
#define AT(o,off) (*(P*)((char*)(o)+(off)))      /* Android 8 sound driver tables; offsets checked in the driver itself */
static long long now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000000000LL+t.tv_nsec; }
static void nap(long long ns){ if(ns<=0) return; struct timespec t={ns/1000000000,ns%1000000000}; nanosleep(&t,0); }
static void param(const char*s){ ((int(*)(P,const char*))AT(dev,0x60))(dev,s); }
static int btopen(void){ if(!dev&&aopen(0,"audio_hw_if",&dev)<0){ dev=0; return -1; } if(out) return 0;
    if(((int(*)(P,int,unsigned,unsigned,P,P*,const char*))AT(dev,0x6c))(dev,0,0,0,0,&out,0)<0||!out){ out=0; return -1; } param("A2dpSuspended=false"); return 0; }
static void btclose(void){ if(!dev) return; param("A2dpSuspended=true"); if(out) ((void(*)(P,P))AT(dev,0x70))(dev,out); out=0; ((int(*)(P))AT(dev,0x3c))(dev); dev=0; }

/* ---- USB headphones: the sound card's own device files, no sound library (Kobo has none). Structures as in Kobo's kernel 4.9 (same sizes). */
#define USBVOL 85          /* the card's own volume, in % of its range (a dB scale): loud enough, not painful; Android's volume comes on top */
static int pcm=-1,ucard=-1,ubytes,uch,urate,ufmt; static long long ucheck;
static const struct { int f,bytes; const char *name; } UF[]={{SNDRV_PCM_FORMAT_S16_LE,2,"16-bit"},{SNDRV_PCM_FORMAT_S32_LE,4,"32-bit"},{SNDRV_PCM_FORMAT_S24_3LE,3,"24-bit"},{SNDRV_PCM_FORMAT_S24_LE,4,"24-bit in 32"}};
static int devnode(const char *n,char *path,int sz){ snprintf(path,sz,"/dev/snd/%s",n); if(!access(path,F_OK)) return 0;   /* udev makes them; if not (yet), make one */
    char s[80]; unsigned ma,mi; snprintf(s,sizeof s,"/sys/class/sound/%s/dev",n); FILE *f=fopen(s,"r"); if(!f) return -1; int k=fscanf(f,"%u:%u",&ma,&mi); fclose(f); if(k!=2) return -1;
    snprintf(path,sz,"/tmp/a9snd-%s",n); unlink(path); return mknod(path,S_IFCHR|0600,makedev(ma,mi)); }
static int usbcard(void){ for(int c=0;c<8;c++){ char s[64]; snprintf(s,sizeof s,"/sys/class/sound/pcmC%dD0p",c); if(!access(s,F_OK)) return c; } return -1; }
static void cardname(int c,char *n,int sz){ char s[48]; snprintf(s,sizeof s,"/proc/asound/card%d/id",c); FILE *f=fopen(s,"r"); n[0]=0; if(f){ if(fgets(n,sz,f)) n[strcspn(n,"\n")]=0; fclose(f); } }
static struct snd_mask *MK(struct snd_pcm_hw_params *p,int n){ return &p->masks[n-SNDRV_PCM_HW_PARAM_FIRST_MASK]; }
static struct snd_interval *IV(struct snd_pcm_hw_params *p,int n){ return &p->intervals[n-SNDRV_PCM_HW_PARAM_FIRST_INTERVAL]; }
static void hwany(struct snd_pcm_hw_params *p){ memset(p,0,sizeof *p); for(int n=SNDRV_PCM_HW_PARAM_FIRST_MASK;n<=SNDRV_PCM_HW_PARAM_LAST_MASK;n++) memset(MK(p,n),0xff,sizeof(struct snd_mask));
    for(int n=SNDRV_PCM_HW_PARAM_FIRST_INTERVAL;n<=SNDRV_PCM_HW_PARAM_LAST_INTERVAL;n++){ IV(p,n)->min=0; IV(p,n)->max=~0u; } p->rmask=~0u; p->info=~0u; }
static void hwone(struct snd_pcm_hw_params *p,int n,unsigned v){ struct snd_mask *m=MK(p,n); memset(m,0,sizeof *m); m->bits[v>>5]=1u<<(v&31); }
static void hwrange(struct snd_pcm_hw_params *p,int n,unsigned lo,unsigned hi){ IV(p,n)->min=lo; IV(p,n)->max=hi; }
static void usbmixer(int c){ char n[32],p[64]; snprintf(n,sizeof n,"controlC%d",c); if(devnode(n,p,sizeof p)) return; int fd=open(p,O_RDWR|O_CLOEXEC); if(fd<0) return;
    static struct snd_ctl_elem_id ids[64]; struct snd_ctl_elem_list l; memset(&l,0,sizeof l); l.space=64; l.pids=ids;
    if(!ioctl(fd,SNDRV_CTL_IOCTL_ELEM_LIST,&l)) for(unsigned i=0;i<l.used;i++){ struct snd_ctl_elem_info in; struct snd_ctl_elem_value v; memset(&in,0,sizeof in); memset(&v,0,sizeof v);
        in.id=ids[i]; if(ioctl(fd,SNDRV_CTL_IOCTL_ELEM_INFO,&in)) continue; const char *nm=(const char*)in.id.name; if(!strstr(nm,"Playback")) continue; v.id=ids[i];
        if(in.type==SNDRV_CTL_ELEM_TYPE_BOOLEAN&&strstr(nm,"Switch")) for(unsigned j=0;j<in.count&&j<128;j++) v.value.integer.value[j]=1;       /* not muted */
        else if(in.type==SNDRV_CTL_ELEM_TYPE_INTEGER&&strstr(nm,"Volume")){ long lo=in.value.integer.min,hi=in.value.integer.max; for(unsigned j=0;j<in.count&&j<128;j++) v.value.integer.value[j]=lo+(hi-lo)*USBVOL/100; }
        else continue;
        if(!ioctl(fd,SNDRV_CTL_IOCTL_ELEM_WRITE,&v)) fprintf(lg,"kobosound-bt: USB headphones: %s set\n",nm); }
    close(fd); }
static void usbclose(void){ if(pcm>=0) close(pcm); pcm=-1; }
static int usbopen(void){ if(pcm>=0) return 0; int c=usbcard(); if(c<0) return -1; char n[32],p[64]; snprintf(n,sizeof n,"pcmC%dD0p",c); if(devnode(n,p,sizeof p)) return -1;
    int fd=open(p,O_RDWR|O_CLOEXEC); if(fd<0){ fprintf(lg,"kobosound-bt: USB sound card %d: %s\n",c,strerror(errno)); return -1; }
    static const int R[]={48000,96000}, C[]={2,1}; struct snd_pcm_hw_params h; int ok=0;
    for(int t=0;t<2&&!ok;t++) for(int r=0;r<2&&!ok;r++) for(int ch=0;ch<2&&!ok;ch++) for(int i=0;i<4&&!ok;i++){   /* the usual first; without the size wishes the second time */
        hwany(&h); hwone(&h,SNDRV_PCM_HW_PARAM_ACCESS,SNDRV_PCM_ACCESS_RW_INTERLEAVED); hwone(&h,SNDRV_PCM_HW_PARAM_FORMAT,UF[i].f); hwone(&h,SNDRV_PCM_HW_PARAM_SUBFORMAT,SNDRV_PCM_SUBFORMAT_STD);
        hwrange(&h,SNDRV_PCM_HW_PARAM_CHANNELS,C[ch],C[ch]); hwrange(&h,SNDRV_PCM_HW_PARAM_RATE,R[r],R[r]);
        if(!t){ hwrange(&h,SNDRV_PCM_HW_PARAM_PERIOD_TIME,10000,25000); hwrange(&h,SNDRV_PCM_HW_PARAM_BUFFER_TIME,60000,120000); }
        if(!ioctl(fd,SNDRV_PCM_IOCTL_HW_PARAMS,&h)){ ok=1; ufmt=i; urate=R[r]; uch=C[ch]; ubytes=UF[i].bytes; } }
    if(!ok){ fprintf(lg,"kobosound-bt: USB sound card %d takes none of the usual sound formats\n",c); close(fd); return -1; }
    unsigned per=IV(&h,SNDRV_PCM_HW_PARAM_PERIOD_SIZE)->min, buf=IV(&h,SNDRV_PCM_HW_PARAM_BUFFER_SIZE)->min;
    struct snd_pcm_sw_params s; memset(&s,0,sizeof s); s.period_step=1; s.avail_min=per; s.start_threshold=buf/2>per?buf/2:per; s.stop_threshold=buf;
    s.boundary=buf; while(s.boundary*2<=0x7fffffffUL-buf) s.boundary*=2;
    if(ioctl(fd,SNDRV_PCM_IOCTL_SW_PARAMS,&s)||ioctl(fd,SNDRV_PCM_IOCTL_PREPARE)){ fprintf(lg,"kobosound-bt: USB sound card %d: %s\n",c,strerror(errno)); close(fd); return -1; }
    pcm=fd; if(c!=ucard){ char nm[40]; cardname(c,nm,sizeof nm); usbmixer(c); fprintf(lg,"kobosound-bt: USB headphones \"%s\": %d Hz, %s, %d channel(s), %u frames a part, %u in all\n",nm,urate,UF[ufmt].name,uch,per,buf); } ucard=c; return 0; }
/* plays FRAMES frames of 48 kHz stereo 16-bit; 0 = done, -1 = the card is gone */
static int usbwrite(const short *in,int frames){ static unsigned char cv[4096*2*2*4]; int dup=urate/48000, at=0;
    while(frames>0){ int n=frames>4096?4096:frames; unsigned char *o=cv;
        for(int f=0;f<n;f++) for(int d=0;d<dup;d++) for(int c=0;c<uch;c++){ int x=uch==2?in[(at+f)*2+c]:(in[(at+f)*2]+in[(at+f)*2+1])/2;
            if(ubytes==2){ o[0]=x; o[1]=x>>8; } else if(ubytes==3){ o[0]=0; o[1]=x; o[2]=x>>8; } else if(ufmt==1){ o[0]=o[1]=0; o[2]=x; o[3]=x>>8; } else { o[0]=0; o[1]=x; o[2]=x>>8; o[3]=x<0?0xff:0; } o+=ubytes; }
        int todo=n*dup, done=0; while(done<todo){ struct snd_xferi x={0,cv+done*ubytes*uch,todo-done};
            if(ioctl(pcm,SNDRV_PCM_IOCTL_WRITEI_FRAMES,&x)<0){ if(errno==EINTR) continue; if(errno==EPIPE&&!ioctl(pcm,SNDRV_PCM_IOCTL_PREPARE)) continue; return -1; }   /* EPIPE: ran dry, start again */
            done+=x.result; }
        at+=n; frames-=n; }
    return 0; }
static int tone(void){ if(usbopen()){ fprintf(lg,"kobosound-bt: no USB headphones (no sound card)\n"); return 1; }
    static short b[48000*2]; static const double hz[]={523.25,659.25,783.99};
    for(int t=0;t<3;t++){ int n=48000*3/10; for(int i=0;i<n;i++){ double e=i<480?i/480.0:i>n-480?(n-i)/480.0:1; short x=(short)(8000*e*sin(2*M_PI*hz[t]*i/48000)); b[2*i]=b[2*i+1]=x; }
        for(int i=n;i<n+4800;i++) b[2*i]=b[2*i+1]=0; if(usbwrite(b,n+4800)){ fprintf(lg,"kobosound-bt: the USB headphones went away\n"); return 1; } }
    memset(b,0,sizeof b); usbwrite(b,48000/2); ioctl(pcm,SNDRV_PCM_IOCTL_DRAIN); fprintf(lg,"kobosound-bt: played the three notes on the USB headphones\n"); usbclose(); return 0; }
/* 1 = USB headphones, 2 = Bluetooth, 0 = none. USB first, looked for again every second while Bluetooth plays */
static int outopen(int via){ if(pcm>=0) return 1; if(via!=2||now()>ucheck){ ucheck=now()+1000000000LL; if(!usbopen()){ if(out) btclose(); return 1; } }
    return aopen&&!btopen()?2:0; }
int main(int c,char**v){ signal(SIGPIPE,SIG_IGN); lg=fdopen(fcntl(2,F_DUPFD_CLOEXEC,3),"w"); setvbuf(lg,0,_IOLBF,0); int check=c>1&&!strcmp(v[1],"--check"); if(c>1&&!strcmp(v[1],"--tone")) return tone(); const char*so=c>1&&!check?v[1]:"/usr/lib/libaudio.a2dp.default.so";
    if(!check){ int z=open("/dev/null",O_WRONLY); dup2(z,1); }      /* the driver prints every step */
    { pthread_mutexattr_t x; pthread_mutexattr_init(&x); pthread_mutexattr_settype(&x,PTHREAD_MUTEX_RECURSIVE); }   /* keeps libpthread loaded for the driver */
    P h=dlopen(so,RTLD_NOW); if(!h||!(aopen=(int(*)(P,const char*,P*))dlsym(h,"adev_open"))){ fprintf(lg,"kobosound-bt: %s\n",dlerror()); aopen=0; if(check) return 1; }   /* USB headphones still work */
    if(check){ int r=btopen(); fprintf(lg,"kobosound-bt: driver %s\n",r?"did not open":"opened, stream ready"); if(!r) fprintf(lg,"kobosound-bt: %u Hz, buffer %u bytes, delay %u ms\n",((unsigned(*)(P))AT(out,0))(out),((unsigned(*)(P))AT(out,8))(out),((unsigned(*)(P))AT(out,0x38))(out)); btclose(); return r!=0; }
    int l=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0); struct sockaddr_un a={.sun_family=AF_UNIX}; memcpy(a.sun_path+1,"kobo-sound",10);
    if(bind(l,(void*)&a,13)||listen(l,2)){ fprintf(lg,"kobosound-bt: %s\n",strerror(errno)); return 1; } fprintf(lg,"kobosound-bt: ready\n");
    { struct sched_param sp={5}; sched_setscheduler(0,SCHED_FIFO,&sp); }   /* a moment of work every 20 ms, but always on time */
    static char b[16384]; for(;;){ int s=accept(l,0,0); if(s<0){ nap(200000000LL); continue; } fcntl(s,F_SETFD,FD_CLOEXEC); /* not accept4: in Kobo's C library it always fails */ int z=16384; setsockopt(s,SOL_SOCKET,SO_RCVBUF,&z,4);
        int have=0,ok=outopen(0),said=-1; long long next=now(),retry=0,total=0;
        for(;;){ int n=read(s,b+have,sizeof b-have); if(n<=0) break; have+=n; int k=have&~3; if(!k) continue; total+=k; next+=k*1000000000LL/192000;
            if(ok||now()>retry){ for(int a=0;a<2;a++){ ok=outopen(ok); if(ok==1&&usbwrite((short*)b,k/4)){ usbclose(); fprintf(lg,"kobosound-bt: the USB headphones went away\n"); ok=0; ucheck=0; continue; }
                    if(ok==2&&((int(*)(P,const void*,size_t))AT(out,0x40))(out,b,k)<=0) ok=0; break; }
                if(!ok) retry=now()+2000000000LL; }
            if(ok!=said){ said=ok; fprintf(lg,"kobosound-bt: %s\n",ok==1?"playing on the USB headphones":ok==2?"playing on the Bluetooth headphones":"no headphones, dropping the sound"); }
            if(!ok) nap(next-now()); if(!ok&&now()-next>500000000LL) next=now(); if(ok) next=now();    /* the driver waits by itself while it plays */
            memmove(b,b+k,have-k); have-=k; }
        close(s); btclose(); usbclose(); fprintf(lg,"kobosound-bt: stopped after %.1f s of sound\n",total/192000.0); } }
