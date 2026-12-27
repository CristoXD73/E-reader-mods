/* bye.h : leaving Android. Kobo's reader needs a few seconds to get back on its feet; meanwhile the character falls on his face (bye_data.h, made by
 * work/a9/bye/pack.py). His own process, so that it plays on while a9boot stops Android: bye_play() draws until a9boot sends SIGTERM, at least BY_MIN frames.
 * Black and white and only what changed, so the fast A2 waveform does it, like splash.h. */
#include "bye_data.h"
enum { BY_MS=110, BY_LOOP=15, BY_MIN=20 };      /* from BY_LOOP on he lies there seeing stars: that part repeats for as long as it takes */
static int bye_send(int fd,int x,int y,int w,int h,int wave,int full){ static int mk=60000; struct hwtcon_update_data u; memset(&u,0,sizeof u); u.update_region.left=x; u.update_region.top=y; u.update_region.width=w; u.update_region.height=h;
    u.waveform_mode=wave; u.update_mode=full?UPDATE_MODE_FULL:UPDATE_MODE_PARTIAL; u.update_marker=++mk; u.flags=HWTCON_FLAG_CFA_SKIP; return ioctl(fd,HWTCON_SEND_UPDATE,&u)<0?0:mk; }
static void bye_cell(uint32_t *fb,int r,int c,int ch){ for(int j=0;j<BY_CH;j++){ int b=by_font[ch*BY_CH+j]; uint32_t *d=fb+(size_t)(BY_Y+r*BY_CH+j)*1072+c*BY_CW; for(int i=0;i<BY_CW;i++) d[i]=b>>i&1?0xff000000:0xffffffff; } }
static void bye_page(int n,uint8_t *o){ const unsigned char *d=by_data+by_off[n]; for(int k=0;k<BY_C*BY_R;d+=2){ memset(o+k,d[1],d[0]); k+=d[0]; } }
static uint8_t bye_was[BY_C*BY_R+256],bye_is[BY_C*BY_R+256];
static void bye_warm(void){ memset(bye_was,1,sizeof bye_was); memset(bye_is,1,sizeof bye_is); }   /* have the memory now */
static void bye_play(int fd,uint32_t *fb){ uint8_t *was=bye_was,*is=bye_is; double next=now(); int n=0;
    for(int k=0;k<600;k++){ bye_page(n,is); int mk=0,l=BY_C,r=-1,t=-1,b=0,all=!k;
        if(k==1) for(int i=0;i<1072*BY_Y&&!all;i++) if(fb[i]!=0xffffffff) all=1;               /* Audible was still drawing when he came on: once more, clean */
        if(all){ for(int i=0;i<1072*1448;i++) fb[i]=0xffffffff; memset(was,0,sizeof bye_was); }
        for(int i=0;i<BY_C*BY_R;i++) if(is[i]!=was[i]){ int y=i/BY_C,x=i%BY_C; bye_cell(fb,y,x,is[i]); was[i]=is[i]; if(t<0) t=y; b=y; if(x<l) l=x; if(x>r) r=x; }
        if(all) mk=bye_send(fd,0,0,1072,1448,WAVEFORM_MODE_GC16,1); else if(t>=0) mk=bye_send(fd,l*BY_CW,BY_Y+t*BY_CH,(r-l+1)*BY_CW,(b-t+1)*BY_CH,WAVEFORM_MODE_A2,0);
        if(!k) say("nap: farewell on the screen after %.2f s",now()-byeat); if(mk){ struct hwtcon_update_marker_data m={mk,0}; ioctl(fd,HWTCON_WAIT_FOR_UPDATE_COMPLETE,&m); } if(!k) say("nap: first picture done after %.2f s",now()-byeat);
        sigset_t p; if(k>=BY_MIN&&!sigpending(&p)&&sigismember(&p,SIGTERM)) return;
        if(getppid()==1) return;
        next+=BY_MS/1000.0; double d=next-now(); if(d<=0) next=now(); else usleep((useconds_t)(d*1e6)); if(++n==BY_FRAMES) n=BY_LOOP; } }
