/* loadbar.h : "LOADING ANDROID", a bar and a number above the walking character, in the logo's own small characters (6 x 10).
 * The bar follows the real steps in steps.h. Between two steps it moves on at the speed measured so far, but it never passes a step that has not happened,
 * so it can slow down, never lie. 100% is shown only when Audible is on the screen. */
#include "steps.h"
#include "loadbar_data.h"
enum { BC=149, BR=15, BN=98, BX=(W-BC*LG_CW)/2, BY=72 };                                     /* columns, rows, length of the bar, place */
static struct { char old[BR][BC]; int fd,p,next; float d,t,rate; int64_t t0; } lb={.fd=-1};
static void lb_step(int p,float s){ if(p<=lb.p||p>=100) return; lb.p=p; lb.t=s; lb.rate=p/(s<1?1:s); if(lb.rate>4) lb.rate=4; if(lb.rate<.25f) lb.rate=.25f; }
static void lb_read(float s){ char b[512]; int n; static char l[8]; static int k; if(lb.fd<0) lb.fd=open("/dev/a9status",O_RDONLY|O_CLOEXEC); if(lb.fd<0) return;
    while((n=read(lb.fd,b,sizeof b))>0) for(int i=0;i<n;i++){ if(b[i]=='\n') k=0; else if(k<7){ if(b[i]==' '){ l[k]=0; lb_step(atoi(l),s); k=7; } else l[k++]=b[i]; } } }   /* lines are "percent text" */
static float lb_now(int64_t ms){ if(!lb.t0){ lb.t0=ms-1500; lb.rate=1; } float s=(ms-lb.t0)/1000.f; lb_read(s); int nx=100; for(unsigned i=0;i<sizeof STEPS/sizeof*STEPS;i++) if(STEPS[i].p>lb.p){ nx=STEPS[i].p; break; }
    float gap=nx-lb.p,x=(s-lb.t)*lb.rate/gap,f=x<.8f?x:.8f+.18f*((x-.8f)/(.18f+x-.8f)),d=lb.p+gap*f; if(d>99) d=99; if(d>lb.d) lb.d+=d-lb.d>1?1:d-lb.d; return lb.d; }
static void lb_put(char g[BR][BC],int r,int c,const char *s){ for(;*s&&c<BC;s++,c++) if(*s!=' ') g[r][c]=*s; }
/* Puts the changed characters on the screen; returns 1 and the changed box, or 0 */
static int lb_draw(float pct,int *bx){ char g[BR][BC],n[8]; memset(g,' ',sizeof g); for(int r=0;r<7;r++) lb_put(g,r,0,lb_ban[r]);
    float k=pct*BN/100; int f=k; if(f>BN) f=BN; for(int c=0;c<BN;c++){ int on=c<f; g[9][c+1]=on?'_':','; g[13][c+1]=on?'"':'\''; for(int r=10;r<13;r++) g[r][c+1]=on?'@':c>f?'!':"!;ia"[(int)((k-f)*4)&3]; }
    for(int r=10;r<13;r++){ g[r][0]='['; g[r][BN+1]=']'; }
    snprintf(n,sizeof n,"%d%%",(int)pct); int w=0; for(char *q=n;*q;q++) w+=lb_dw[*q=='%'?10:*q-'0']; int x=BC-w; for(char *q=n;*q;q++){ int i=*q=='%'?10:*q-'0'; for(int r=0;r<7;r++) lb_put(g,8+r,x,lb_dig[i][r]); x+=lb_dw[i]; }
    int c0=BC,c1=-1,r0=BR,r1=-1; for(int r=0;r<BR;r++) for(int c=0;c<BC;c++) if(g[r][c]!=lb.old[r][c]){ lb.old[r][c]=g[r][c]; if(c<c0) c0=c; if(c>c1) c1=c; if(r<r0) r0=r; r1=r;
        const unsigned char *a=lg_font+(g[r][c]-32)*LG_CH; for(int j=0;j<LG_CH;j++){ uint32_t *d=fb+(size_t)(BY+r*LG_CH+j)*W+BX+c*LG_CW; for(int i=0;i<LG_CW;i++) d[i]=a[j]>>i&1?0xff000000:0xffffffff; } }
    if(c1<0) return 0; bx[0]=BX+c0*LG_CW; bx[1]=BY+r0*LG_CH; bx[2]=(c1-c0+1)*LG_CW; bx[3]=(r1-r0+1)*LG_CH; return 1; }
static int lb_show(float pct){ int b[4]; return lb_draw(pct,b)?sp_send(b[0],b[1],b[2],b[3],SPLASH_WAVE,0):0; }
