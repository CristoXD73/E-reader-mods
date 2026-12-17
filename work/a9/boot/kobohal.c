/* kobohal: Android's "audio.primary" driver for a Kobo, which has no sound chip.
 * It hands plain 48 kHz stereo 16-bit sound to the kobosound program through a local socket (@kobo-sound). kobosound sends it on:
 * Bluetooth on a real Kobo, the Mac in the simulator. If nobody listens, it keeps time by the clock, so players still run normally.
 * No C library: raw system calls only. Layout checked against DeviceHalLocal/StreamOutHalLocal in libaudiohal@2.0.so. */
#include <stdint.h>
#include <stddef.h>
#define RATE 48000   /* what Kobo's own Bluetooth sound driver wants */
#define FRAMES 4096                                        /* one write = 85 ms: few wake-ups, which suits a slow processor */
#define BEHIND (FRAMES * 2)                                /* about this much sound is still on its way when a write returns */
typedef int (*any)();
struct mod { uint32_t tag; uint16_t api, hal; const char *id, *name, *author; void *methods, *dso; uint32_t res[25]; };
struct stream { uint32_t (*rate)(void*); int (*set_rate)(void*,uint32_t); uint32_t (*bufsize)(void*), (*chans)(void*), (*fmt)(void*); int (*set_fmt)(void*,uint32_t), (*standby)(void*), (*dump)(void*,int); uint32_t (*dev)(void*); int (*set_dev)(void*,uint32_t), (*set_par)(void*,const char*); char *(*get_par)(void*,const char*); any add_fx, del_fx; };
struct ts { int32_t s, ns; };
struct out { struct stream c; uint32_t (*latency)(void*); int (*volume)(void*,float,float); int32_t (*write)(void*,const void*,uint32_t); int (*rpos)(void*,uint32_t*); any next_ts, set_cb, pause, resume, drain, flush; int (*ppos)(void*,uint64_t*,struct ts*); any start, stop, mmap_buf, mmap_pos, meta;
    int fd; uint64_t total, since; int64_t next, tried; struct ts at; };
struct dev { uint32_t tag, version; struct mod *module; uint32_t res[12]; int (*close)(void*);
    uint32_t (*devices)(void*); any init, voice_vol, set_mvol, get_mvol, mode, set_mic, get_mic, set_par; char *(*get_par)(void*,const char*); uint32_t (*in_size)(void*,void*);
    int (*open_out)(struct dev*,int,uint32_t,uint32_t,uint32_t*,struct out**,const char*); void (*close_out)(struct dev*,struct out*); any open_in; void (*close_in)(void*,void*); any mics, dump, set_mute, get_mute, mk_patch, rm_patch, get_port, set_port; };
_Static_assert(sizeof(struct mod)==128&&offsetof(struct out,latency)==0x38&&offsetof(struct out,ppos)==0x60&&offsetof(struct out,meta)==0x74&&offsetof(struct dev,devices)==0x40&&offsetof(struct dev,open_out)==0x6c&&offsetof(struct dev,dump)==0x80&&offsetof(struct dev,set_port)==0x98,"layout");
static long sc(long n,long a,long b,long c,long d,long e,long f){ register long r0 __asm__("r0")=a,r1 __asm__("r1")=b,r2 __asm__("r2")=c,r3 __asm__("r3")=d,r4 __asm__("r4")=e,r5 __asm__("r5")=f,r7 __asm__("r7")=n; __asm__ volatile("svc 0":"+r"(r0):"r"(r1),"r"(r2),"r"(r3),"r"(r4),"r"(r5),"r"(r7):"memory"); return r0; }
static int64_t now(struct ts *o){ struct ts t; sc(263,1,(long)&t,0,0,0,0); if(o) *o=t; return (int64_t)t.s*1000000000LL+t.ns; }
static void nap(int64_t ns){ if(ns<=0) return; if(ns>900000000LL) ns=900000000LL; struct ts t={0,(int32_t)ns}; sc(162,(long)&t,0,0,0,0,0); }
static void hangup(struct out *o){ if(o->fd>=0) sc(6,o->fd,0,0,0,0,0); o->fd=-1; }
static void dial(struct out *o,int64_t t){ if(o->fd>=0||t<o->tried) return; o->tried=t+1000000000LL; int s=sc(281,1,1|02000000,0,0,0,0); if(s<0) return;
    static const char nm[]="\1\0\0kobo-sound"; int size=16384; struct ts wait={0,400000000}; sc(294,s,1,7,(long)&size,4,0); sc(294,s,1,21,(long)&wait,8,0);   /* small queue; never block Android for long */
    if(sc(283,s,(long)nm,sizeof nm-1,0,0,0)<0){ sc(6,s,0,0,0,0,0); return; } o->fd=s; }
static uint32_t o_rate(void*s){ return RATE; } static uint32_t o_size(void*s){ return FRAMES*4; } static uint32_t o_ch(void*s){ return 3; } static uint32_t o_fmt(void*s){ return 1; } static uint32_t o_dev(void*s){ return 2; }
static int zero(){ return 0; } static int nosys(){ return -38; }
static int o_setrate(void*s,uint32_t r){ return r==RATE?0:-22; } static int o_setfmt(void*s,uint32_t f){ return f==1?0:-22; }
static char *e_str(void*s,const char*k);
static int o_standby(void*s){ struct out *o=s; hangup(o); o->next=0; o->since=0; o->tried=0; return 0; }
static uint32_t o_lat(void*s){ return (BEHIND+FRAMES)*1000/RATE; }
static int32_t o_write(void*s,const void*b,uint32_t n){ struct out *o=s; int64_t t=now(0); if(!o->next) o->next=t; dial(o,t);
    if(o->fd>=0){ const char *p=b; uint32_t left=n; while(left){ long r=sc(290,o->fd,(long)p,left,0x4000,0,0); if(r==-4) continue; if(r<=0){ hangup(o); break; } p+=r; left-=r; } }
    int fr=n/4,q=(uint32_t)fr/480; o->total+=fr; o->since+=fr; int64_t len=(int64_t)q*10000000LL+(int64_t)(fr-q*480)*20833LL; o->next+=len; t=now(0);
    if(o->fd>=0){ if(o->next<t) o->next=t; } else { if(o->next<t-500000000LL) o->next=t; nap(o->next-t-FRAMES*20833LL); }   /* with a listener, its speed sets the pace */
    now(&o->at); return n; }
static int o_rpos(void*s,uint32_t*f){ struct out *o=s; *f=o->since>BEHIND?o->since-BEHIND:0; return 0; }
static int o_ppos(void*s,uint64_t*f,struct ts*t){ struct out *o=s; if(o->total<=BEHIND||!o->since) return -22; *f=o->total-BEHIND; *t=o->at; return 0; }
static struct out O; static struct dev D; static void *(*alloc)(uint32_t);
static int d_close(void*d){ return 0; } static uint32_t d_devs(void*d){ return 2; } static uint32_t d_insize(void*d,void*c){ return 0; }
static int d_getf(void*d,float*f){ *f=1; return -38; } static int d_getb(void*d,char*b){ *b=0; return 0; }
static int d_open(struct dev*d,int h,uint32_t dev,uint32_t flags,uint32_t*cfg,struct out**r,const char*a){ *r=0;
    if((cfg[0]&&cfg[0]!=RATE)||(cfg[1]&&cfg[1]!=3)||(cfg[2]&&cfg[2]!=1)){ cfg[0]=RATE; cfg[1]=3; cfg[2]=1; return -22; } cfg[0]=RATE; cfg[1]=3; cfg[2]=1;
    struct out *o=&O; o->c.rate=o_rate; o->c.set_rate=o_setrate; o->c.bufsize=o_size; o->c.chans=o_ch; o->c.fmt=o_fmt; o->c.set_fmt=o_setfmt; o->c.standby=o_standby; o->c.dump=(void*)zero; o->c.dev=o_dev; o->c.set_dev=(void*)zero; o->c.set_par=(void*)zero; o->c.get_par=e_str; o->c.add_fx=o->c.del_fx=zero;
    o->latency=o_lat; o->volume=(void*)nosys; o->write=o_write; o->rpos=o_rpos; o->next_ts=nosys; o->ppos=o_ppos; o->start=o->stop=o->mmap_buf=o->mmap_pos=nosys; o->fd=-1; *r=o; return 0; }
static void d_closeout(struct dev*d,struct out*o){ hangup(o); } static void d_closein(void*d,void*i){}
static int m_open(const struct mod*,const char*,struct dev**); static void *methods[1]={ (void*)m_open };
__attribute__((visibility("default"))) struct mod HMI={ 0x48574d54, 1, 0x100, "audio", "Kobo sound", "kobo", methods, 0, {0} };
static int m_open(const struct mod*m,const char*id,struct dev**r){ struct dev *d=&D; d->tag=0x48574454; d->version=0x200; d->module=&HMI; d->close=d_close; d->devices=d_devs; d->init=zero; d->voice_vol=zero; d->set_mvol=nosys; d->get_mvol=(any)d_getf; d->mode=zero; d->set_mic=zero; d->get_mic=(any)d_getb; d->set_par=zero; d->get_par=e_str; d->in_size=d_insize;
    d->open_out=d_open; d->close_out=d_closeout; d->open_in=nosys; d->close_in=d_closein; d->mics=nosys; d->dump=zero; d->set_mute=nosys; d->get_mute=nosys; d->mk_patch=d->rm_patch=d->get_port=d->set_port=nosys; *r=d; return 0; }
/* get_parameters must return memory that Android frees: the caller gives this library its malloc once (see libkobogfx) */
__attribute__((visibility("default"))) void kobo_set_alloc(void*(*f)(uint32_t)){ alloc=f; }
static char *e_str(void*s,const char*k){ char *p=alloc?alloc(4):0; if(p) *p=0; return p; }
