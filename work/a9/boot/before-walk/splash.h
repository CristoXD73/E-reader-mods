/* splash.h : loading screen while Android starts. The character walks left and the logo appears behind him; he turns around
 * and wipes it away. Everything is text: splash_data.h holds characters, made by src/pack.py.
 *
 * Needs, from the file that includes it: W, H, fb (32-bit pixels), fbf (the screen device), 
 * and, if the reader can take the screen back meanwhile, #define SPLASH_AWAY as the flag that says so.
 *   splash_start()  once the screen is open; returns 0 if it could not start (then draw something simpler)
 *   splash_stop()   before drawing anything else; after it returns, this code never touches the screen again
 *
 *   splash_full()  Audible is there: fill the loading bar (loadbar.h) before splash_stop()
 *
 * It has its own thread, so waiting for slow e-paper never holds up the binder answers Android is waiting for.
 * Only black and white, and only the changed area is sent, so it can use the fast A2 waveform without colour processing. */
#ifndef SPLASH_AWAY
#define SPLASH_AWAY 0
#endif
#include <pthread.h>
#include "splash_data.h"
#define SPLASH_MS 115                    /* shortest time per step; slower paper just makes him walk slower */
#define SPLASH_WAVE WAVEFORM_MODE_A2     /* if A2 leaves too much shadow on the real panel, try WAVEFORM_MODE_DU */
enum { SB=W/8, SY0=3+(FL_ROW-SP_R+1)*SP_CH, SROWS=(SP_R+2)*SP_CH, SFL=(SP_R-1)*SP_CH, LX=(W-LG_C*LG_CW)/16, LY=3+50*SP_CH-LG_R*LG_CH/2-SY0, LB=LG_C*LG_CW/8 };
static struct splash { uint8_t now[SROWS][SB],old[SROWS][SB],logo[LG_R*LG_CH][LB],cell[SP_R*SP_C]; } *sp;     /* 1 bit per dot */
static pthread_mutex_t sp_lock=PTHREAD_MUTEX_INITIALIZER; static int sp_off_now=1;
static void sp_un(const unsigned char *d,uint8_t *o,int n){ while(n>0){ int k=d[0]; if(k>n) k=n; memset(o,d[1],k); o+=k; n-=k; d+=2; } }
static int sp_send(int x,int y,int w,int h,int wave,int full){ static int mk=40000; struct hwtcon_update_data u; memset(&u,0,sizeof u); u.update_region.left=x; u.update_region.top=y; u.update_region.width=w; u.update_region.height=h;
    u.waveform_mode=wave; u.update_mode=full?UPDATE_MODE_FULL:UPDATE_MODE_PARTIAL; u.update_marker=++mk; u.flags=HWTCON_FLAG_CFA_SKIP; return ioctl(fbf,HWTCON_SEND_UPDATE,&u)<0?0:mk; }
#include "loadbar.h"
static void sp_logo(void){ static uint8_t t[LG_R*LG_C]; sp_un(lg_data,t,sizeof t); for(int r=0;r<LG_R;r++) for(int c=0;c<LG_C;c++) for(int j=0;j<LG_CH;j++){ int b=lg_font[t[r*LG_C+c]*LG_CH+j]; for(int i=0;i<LG_CW;i++) if(b>>i&1){ int x=c*LG_CW+i; sp->logo[r*LG_CH+j][x>>3]|=1<<(x&7); } } }
static void sp_compose(int n){ static uint8_t fl[3*SB]; static int have; if(!have){ sp_un(fl_data,fl,sizeof fl); have=1; } int pose=sp_seq[n].pose,mid=sp_seq[n].mid; memset(sp->now,0,sizeof sp->now);
    for(int r=0;r<3;r++) for(int j=0;j<SP_CH;j++) for(int c=0;c<SB;c++) sp->now[SFL+r*SP_CH+j][c]=sp_font[fl[r*SB+c]*SP_CH+j];
    if(pose==255) return;                                                                      /* between laps: only the ground */
    for(int r=0;r<LG_R;r++){ uint8_t m[LB]={0}; int any=0; for(int c=0;c<LG_C;c++) if(mid+10<lg_thr[r*LG_C+c]){ any=1; for(int x=c*LG_CW;x<(c+1)*LG_CW;x++) m[x>>3]|=1<<(x&7); }
        if(any) for(int j=0;j<LG_CH;j++) for(int i=0;i<LB;i++) sp->now[LY+r*LG_CH+j][LX+i]|=sp->logo[r*LG_CH+j][i]&m[i]; }
    sp_un(sp_data+sp_off[pose],sp->cell,SP_R*SP_C); int x0=mid-SP_C/2;
    for(int r=0;r<SP_R;r++) for(int c=0;c<SP_C;c++){ int v=sp->cell[r*SP_C+c],x=x0+c; if(!(v&128)||x<0||x>=SB) continue; for(int j=0;j<SP_CH;j++) sp->now[r*SP_CH+j][x]=sp_font[(v&127)*SP_CH+j]; } }
static int sp_show(int n){ int l=SB,r=-1,t=-1,b=-1; sp_compose(n);                           /* write only what changed, then refresh that box */
    for(int y=0;y<SROWS;y++){ uint8_t *a=sp->now[y],*o=sp->old[y]; if(!memcmp(a,o,SB)) continue; if(t<0) t=y; b=y; for(int c=0;c<SB;c++) if(a[c]!=o[c]){ if(c<l) l=c; if(c>r) r=c; uint32_t *d=fb+(size_t)(SY0+y)*W+c*8; for(int i=0;i<8;i++) d[i]=a[c]>>i&1?0xff000000:0xffffffff; o[c]=a[c]; } }
    return t<0?0:sp_send(l*8,SY0+t,(r-l+1)*8,b-t+1,SPLASH_WAVE,0); }
static void sp_blank(void){ for(size_t i=0;i<(size_t)W*H;i++) fb[i]=0xffffffff; memset(sp->old,0,sizeof sp->old); memset(lb.old,0,sizeof lb.old); }
static int64_t sp_ms(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000; }
static void *sp_run(void *arg){ (void)arg; int n=0,was=1; int64_t next=sp_ms();               /* was: the screen needs a clean start */
    for(;;){ int mk=0; pthread_mutex_lock(&sp_lock); if(sp_off_now) break;
        if(SPLASH_AWAY) was=1; else { if(was){ int b[4]; sp_blank(); lb_draw(lb_now(sp_ms()),b); mk=sp_send(0,0,W,H,WAVEFORM_MODE_GC16,1); was=0; } else { mk=sp_show(n); if(++n==SP_FRAMES){ n=0; mk=sp_send(0,0,W,H,WAVEFORM_MODE_GC16,1); } int m=lb_show(lb_now(sp_ms())); if(!mk) mk=m; } }   /* a lap ends on empty paper: clean off the shadows there */
        pthread_mutex_unlock(&sp_lock); if(mk){ struct hwtcon_update_marker_data m={mk,0}; ioctl(fbf,HWTCON_WAIT_FOR_UPDATE_COMPLETE,&m); }
        next+=SPLASH_MS; int64_t d=next-sp_ms(); if(d<=0) next=sp_ms(); else usleep(d*1000); }
    munmap(sp,sizeof *sp); sp=0; pthread_mutex_unlock(&sp_lock); return 0; }
static int splash_start(void){ if(!fb||fbf<0) return 0; sp=mmap(0,sizeof *sp,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); if(sp==MAP_FAILED){ sp=0; return 0; } sp_logo(); sp_off_now=0;
    sigset_t all,was; sigfillset(&all); pthread_sigmask(SIG_SETMASK,&all,&was); pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a,65536); pthread_attr_setdetachstate(&a,PTHREAD_CREATE_DETACHED); pthread_t t; int bad=pthread_create(&t,&a,sp_run,0); pthread_sigmask(SIG_SETMASK,&was,0);    /* signals stay with the main thread */
    if(bad){ munmap(sp,sizeof *sp); sp=0; sp_off_now=1; } return !bad; }
static void splash_full(void){ pthread_mutex_lock(&sp_lock); if(!sp_off_now&&!(SPLASH_AWAY)) lb_show(100); pthread_mutex_unlock(&sp_lock); }
static void splash_stop(void){ pthread_mutex_lock(&sp_lock); sp_off_now=1; pthread_mutex_unlock(&sp_lock); }
