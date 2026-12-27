/* a9screen : stands in for Android's "SurfaceFlinger" screen service on a device without a graphics chip.
 * Talks to the binder driver directly. This stage answers questions and hands out window objects. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>
#include <linux/android/binder.h>
#include "hwtcon_ioctl_cmd.h"
struct font{ int h; const unsigned short *w; const int *o; const unsigned char *d; };
#include "font.h"
#define W 1072
#define H 1448
enum { SF=1, DISP, CLIENT, EVENT, HANDLE, GBP, AFLINGER, APOLICY, KEYS, OTHER };
struct node { int kind,id; int fd[2]; int rate,once; uint32_t seq; int w,h; char name[80]; } *nodes[4096]; static int nn=1;
static uint32_t *fb; static int fbf=-1;
static void fbopen(void){ fbf=open("/dev/graphics/fb0",O_RDWR|O_CLOEXEC); if(fbf<0){ perror("fb0"); return; } fb=mmap(0,W*H*4,PROT_READ|PROT_WRITE,MAP_SHARED,fbf,0); if(fb==MAP_FAILED){ perror("fb map"); fb=0; } }
static void refresh(int x,int y,int w,int h,int full){ static int mk; struct hwtcon_update_data u; memset(&u,0,sizeof u); u.update_region.top=y; u.update_region.left=x; u.update_region.width=w; u.update_region.height=h; u.waveform_mode=WAVEFORM_MODE_AUTO; u.update_mode=full?UPDATE_MODE_FULL:UPDATE_MODE_PARTIAL; u.update_marker=++mk+9000; if(fbf>=0&&ioctl(fbf,HWTCON_SEND_UPDATE,&u)<0) perror("screen refresh"); }
static void box(int x,int y,int w,int h,uint32_t c){ if(!fb) return; for(int j=y;j<y+h&&j<H;j++) for(int i=x;i<x+w&&i<W;i++) fb[j*W+i]=0xff000000|c; }
static int text(int x,int y,const struct font *f,const char *s,int g){ if(!fb) return x; for(;*s&&x<W-40;s++){ int c=(unsigned char)*s; if(c<32||c>126) c='?'; c-=32; int w=f->w[c]; const unsigned char *d=f->d+f->o[c]; for(int j=0;j<f->h&&y+j<H;j++) for(int i=0;i<w&&x+i<W;i++){ int a=d[j*w+i]; if(a){ int v=255-(255-g)*a/255; fb[(y+j)*W+x+i]=0xff000000|v*0x10101; } } x+=w; } return x; }
/* live view of the startup: a9boot adds "percent text" lines to /dev/a9status */
#define ROWS 24
static char row[ROWS][100]; static int nrow,pct,drawn,windows; static long seen;
static void view(void){ FILE *f=fopen("/dev/a9status","re"); char b[160]; int ch=0; if(!f) return; fseek(f,seen,0); while(fgets(b,sizeof b,f)){ char *t; int p=strtol(b,&t,10); while(*t==' ') t++; t[strcspn(t,"\n")]=0; if(p>pct) pct=p; if(nrow==ROWS){ memmove(row,row+1,sizeof row-sizeof row[0]); nrow--; } snprintf(row[nrow++],100,"%s",t); ch=1; } seen=ftell(f); fclose(f);
    if(!fb||(drawn&&!ch)) return; if(!drawn){ box(0,0,W,H,0xffffff); text(80,110,&big,"Android 9 on your Kobo",0); text(80,190,&txt,"Starting for real. This is what it is doing right now:",90); }
    box(80,270,W-160,26,0xdddddd); box(80,270,(W-160)*pct/100,26,0x2f9e44); box(80,330,W-160,H-330,0xffffff);
    for(int i=0;i<nrow;i++) text(80,330+i*44,&txt,row[i],i==nrow-1?0:110);
    if(!drawn) refresh(0,0,W,H,1); else refresh(80,264,W-160,H-264,0); drawn=1; }
static int bf; static char *bm; static struct node *sf,*disp;
static struct node *mknode(int kind){ if(nn>=4096) return 0; struct node *n=calloc(1,sizeof *n); n->kind=kind; n->id=nn; n->fd[0]=n->fd[1]=-1; nodes[nn++]=n; return n; }
/* parcels */
struct P{ uint8_t d[4096]; int n; binder_size_t o[8]; int no; };
static void i32(struct P *p,int32_t v){ memcpy(p->d+p->n,&v,4); p->n+=4; }
static void i64(struct P *p,int64_t v){ memcpy(p->d+p->n,&v,8); p->n+=8; }
static void fl(struct P *p,float v){ memcpy(p->d+p->n,&v,4); p->n+=4; }
static void s16(struct P *p,const char *s){ int l=strlen(s); i32(p,l); int b=(l+1)*2; memset(p->d+p->n,0,(b+3)&~3); for(int i=0;i<l;i++) p->d[p->n+i*2]=s[i]; p->n+=(b+3)&~3; }
static void obj(struct P *p,struct node *n){ struct flat_binder_object f; memset(&f,0,sizeof f); f.hdr.type=BINDER_TYPE_BINDER; f.flags=0x7f|FLAT_BINDER_FLAG_ACCEPTS_FDS; if(n){ f.binder=n->id; f.cookie=n->id; p->o[p->no++]=p->n; } memcpy(p->d+p->n,&f,sizeof f); p->n+=sizeof f; }
static void fdo(struct P *p,int fd){ struct flat_binder_object f; memset(&f,0,sizeof f); f.hdr.type=BINDER_TYPE_FD; f.flags=0x7f|FLAT_BINDER_FLAG_ACCEPTS_FDS; f.handle=fd; p->o[p->no++]=p->n; memcpy(p->d+p->n,&f,sizeof f); p->n+=sizeof f; }
static uint8_t out[16384]; static int on;
static void cmd(uint32_t c,const void *a,int n){ memcpy(out+on,&c,4); on+=4; memcpy(out+on,a,n); on+=n; }
static int io(void *rb,int rn){ struct binder_write_read b; memset(&b,0,sizeof b); b.write_buffer=(uintptr_t)out; b.write_size=on; b.read_buffer=(uintptr_t)rb; b.read_size=rn; while(ioctl(bf,BINDER_WRITE_READ,&b)<0){ if(errno==EAGAIN) break; if(errno!=EINTR){ fprintf(stderr,"binder: %s\n",strerror(errno)); exit(1); } } on=0; return b.read_consumed; }
static struct P keep; /* must live until the driver has copied it: each command is flushed at once */
static void send_(uint32_t c,uint32_t h,uint32_t code,uint32_t fl_,struct P *p){ struct binder_transaction_data t; memset(&t,0,sizeof t); t.target.handle=h; t.code=code; t.flags=fl_; t.data_size=p->n; t.offsets_size=p->no*sizeof(binder_size_t); t.data.ptr.buffer=(uintptr_t)p->d; t.data.ptr.offsets=(uintptr_t)p->o; cmd(c,&t,sizeof t); }
static int64_t ns(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000000000LL+t.tv_nsec; }
static int ready;
/* reader over an incoming parcel */
struct R{ const uint8_t *d; int n,p; }; static int32_t g32(struct R *r){ int32_t v=0; if(r->p+4<=r->n) memcpy(&v,r->d+r->p,4); r->p+=4; return v; }
static void gtoken(struct R *r){ g32(r); int l=g32(r); if(l>=0&&l<200) r->p+=((l+1)*2+3)&~3; }
static void gstr8(struct R *r,char *o,int m){ int l=g32(r); o[0]=0; if(l<0||r->p+l>r->n) return; int k=l<m-1?l:m-1; memcpy(o,r->d+r->p,k); o[k]=0; r->p+=(l+4)&~3; }
static const char *desc[]={"","android.ui.ISurfaceComposer","android.ui.Display","android.ui.ISurfaceComposerClient","android.gui.DisplayEventConnection","android.ui.Handle","android.gui.IGraphicBufferProducer","android.media.IAudioFlinger","android.media.IAudioPolicyService","android.security.IKeystoreService","other"};
static const char *svcname="SurfaceFlinger"; static uint32_t seenc[16][8];
static int timer=-1; static void arm(void){ int any=0; for(int i=1;i<nn;i++) if(nodes[i]->kind==EVENT&&(nodes[i]->rate||nodes[i]->once)) any=1; struct itimerspec t={{0,any?33333333:0},{0,any?16000000:0}}; struct itimerspec c; timerfd_gettime(timer,&c); if(any!=!!(c.it_value.tv_nsec|c.it_interval.tv_nsec)) timerfd_settime(timer,0,&t,0); }
static int handle(struct node *n,uint32_t code,struct R *r,struct P *o,int oneway){
    if(code==B_PACK_CHARS('_','N','T','F')){ s16(o,desc[n->kind]); return 0; } if(code==B_PACK_CHARS('_','P','N','G')) return 0; if(code==B_PACK_CHARS('_','D','M','P')) return 0;
    if(n->kind>=AFLINGER){ if(code<256&&!(seenc[n->kind][code/32]>>(code%32)&1)){ seenc[n->kind][code/32]|=1u<<(code%32); fprintf(stderr,"stand-in: %s first asked %u\n",desc[n->kind],code); } i32(o,0); i32(o,n->kind==KEYS?1:0); for(int i=0;i<14;i++) i32(o,0); return 0; }
    gtoken(r); if(n->kind==SF) switch(code){
        case 1: fprintf(stderr,"screen: Android says it has finished starting\n"); return 0;
        case 2: case 28: obj(o,mknode(CLIENT)); return 0;
        case 4: { struct node *e=mknode(EVENT); if(socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC|SOCK_NONBLOCK,0,e->fd)) perror("pair"); obj(o,e); return 0; }
        case 5: obj(o,mknode(DISP)); return 0;
        case 6: return 0;
        case 7: { int id=g32(r); obj(o,id?0:disp); return 0; }
        case 8: if(!oneway) i32(o,0); return 0;
        case 9: i32(o,1); return 0;
        case 10: i32(o,0); i32(o,0); return 0;
        case 11: i32(o,0); i32(o,1); i32(o,W); i32(o,H); fl(o,300); fl(o,300); fl(o,30); fl(o,300.0f/160); i32(o,0x100); i32(o,0); i64(o,0); i64(o,16000000); return 0; /* orientation 0, secure 1 */
        case 12: i32(o,0); return 0; case 13: i32(o,0); return 0;
        case 19: i32(o,0); return 0;
        case 21: i32(o,0); i32(o,16); fl(o,-1); fl(o,-1); fl(o,-1); i32(o,0); return 0;
        case 22: i32(o,0); i32(o,1); i32(o,0); return 0;
        case 23: i32(o,0); return 0; case 24: i32(o,0); return 0; }
    if(n->kind==CLIENT){ if(code==1){ char nm[80]; gstr8(r,nm,80); struct node *a=mknode(HANDLE),*b=mknode(GBP); b->w=g32(r); b->h=g32(r); strcpy(b->name,nm); fprintf(stderr,"screen: window \"%s\" %dx%d\n",nm,b->w,b->h); obj(o,a); obj(o,b); i32(o,0); return 0; } i32(o,0); return 0; }
    if(n->kind==EVENT){ if(code==1){ i32(o,1); fdo(o,n->fd[0]); i32(o,0); return 0; } if(code==2){ n->rate=g32(r); arm(); if(!oneway) i32(o,0); return 0; } if(code==3){ n->once=1; arm(); return 0; } }
    fprintf(stderr,"screen: unanswered request %u to %s%s%s\n",code,desc[n->kind],n->name[0]?" ":"",n->name); if(n->kind==GBP) i32(o,-19); else i32(o,0); return 0; }
static void reg(void){ struct P p; memset(&p,0,sizeof p); i32(&p,0); s16(&p,"android.os.IServiceManager"); s16(&p,svcname); obj(&p,sf); i32(&p,0); i32(&p,8); send_(BC_TRANSACTION,0,3,TF_ACCEPT_FDS,&p); io(0,0); }
int main(int c,char **v){ /* a9screen | a9screen audio|policy|keys */ int kind=c<2?SF:!strcmp(v[1],"audio")?AFLINGER:!strcmp(v[1],"policy")?APOLICY:!strcmp(v[1],"keys")?KEYS:OTHER; if(kind!=SF){ svcname=kind==AFLINGER?"media.audio_flinger":kind==APOLICY?"media.audio_policy":kind==KEYS?"android.security.keystore":v[1]; windows=1; }
    setvbuf(stderr,0,_IOLBF,0); bf=open("/dev/binder",O_RDWR|O_CLOEXEC|O_NONBLOCK); if(bf<0){ perror("binder"); return 1; } bm=mmap(0,1<<20,PROT_READ,MAP_PRIVATE|MAP_NORESERVE,bf,0); if(bm==MAP_FAILED){ perror("mmap"); return 1; } uint32_t z=0; ioctl(bf,BINDER_SET_MAX_THREADS,&z);
    timer=timerfd_create(CLOCK_MONOTONIC,TFD_CLOEXEC|TFD_NONBLOCK); if(kind==SF){ fbopen(); view(); } sf=mknode(kind); disp=mknode(DISP); uint32_t e=BC_ENTER_LOOPER; memcpy(out,&e,4); on=4; io(0,0); reg(); static uint8_t in[4096];
    for(;;){ int got=io(in,sizeof in); if(got<=0){ struct pollfd q[2]={{bf,POLLIN,0},{timer,POLLIN,0}}; poll(q,2,windows?-1:400); if(!windows) view();
            if(q[1].revents){ uint64_t x; if(read(timer,&x,8)==8){ int64_t t=ns(); for(int i=1;i<nn;i++){ struct node *v=nodes[i]; if(v->kind!=EVENT||!(v->rate||v->once)) continue; struct { uint32_t type,id; int64_t ts; uint32_t count,pad; } ev={0x7673796e,0,t,++v->seq,0}; v->once=0; send(v->fd[1],&ev,sizeof ev,MSG_DONTWAIT|MSG_NOSIGNAL); } arm(); } } continue; }
        for(int i=0;i<got;){ uint32_t c; memcpy(&c,in+i,4); i+=4; int sz=_IOC_SIZE(c); uint8_t *a=in+i; i+=sz;
            if(c==BR_TRANSACTION){ struct binder_transaction_data t; memcpy(&t,a,sizeof t); struct R r={(uint8_t*)(uintptr_t)t.data.ptr.buffer,t.data_size,0}; int id=t.target.ptr; memset(&keep,0,sizeof keep); int ow=t.flags&TF_ONE_WAY; if(id>0&&id<nn) handle(nodes[id],t.code,&r,&keep,ow); binder_uintptr_t b=t.data.ptr.buffer; cmd(BC_FREE_BUFFER,&b,sizeof b); if(!ow) send_(BC_REPLY,0,0,TF_ACCEPT_FDS,&keep); io(0,0); }
            else if(c==BR_INCREFS||c==BR_ACQUIRE){ cmd(c==BR_INCREFS?BC_INCREFS_DONE:BC_ACQUIRE_DONE,a,sizeof(struct binder_ptr_cookie)); io(0,0); }
            else if(c==BR_REPLY){ struct binder_transaction_data t; memcpy(&t,a,sizeof t); int32_t v=-1; if(t.data_size>=4) memcpy(&v,(void*)(uintptr_t)t.data.ptr.buffer,4); if(!ready){ ready=1; fprintf(stderr,"screen: registered (%d)\n",v); } binder_uintptr_t b=t.data.ptr.buffer; cmd(BC_FREE_BUFFER,&b,sizeof b); io(0,0); }
            else if(c==BR_FAILED_REPLY||c==BR_DEAD_REPLY){ if(!ready){ usleep(50000); reg(); } else fprintf(stderr,"screen: a reply failed\n"); } } } }
