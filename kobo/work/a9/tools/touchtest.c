/* runs on the Mac: feeds touchconv.h made-up reports of both driver styles and checks what comes out */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
enum { EV_SYN, EV_KEY, EV_REL, EV_ABS }; enum { SYN_REPORT=0, SYN_MT_REPORT=2, BTN_TOUCH=0x14a, ABS_X=0, ABS_Y=1, ABS_MT_SLOT=0x2f, ABS_MT_TOUCH_MAJOR=0x30, ABS_MT_POSITION_X=0x35, ABS_MT_POSITION_Y=0x36, ABS_MT_TRACKING_ID=0x39, ABS_MT_PRESSURE=0x3a };
#define W 1072
#define H 1448
struct ev { uint32_t sec, usec; uint16_t type, code; int32_t value; };
#include "../boot/touchconv.h"
static char got[4000]; static void f(int t,int c,int v){ struct ev e={0,0,t,c,v},o[64]; int k=tc_feed(&e,o); for(int i=0;i<k;i++){ char b[40]; if(o[i].type==EV_SYN) strcpy(b,"| "); else snprintf(b,40,"%s%d ",o[i].type==EV_KEY?"touch":o[i].code==ABS_MT_SLOT?"s":o[i].code==ABS_MT_TRACKING_ID?(o[i].value<0?"up":"id"):o[i].code==ABS_MT_POSITION_X?"x":"y",o[i].value); strcat(got,b); } }
static void reset(void){ memset(tc,0,sizeof tc); tc_slot=tc_slots=tc_a=tc_lift=tc_down=tc_single=0; tc_aid=tc_ax=tc_ay=tc_touch=tc_key=tc_sx=tc_sy=-1; tc_next=1; got[0]=0; } static int bad; static void is(const char*n,const char*w){ int ok=!strcmp(got,w); bad+=!ok; printf("%s %s\n",ok?"PASS":"FAIL",n); if(!ok) printf("  want %s\n  got  %s\n",w,got); reset(); }
#define A(c,v) f(EV_ABS,c,v)
#define SYN f(EV_SYN,SYN_REPORT,0)
#define MT f(EV_SYN,SYN_MT_REPORT,0)
int main(void){ const char*tap="s0 id1 x871 y100 touch1 | s0 x861 y110 | s0 up-1 touch0 | "; reset();
    A(ABS_MT_SLOT,0); A(ABS_MT_TRACKING_ID,7); A(ABS_MT_POSITION_X,100); A(ABS_MT_POSITION_Y,200); SYN; A(ABS_MT_POSITION_X,110); A(ABS_MT_POSITION_Y,210); SYN; A(ABS_MT_TRACKING_ID,-1); SYN; is("slots, named",tap);
    A(ABS_MT_TRACKING_ID,7); A(ABS_MT_POSITION_X,100); A(ABS_MT_POSITION_Y,200); SYN; A(ABS_MT_POSITION_X,110); A(ABS_MT_POSITION_Y,210); SYN; A(ABS_MT_TRACKING_ID,-1); SYN; is("slots, finger 0 never named",tap);
    A(ABS_MT_TRACKING_ID,7); A(ABS_MT_POSITION_X,100); A(ABS_MT_POSITION_Y,200); SYN; A(ABS_MT_TRACKING_ID,-1); SYN; A(ABS_MT_TRACKING_ID,8); SYN; A(ABS_MT_TRACKING_ID,-1); SYN; is("slots, second tap on the same spot","s0 id1 x871 y100 touch1 | s0 up-1 touch0 | s0 id2 x871 y100 touch1 | s0 up-1 touch0 | ");
    f(EV_KEY,BTN_TOUCH,1); A(ABS_MT_TRACKING_ID,0); A(ABS_MT_POSITION_X,100); A(ABS_MT_POSITION_Y,200); MT; SYN; A(ABS_MT_TRACKING_ID,0); A(ABS_MT_POSITION_X,110); A(ABS_MT_POSITION_Y,210); MT; SYN; f(EV_KEY,BTN_TOUCH,0); MT; SYN; is("no slots, lifted with BTN_TOUCH",tap);
    A(ABS_MT_POSITION_X,100); A(ABS_MT_POSITION_Y,200); MT; SYN; A(ABS_MT_POSITION_X,110); A(ABS_MT_POSITION_Y,210); MT; SYN; MT; SYN; is("no slots, lifted with an empty report",tap);
    A(ABS_MT_TRACKING_ID,1); A(ABS_MT_PRESSURE,50); A(ABS_MT_POSITION_X,100); A(ABS_MT_POSITION_Y,200); MT; SYN; A(ABS_MT_TRACKING_ID,1); A(ABS_MT_PRESSURE,40); A(ABS_MT_POSITION_X,110); A(ABS_MT_POSITION_Y,210); MT; SYN; A(ABS_MT_TRACKING_ID,1); A(ABS_MT_PRESSURE,0); A(ABS_MT_POSITION_X,110); A(ABS_MT_POSITION_Y,210); MT; SYN; is("no slots, lifted with pressure 0",tap);
    A(ABS_MT_TRACKING_ID,1); A(ABS_MT_POSITION_X,100); A(ABS_MT_POSITION_Y,200); MT; A(ABS_MT_TRACKING_ID,2); A(ABS_MT_POSITION_X,500); A(ABS_MT_POSITION_Y,600); MT; SYN; A(ABS_MT_TRACKING_ID,2); A(ABS_MT_POSITION_X,500); A(ABS_MT_POSITION_Y,600); MT; SYN; MT; SYN; is("no slots, two fingers","s0 id1 x871 y100 s1 id2 x471 y500 touch1 | s0 up-1 | s1 up-1 touch0 | ");
    A(ABS_MT_SLOT,0); A(ABS_MT_TRACKING_ID,1); A(ABS_MT_POSITION_X,100); A(ABS_MT_POSITION_Y,200); A(ABS_MT_SLOT,1); A(ABS_MT_TRACKING_ID,2); A(ABS_MT_POSITION_X,500); A(ABS_MT_POSITION_Y,600); SYN; A(ABS_MT_SLOT,0); A(ABS_MT_TRACKING_ID,-1); SYN; A(ABS_MT_SLOT,1); A(ABS_MT_TRACKING_ID,-1); SYN; is("slots, two fingers","s0 id1 x871 y100 s1 id2 x471 y500 touch1 | s0 up-1 | s1 up-1 touch0 | ");
    /* the real Kobo's driver (cyttsp5, MT_A, read from Kobo's kernel source 14 Dec): id, distance, x, y, pressure, then width / length / angle, then MT. Width is 0 for a small fingertip.
     * A lifted finger sends no MT; when the last one has left comes BTN_TOUCH 0 alone. */
#define CY(id,x,y,p,w) (A(ABS_MT_TRACKING_ID,id), A(0x3b,0), A(ABS_MT_POSITION_X,x), A(ABS_MT_POSITION_Y,y), A(ABS_MT_PRESSURE,p), A(ABS_X,x), A(ABS_Y,y), A(0x18,1024), A(ABS_MT_TOUCH_MAJOR,w), A(0x31,w), A(0x34,0), MT)
    f(EV_KEY,BTN_TOUCH,1); CY(0,100,200,60,5); SYN; CY(0,110,210,60,5); SYN; A(0x18,0); f(EV_KEY,BTN_TOUCH,0); SYN; is("real Kobo, normal finger",tap);
    f(EV_KEY,BTN_TOUCH,1); CY(0,100,200,60,0); SYN; CY(0,110,210,60,0); SYN; A(0x18,0); f(EV_KEY,BTN_TOUCH,0); SYN; is("real Kobo, width 0",tap);
    f(EV_KEY,BTN_TOUCH,1); CY(0,100,200,0,0); SYN; CY(0,110,210,0,0); SYN; A(0x18,0); f(EV_KEY,BTN_TOUCH,0); SYN; is("real Kobo, pressure and width 0",tap);
    f(EV_KEY,BTN_TOUCH,1); A(ABS_X,100); A(ABS_Y,200); SYN; A(ABS_X,110); A(ABS_Y,210); SYN; f(EV_KEY,BTN_TOUCH,0); SYN; is("real Kobo, only plain x / y",tap);
    f(EV_KEY,BTN_TOUCH,1); CY(3,100,200,60,0); SYN; A(0x18,0); f(EV_KEY,BTN_TOUCH,0); SYN; f(EV_KEY,BTN_TOUCH,1); CY(4,100,200,60,0); SYN; f(EV_KEY,BTN_TOUCH,0); SYN; is("real Kobo, two taps on one spot","s0 id1 x871 y100 touch1 | s0 up-1 touch0 | s0 id2 x871 y100 touch1 | s0 up-1 touch0 | ");
    return bad; }
