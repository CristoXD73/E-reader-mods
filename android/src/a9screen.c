/* a9screen : stands in for Android's "SurfaceFlinger" screen service on a device without a graphics chip.
 * Talks to the binder driver directly. This stage answers questions and hands out window objects. */
#define _GNU_SOURCE
#include <signal.h>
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
#include <sys/syscall.h>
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
struct slot { int fd,size,w,h,stride,fmt,st; uint32_t *px; }; /* st: 0 free, 1 with the app, 2 on screen */
struct node { int kind,id; int fd[2]; int rate,once; uint32_t seq; int w,h; char name[80];
    int par,rel,z,x,y,stack,flags,color,dead,crop[4],gbp; float a,cr,cg,cb;   /* a window layer (HANDLE) */
    int lay,front,next,dfmt,shown; uint64_t frame; struct slot s[3]; } *nodes[4096]; static int nn=1; /* its picture queue (GBP) */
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
static volatile sig_atomic_t away; static void onaway(int s){ away=s==SIGUSR2; } /* a9boot has the screen (it says goodbye, see bye.h): answer Android, but draw nothing */
#define SPLASH_AWAY away
#include "splash.h"
static int splash; /* 1: the loading screen is playing */
static int appup; static int64_t firstpic; /* Audible's own screen is up; when Android showed its first picture */
#define SPLASH_HOLD 180000000000LL /* Android's first screen is black, so keep playing until Audible shows, at most 3 minutes */
static int bf; static char *bm; static struct node *sf,*disp;
static struct node *mknode(int kind){ if(nn>=4096) return 0; struct node *n=calloc(1,sizeof *n); if(!n) return 0; n->kind=kind; n->id=nn; n->fd[0]=n->fd[1]=-1; n->a=1; n->front=-1; n->dfmt=1; nodes[nn++]=n; return n; }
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
static void gstr8(struct R *r,char *o,int m){ int l=g32(r); o[0]=0; if(l<0||r->p+l>r->n) return; int k=l<m-1?l:m-1; memcpy(o,r->d+r->p,k); o[k]=0; if(l>0) r->p+=(l+4)&~3; }
static const char *desc[]={"","android.ui.ISurfaceComposer","android.ui.Display","android.ui.ISurfaceComposerClient","android.gui.DisplayEventConnection","android.ui.Handle","android.gui.IGraphicBufferProducer","android.media.IAudioFlinger","android.media.IAudioPolicyService","android.security.IKeystoreService","other"};
static const char *svcname="SurfaceFlinger"; static uint32_t seenc[16][8];
#define FRAME_NS 66666667 /* 15 pictures a second at most: e-paper cannot show more, and every one costs processor time */
static int timer=-1; static void arm(void){ int any=0; for(int i=1;i<nn;i++) if(nodes[i]->kind==EVENT&&(nodes[i]->rate||nodes[i]->once)) any=1; struct itimerspec t={{0,any?FRAME_NS:0},{0,any?16000000:0}}; struct itimerspec c; timerfd_gettime(timer,&c); if(any!=!!(c.it_value.tv_nsec|c.it_interval.tv_nsec)) timerfd_settime(timer,0,&t,0); }
/* ---- windows: picture queues (Android's IGraphicBufferProducer) and stacking them onto the Kobo screen ---- */
static int64_t g64(struct R *r){ uint32_t lo=g32(r),hi=g32(r); return (int64_t)((uint64_t)hi<<32|lo); }
static float gf(struct R *r){ int32_t v=g32(r); float f; memcpy(&f,&v,4); return f; }
static void gskip(struct R *r,int n){ r->p+=n; }
static int gbind(struct R *r){ uint32_t t=g32(r); g32(r); uint32_t lo=g32(r); g32(r); g64(r); return (t==BINDER_TYPE_BINDER||t==BINDER_TYPE_WEAK_BINDER)&&lo>0&&(int)lo<nn?(int)lo:0; }
static struct node *lay(int id){ return id>0&&id<nn&&nodes[id]->kind==HANDLE?nodes[id]:0; }
static int dirty,live,first=1; static uint32_t *cv; static int64_t lastc; static uint32_t bufid;
static void sfree(struct slot *s){ if(s->px){ munmap(s->px,s->size); close(s->fd); } memset(s,0,sizeof *s); }
static int salloc(struct slot *s,int w,int h,int fmt){ sfree(s); int bp=fmt==4?2:fmt==3?3:4; s->stride=(w+7)&~7; s->size=(s->stride*h*bp+4095)&~4095;
    s->fd=syscall(SYS_memfd_create,"kobo-window",0); if(s->fd<0){ s->fd=open("/dev/ashmem",O_RDWR|O_CLOEXEC); if(s->fd>=0&&ioctl(s->fd,_IOW(0x77,3,size_t),(size_t)s->size)<0){ close(s->fd); s->fd=-1; } }
    else if(ftruncate(s->fd,s->size)){ close(s->fd); s->fd=-1; }
    if(s->fd<0){ fprintf(stderr,"screen: no memory for a window picture (%s)\n",strerror(errno)); memset(s,0,sizeof *s); return -1; }
    s->px=mmap(0,s->size,PROT_READ|PROT_WRITE,MAP_SHARED,s->fd,0); if(s->px==MAP_FAILED){ close(s->fd); memset(s,0,sizeof *s); return -1; }
    s->w=w; s->h=h; s->fmt=fmt; return 0; }
static void fence(struct P *o){ i32(o,4); i32(o,0); i32(o,0); }               /* "no fence": a Fence flattened with 0 fds */
static void zeros(struct P *o,int n){ memset(o->d+o->n,0,n); o->n+=n; }
static void fehd(struct P *o){ i32(o,28); i32(o,0); zeros(o,28); }          /* empty frame-timing history */
static void qbo(struct P *o,struct node *q){ i32(o,53); i32(o,0); i32(o,q->w); i32(o,q->h); i32(o,0); i32(o,0); i64(o,(int64_t)q->frame+1); zeros(o,32); } /* QueueBufferOutput: 25 + 28 bytes */
static void freelayer(struct node *L){ L->dead=1; struct node *q=L->gbp?nodes[L->gbp]:0; if(q){ for(int k=0;k<3;k++) sfree(&q->s[k]); q->front=-1; } dirty=1; }
static int gbp(struct node *q,uint32_t code,struct R *r,struct P *o){
    switch(code){
    case 1: { int k=g32(r); struct slot *s=k>=0&&k<3?&q->s[k]:0; if(!s||!s->px){ i32(o,0); i32(o,-22); return 0; }      /* requestBuffer */
        int gb[17]={0x47423031,s->w,s->h,s->stride,s->fmt,1,0x933,getpid(),(int)++bufid,0,1,4,0,0x4b4f424f,s->size,s->stride,s->fmt};
        i32(o,1); i32(o,sizeof gb); i32(o,1); memcpy(o->d+o->n,gb,sizeof gb); o->n+=sizeof gb; fdo(o,s->fd); i32(o,0); return 0; }
    case 2: { int w=g32(r),h=g32(r),f=g32(r); g64(r); int ts=g32(r),k=-1,res=0;                                                   /* dequeueBuffer */
        if(!w||!h){ w=q->w; h=q->h; } if(w<=0||h<=0||w>4096||h>4096){ w=W; h=H; } if(!f) f=q->dfmt;
        for(int t=1;t<=3;t++){ int c=(q->next+t)%3; if(!q->s[c].st&&c!=q->front){ k=c; break; } }
        if(k>=0){ struct slot *s=&q->s[k]; if(!s->px||s->w!=w||s->h!=h||s->fmt!=f){ if(salloc(s,w,h,f)) k=-1; else res|=1; } }
        if(k<0){ i32(o,0); fence(o); i64(o,0); if(ts) fehd(o); i32(o,-12); return 0; }
        q->next=k; q->s[k].st=1; i32(o,k); fence(o); i64(o,0); if(ts) fehd(o); i32(o,res); return 0; }
    case 6: { int k=g32(r); if(k<0||k>2||q->s[k].st!=1){ qbo(o,q); i32(o,-22); return 0; }                                       /* queueBuffer */
        if(q->front>=0&&q->front!=k) q->s[q->front].st=0; q->front=k; q->s[k].st=2; q->frame++; dirty=1; live=1;
        if(!q->shown){ q->shown=1; if(!firstpic) firstpic=ns(); if(strstr(q->name,"com.audible.application/")&&!strstr(q->name,"MainLauncher")&&!appup){ appup=1; int u=open("/dev/a9up",O_WRONLY|O_CLOEXEC); if(u>=0){ write(u,"1\n",2); close(u); } } if(appup&&strstr(q->name,"FallbackHome")){ int u=open("/dev/a9empty",O_WRONLY|O_CLOEXEC|O_NONBLOCK); if(u>=0){ if(write(u,"1\n",2)<0){} close(u); } } /* Audible is gone (Back on its first page, or it crashed) and Android shows its empty page, which is black: kobo-settings.sh opens it again */
            fprintf(stderr,"screen: first picture from \"%s\" %dx%d\n",q->name,q->s[k].w,q->s[k].h); }
        qbo(o,q); i32(o,0); return 0; }
    case 7: { int k=g32(r); if(k>=0&&k<3&&q->s[k].st==1) q->s[k].st=0; i32(o,0); return 0; }                                    /* cancelBuffer */
    case 8: { int w=g32(r),v=0; switch(w){ case 0: case 6: v=q->w; break; case 1: case 7: v=q->h; break; case 2: v=q->dfmt; break;  /* query */
        case 3: v=1; break; case 4: v=1; break; case 10: v=0x900; break; case 21: v=3; break; } i32(o,v); i32(o,0); return 0; }
    case 9: qbo(o,q); i32(o,0); return 0;                                                                                         /* connect */
    case 3: case 4: i32(o,-38); return 0; case 5: i32(o,0); i32(o,-38); return 0;                                               /* detach/attach: not supported */
    case 15: { const char *nm=q->name; int l=strlen(nm); i32(o,l); if(l){ memcpy(o->d+o->n,nm,l+1); o->n+=(l+4)&~3; } return 0; }
    case 21: i32(o,-38); return 0;
    case 22: fehd(o); return 0;
    case 23: i32(o,0); i64(o,(int64_t)getpid()<<32|q->id); return 0;
    case 24: i32(o,0); i64(o,0); return 0;
    case 1598507092: i32(o,-1); return 0;                                                                                         /* "are you a HIDL queue?" no */
    default: i32(o,0); return 0; } }
/* setTransactionState: where each window is, its order, size, visibility */
static void transaction(struct R *r){ int n=g32(r); if(n<0||n>1000) return;
    for(int k=0;k<n&&r->p<r->n;k++){ gskip(r,24); int id=gbind(r); uint32_t what=g32(r); float x=gf(r),y=gf(r); int z=g32(r),w=g32(r),h=g32(r),st=g32(r); float a=gf(r); uint32_t fl=g32(r),mask=g32(r);
        gskip(r,16); int cr[4]; for(int i=0;i<4;i++) cr[i]=g32(r); gskip(r,16); gbind(r); int rep=gbind(r); g64(r); g32(r); gskip(r,24); int rel=gbind(r),par=gbind(r); float c0=gf(r),c1=gf(r),c2=gf(r); int rs=g32(r); if(rs>0) gskip(r,(rs+3)&~3);
        struct node *L=lay(id); if(!L) continue;
        if(what&1){ L->x=(int)(x<0?x-0.5f:x+0.5f); L->y=(int)(y<0?y-0.5f:y+0.5f); }
        if(what&2){ L->z=z; L->rel=0; } if(what&4){ L->w=w; L->h=h; if(L->gbp){ nodes[L->gbp]->w=w; nodes[L->gbp]->h=h; } }
        if(what&8) L->a=a; if(what&0x40) L->flags=(L->flags&~mask)|(fl&mask); if(what&0x80) L->stack=st; if(what&0x100) memcpy(L->crop,cr,sizeof cr);
        if(what&0x2000) for(int i=1;i<nn;i++) if(nodes[i]->kind==HANDLE&&nodes[i]->par==id) nodes[i]->par=rep;
        if(what&0x8000){ L->rel=rel; L->z=z; } if(what&0x10000) L->par=par; if(what&0x20000){ L->cr=c0; L->cg=c1; L->cb=c2; } if(what&0x40000) freelayer(L); }
    dirty=1; }
static struct node *up(struct node *L){ return lay(L->par); }
static int hiddenl(struct node *L){ for(int d=0;L&&d<64;d++,L=up(L)) if(L->dead||(L->flags&1)) return 1; return 0; }
static void isect(int *c,int x0,int y0,int x1,int y1){ if(x0>c[0]) c[0]=x0; if(y0>c[1]) c[1]=y0; if(x1<c[2]) c[2]=x1; if(y1<c[3]) c[3]=y1; }
static void apos(struct node *L,int *ax,int *ay){ int x=0,y=0; for(int d=0;L&&d<64;d++,L=up(L)){ x+=L->x; y+=L->y; } *ax=x; *ay=y; }
/* Drawing list: one entry per visible layer, bottom to top. The picture is put together in strips of 16 rows, small enough for the processor's
 * cache, and compared with "cv" (a copy of what is on the screen). Only rows that differ are written, and the screen itself is never read. */
enum { SR=16 }; static struct item { struct node *L; struct slot *s; int c[4],ax,ay,al,solid; } *dl; static int ndl,mdl; static uint32_t *st;
static void drawself(struct node *L){ if(hiddenl(L)) return; float a=1; int c[4]={0,0,W,H},ax,ay;
    int dd=0; for(struct node *p=L;p&&dd<64;p=up(p),dd++){ a*=p->a; if(p->crop[2]>p->crop[0]&&p->crop[3]>p->crop[1]){ int px,py; apos(p,&px,&py); isect(c,px+p->crop[0],py+p->crop[1],px+p->crop[2],py+p->crop[3]); } }
    int al=(int)(a*256+0.5f); if(al<=0) return; if(al>256) al=256; apos(L,&ax,&ay); struct slot *s=0; int solid=al==256;
    if(L->color) isect(c,ax,ay,ax+L->w,ay+L->h); else { struct node *q=L->gbp?nodes[L->gbp]:0; if(!q||q->front<0) return; s=&q->s[q->front]; if(!s->px) return; isect(c,ax,ay,ax+s->w,ay+s->h); if(!((L->flags&2)||s->fmt==2||s->fmt==3||s->fmt==4)) solid=0; }
    if(c[2]<=c[0]||c[3]<=c[1]) return; if(ndl==mdl){ struct item *n=realloc(dl,(mdl+64)*sizeof *dl); if(!n) return; dl=n; mdl+=64; }
    struct item *t=&dl[ndl++]; t->L=L; t->s=s; memcpy(t->c,c,sizeof c); t->ax=ax; t->ay=ay; t->al=al; t->solid=solid; }
static void paintitem(const struct item *t,int y0,int y1){ struct node *L=t->L; struct slot *s=t->s; int al=t->al,ax=t->ax,ay=t->ay,c0=t->c[0],c2=t->c[2]; if(y0<t->c[1]) y0=t->c[1]; if(y1>t->c[3]) y1=t->c[3];
    int base=y0/SR*SR; for(int y=y0;y<y1;y++){ uint32_t *restrict d=st+(y-base)*W;
        if(L->color){ int r=L->cr*255,g=L->cg*255,b=L->cb*255; if(al==256){ uint32_t v=0xff000000|b<<16|g<<8|r; for(int x=c0;x<c2;x++) d[x]=v; continue; }
            for(int x=c0;x<c2;x++){ uint32_t o=d[x]; int dr=o&255,dg=o>>8&255,db=o>>16&255; d[x]=0xff000000|((db*(256-al)+b*al)>>8)<<16|((dg*(256-al)+g*al)>>8)<<8|((dr*(256-al)+r*al)>>8); } continue; }
        int sy=y-ay;
        if(s->fmt==4){ const uint16_t *sp=(const uint16_t*)s->px+sy*s->stride-ax; for(int x=c0;x<c2;x++){ uint32_t p=sp[x]; uint32_t r=(p>>11)*255/31,g=(p>>5&63)*255/63,b=(p&31)*255/31; uint32_t v=b<<16|g<<8|r;
                if(al<256){ uint32_t o=d[x]; v=(((o&255)*(256-al)+(v&255)*al)>>8)|((((o>>8&255)*(256-al)+(v>>8&255)*al)>>8)<<8)|((((o>>16&255)*(256-al)+(v>>16&255)*al)>>8)<<16); } d[x]=0xff000000|v; } continue; }
        const uint32_t *restrict sp=s->px+sy*s->stride-ax; if(t->solid&&s->fmt!=5){ for(int x=c0;x<c2;x++) d[x]=sp[x]|0xff000000; continue; }
        int opaque=(L->flags&2)||s->fmt==2||s->fmt==3;
        for(int x=c0;x<c2;x++){ uint32_t p=sp[x]; if(!p&&!opaque) continue; if(s->fmt==5) p=(p&0xff00ff00)|(p>>16&255)|(p&255)<<16;
            if((opaque||p>>24==255)&&al==256){ d[x]=p|0xff000000; continue; }
            int sa=opaque?255:p>>24; sa=sa*al>>8; uint32_t o=d[x],v=0; for(int sh=0;sh<24;sh+=8){ int sc=(p>>sh&255)*al>>8,dc=o>>sh&255; int t=sc+dc*(255-sa)/255; v|=(uint32_t)(t>255?255:t)<<sh; } d[x]=0xff000000|v; } } }
static int zcmp(const void *a,const void *b){ struct node *x=nodes[*(const int*)a],*y=nodes[*(const int*)b]; return x->z!=y->z?(x->z<y->z?-1:1):x->id-y->id; }
static void tree(int id,int depth){ if(depth>40) return; static int lists[41][512]; int *l=lists[depth],n=0;
    for(int i=1;i<nn&&n<512;i++){ struct node *c=nodes[i]; if(c->kind!=HANDLE||c->dead) continue; if(id?((c->par==id&&!c->rel)||c->rel==id):(!c->par&&!c->rel&&!c->stack)) l[n++]=i; }
    qsort(l,n,sizeof *l,zcmp); int k=0; for(;k<n&&nodes[l[k]]->z<0;k++) tree(l[k],depth+1); if(id) drawself(nodes[id]); for(;k<n;k++) tree(l[k],depth+1); }
/* for the log (first 60 touches): how long after a finger was lifted (a9touch notes it in /dev/.a9tap) the screen first changed, and when the last big change came */
static void react(int area){ static volatile int64_t *tap; static int64_t cur; static int n,cnt,fst,big,tries; if(!tap){ if(tries++>2000) return; int f=open("/dev/.a9tap",O_RDONLY|O_CLOEXEC); if(f<0) return; void *m=mmap(0,8,PROT_READ,MAP_SHARED,f,0); close(f); if(m==MAP_FAILED) return; tap=m; }
    int64_t t=*tap; int ms=(int)((ns()-t)/1000000); if(cur&&(t!=cur||ms>15000)){ if(n<=60) fprintf(stderr,"screen: touch %d: first change after %d ms, last big change after %d ms, %d changes\n",n,fst,big,cnt); cur=0; }
    if(!t||ms>15000) return; if(t!=cur){ cur=t; n++; cnt=0; big=0; fst=ms; } cnt++; if(area>W*H/4) big=ms; }
static void compose(void){ if(!fb) return; if(away){ lastc=ns(); return; } if(splash){ if(!appup&&ns()-firstpic<SPLASH_HOLD){ dirty=0; lastc=ns(); return; } if(appup) splash_full(); splash_stop(); splash=0; } if(!cv){ int pf=open("/dev/.a9pic",O_RDWR|O_CLOEXEC); if(pf>=0){ cv=mmap(0,W*H*4,PROT_READ|PROT_WRITE,MAP_SHARED,pf,0); close(pf); if(cv==MAP_FAILED) cv=0; } /* a9boot shows this picture again after a nap */ if(!cv) cv=malloc(W*H*4); st=malloc(W*SR*4); if(!cv||!st){ free(cv); cv=0; return; } for(int i=0;i<W*H;i++) cv[i]=0x00010203; }   /* 0x00...: never equal, so all is drawn the first time */
    ndl=0; tree(0,0); int x0=W,y0=H,x1=-1,y1=-1;
    for(int sy=0;sy<H;sy+=SR){ int ey=sy+SR>H?H:sy+SR,from=-1; for(int i=ndl-1;i>=0;i--){ struct item *t=&dl[i]; if(t->solid&&t->c[0]<=0&&t->c[2]>=W&&t->c[1]<=sy&&t->c[3]>=ey){ from=i; break; } }
        if(from<0){ for(int i=0;i<W*(ey-sy);i++) st[i]=0xffffffff; from=0; }
        for(int i=from;i<ndl;i++) if(dl[i].c[1]<ey&&dl[i].c[3]>sy) paintitem(&dl[i],sy,ey);
        for(int y=sy;y<ey;y++){ uint32_t *a=st+(y-sy)*W,*b=cv+y*W; if(!memcmp(a,b,W*4)) continue; int l=0,r=W-1; while(a[l]==b[l]) l++; while(a[r]==b[r]) r--;
            if(l<x0) x0=l; if(r>x1) x1=r; if(y<y0) y0=y; y1=y; memcpy(b+l,a+l,(r-l+1)*4); memcpy(fb+y*W+l,a+l,(r-l+1)*4); } }
    if(x1>=0){ react((x1-x0+1)*(y1-y0+1)); refresh(first?0:x0,first?0:y0,first?W:x1-x0+1,first?H:y1-y0+1,first); first=0; } dirty=0; lastc=ns(); }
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
        case 8: transaction(r); if(!oneway) i32(o,0); return 0;
        case 15: case 16: i32(o,-38); return 0;
        case 9: i32(o,1); return 0;
        case 10: i32(o,0); i32(o,0); return 0;
        case 11: i32(o,0); i32(o,1); i32(o,W); i32(o,H); fl(o,300); fl(o,300); fl(o,30); fl(o,300.0f/160); i32(o,0x100); i32(o,0); i64(o,0); i64(o,16000000); return 0; /* orientation 0, secure 1 */
        case 12: i32(o,0); return 0; case 13: i32(o,0); return 0;
        case 19: i32(o,0); return 0;
        case 21: i32(o,0); i32(o,16); fl(o,-1); fl(o,-1); fl(o,-1); i32(o,0); return 0;
        case 22: i32(o,0); i32(o,1); i32(o,0); return 0;
        case 23: i32(o,0); return 0; case 24: i32(o,0); return 0; }
    if(n->kind==CLIENT){ if(code==1){ char nm[80]; gstr8(r,nm,80); int w=g32(r),h=g32(r),f=g32(r); uint32_t fl=g32(r); int par=gbind(r); struct node *a=mknode(HANDLE),*b=mknode(GBP); if(!a||!b){ i32(o,-12); return 0; }
            a->w=b->w=w; a->h=b->h=h; strcpy(a->name,nm); strcpy(b->name,nm); a->par=par; a->gbp=b->id; b->lay=a->id; a->color=!!(fl&0x20000); a->flags=(fl&4?1:0)|(fl&0x400?2:0);
            b->dfmt=f==-1?2:(f==-2||f==-3||f<=0)?1:f; obj(o,a); obj(o,b); i32(o,0); return 0; }
        if(code==2){ struct node *L=lay(gbind(r)); if(L) freelayer(L); i32(o,0); return 0; } i32(o,0); return 0; }
    if(n->kind==GBP) return gbp(n,code,r,o);
    if(n->kind==EVENT){ if(code==1){ i32(o,1); fdo(o,n->fd[0]); i32(o,0); return 0; } if(code==2){ n->rate=g32(r); arm(); if(!oneway) i32(o,0); return 0; } if(code==3){ n->once=1; arm(); return 0; } }
    fprintf(stderr,"screen: unanswered request %u to %s%s%s\n",code,desc[n->kind],n->name[0]?" ":"",n->name); i32(o,0); return 0; }
static void reg(void){ struct P p; memset(&p,0,sizeof p); i32(&p,0); s16(&p,"android.os.IServiceManager"); s16(&p,svcname); obj(&p,sf); i32(&p,0); i32(&p,8); send_(BC_TRANSACTION,0,3,TF_ACCEPT_FDS,&p); io(0,0); }
static volatile sig_atomic_t wantdump; static void ondump(int sg){ (void)sg; wantdump=1; }
static void dumplayers(void){ FILE *f=fopen("/data/system/a9layers.txt","we"); if(!f) return; /* kill -USR1 a9screen: what is on screen and why */
    for(int i=1;i<nn;i++){ struct node *L=nodes[i]; if(L->kind!=HANDLE||L->dead) continue; struct node *q=L->gbp?nodes[L->gbp]:0; int ax,ay; apos(L,&ax,&ay);
        fprintf(f,"%d par=%d rel=%d stack=%d z=%d pos=%d,%d abs=%d,%d size=%dx%d a=%.2f flags=%x%s crop=%d,%d,%d,%d color=%d buf=%s %dx%d fmt=%d \"%s\"\n",L->id,L->par,L->rel,L->stack,L->z,L->x,L->y,ax,ay,L->w,L->h,L->a,L->flags,hiddenl(L)?" HIDDEN":"",
            L->crop[0],L->crop[1],L->crop[2],L->crop[3],L->color,q&&q->front>=0?"yes":"no",q&&q->front>=0?q->s[q->front].w:0,q&&q->front>=0?q->s[q->front].h:0,q&&q->front>=0?q->s[q->front].fmt:0,L->name); }
    fclose(f); }
int main(int c,char **v){ /* a9screen | a9screen audio|policy|keys */ int kind=c<2?SF:!strcmp(v[1],"audio")?AFLINGER:!strcmp(v[1],"policy")?APOLICY:!strcmp(v[1],"keys")?KEYS:OTHER; if(kind!=SF){ svcname=kind==AFLINGER?"media.audio_flinger":kind==APOLICY?"media.audio_policy":kind==KEYS?"android.security.keystore":v[1]; windows=1; }
    setvbuf(stderr,0,_IOLBF,0); bf=open("/dev/binder",O_RDWR|O_CLOEXEC|O_NONBLOCK); if(bf<0){ perror("binder"); return 1; } bm=mmap(0,1<<20,PROT_READ,MAP_PRIVATE|MAP_NORESERVE,bf,0); if(bm==MAP_FAILED){ perror("mmap"); return 1; } uint32_t z=0; ioctl(bf,BINDER_SET_MAX_THREADS,&z);
    timer=timerfd_create(CLOCK_MONOTONIC,TFD_CLOEXEC|TFD_NONBLOCK); signal(SIGUSR1,ondump); signal(SIGUSR2,onaway); signal(SIGWINCH,onaway); if(kind==SF){ fbopen(); splash=splash_start(); if(!splash) view(); } sf=mknode(kind); disp=mknode(DISP); uint32_t e=BC_ENTER_LOOPER; memcpy(out,&e,4); on=4; io(0,0); reg(); static uint8_t in[4096];
    for(;;){ if(wantdump){ wantdump=0; dumplayers(); } struct pollfd bq={bf,POLLIN,0}; int got=poll(&bq,1,0)>0?io(in,sizeof in):0; if(got<=0){ struct pollfd q[2]={{bf,POLLIN,0},{timer,POLLIN,0}}; int tmo=windows||live||splash?-1:400; if(dirty&&live){ int64_t w=lastc+40000000-ns(); if(w<=0){ compose(); continue; } tmo=w/1000000+1; } poll(q,2,tmo); if(!windows&&!live&&!splash) view();
            if(q[1].revents){ uint64_t x; if(read(timer,&x,8)==8){ int64_t t=ns(); for(int i=1;i<nn;i++){ struct node *v=nodes[i]; if(v->kind!=EVENT||!(v->rate||v->once)) continue; struct { uint32_t type,id; int64_t ts; uint32_t count,pad; } ev={0x7673796e,0,t,++v->seq,0}; v->once=0; send(v->fd[1],&ev,sizeof ev,MSG_DONTWAIT|MSG_NOSIGNAL); } arm(); } } continue; }
        for(int i=0;i<got;){ uint32_t c; memcpy(&c,in+i,4); i+=4; int sz=_IOC_SIZE(c); uint8_t *a=in+i; i+=sz;
            if(c==BR_TRANSACTION){ struct binder_transaction_data t; memcpy(&t,a,sizeof t); struct R r={(uint8_t*)(uintptr_t)t.data.ptr.buffer,t.data_size,0}; int id=t.target.ptr; memset(&keep,0,sizeof keep); int ow=t.flags&TF_ONE_WAY; if(id>0&&id<nn) handle(nodes[id],t.code,&r,&keep,ow); { binder_size_t *of=(void*)(uintptr_t)t.data.ptr.offsets; for(unsigned j=0;j<t.offsets_size/sizeof *of;j++){ struct flat_binder_object *f=(void*)((uint8_t*)(uintptr_t)t.data.ptr.buffer+of[j]); if(f->hdr.type==BINDER_TYPE_FD) close(f->handle); } } binder_uintptr_t b=t.data.ptr.buffer; cmd(BC_FREE_BUFFER,&b,sizeof b); if(!ow) send_(BC_REPLY,0,0,TF_ACCEPT_FDS,&keep); io(0,0); }
            else if(c==BR_INCREFS||c==BR_ACQUIRE){ cmd(c==BR_INCREFS?BC_INCREFS_DONE:BC_ACQUIRE_DONE,a,sizeof(struct binder_ptr_cookie)); io(0,0); }
            else if(c==BR_REPLY){ struct binder_transaction_data t; memcpy(&t,a,sizeof t); int32_t v=-1; if(t.data_size>=4) memcpy(&v,(void*)(uintptr_t)t.data.ptr.buffer,4); if(!ready){ ready=1; fprintf(stderr,"screen: registered (%d)\n",v); } binder_uintptr_t b=t.data.ptr.buffer; cmd(BC_FREE_BUFFER,&b,sizeof b); io(0,0); }
            else if(c==BR_FAILED_REPLY||c==BR_DEAD_REPLY){ if(!ready){ usleep(50000); reg(); } else fprintf(stderr,"screen: a reply failed\n"); } } } }
