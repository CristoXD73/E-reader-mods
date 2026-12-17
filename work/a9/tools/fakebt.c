/* fakebt : plays the part of Kobo's Bluetooth service for its sound driver (/tmp/audio.a2dp_ctrl and _data). Answers every command with "fine",
 * takes the sound in real time, stores nothing: prints every 2 s how many seconds of sound came, how loud, and how many gaps. Simulator only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <poll.h>
#include <time.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sched.h>
#include <sys/syscall.h>
#include <sys/ioctl.h>
static long long now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000000000LL+t.tv_nsec; }
static int lis(const char*n){ unlink(n); int s=socket(AF_UNIX,SOCK_STREAM,0); struct sockaddr_un a={.sun_family=AF_UNIX}; strcpy(a.sun_path,n); if(bind(s,(void*)&a,sizeof a)||listen(s,2)) perror(n); return s; }
int main(void){ struct sched_param sp={10}; if(syscall(SYS_sched_setscheduler,0,SCHED_FIFO,&sp)) perror("priority"); /* as the real Bluetooth service does */ signal(SIGPIPE,SIG_IGN); setvbuf(stdout,0,_IOLBF,0); int cl=lis("/tmp/audio.a2dp_ctrl"),dl=lis("/tmp/audio.a2dp_data"),c=-1,d=-1; long long due=0,tot=0,rep=now(); int gaps=0,peak=0; long long said=-1; static short b[1792];
    for(;;){ long long t=now(); struct pollfd p[4]={{cl,POLLIN,0},{dl,POLLIN,0},{c,POLLIN,0},{d>=0&&t>=due?d:-1,POLLIN,0}}; poll(p,4,5);
        if(p[0].revents){ if(c>=0) close(c); c=accept(cl,0,0); printf("control line open\n"); } else if(p[2].revents){ unsigned char k[16]; int n=read(c,k,sizeof k); if(n<=0){ close(c); c=-1; printf("control line closed\n"); } else for(int i=0;i<n;i++){ unsigned char ok=0; printf("command %d\n",k[i]); write(c,&ok,1); } }
        if(p[1].revents){ if(d>=0) close(d); d=accept(dl,0,0); due=0; printf("sound line open\n"); }
        else if(p[3].revents){ long long late=due?now()-due:0; int q=0; ioctl(d,FIONREAD,&q); int n=read(d,b,sizeof b); if(n<=0){ close(d); d=-1; printf("sound line closed after %.1f s of sound, %d gaps\n",tot/192000.0,gaps); continue; } t=now(); if(due&&t-due>20000000LL){ gaps++; printf("gap: %lld ms late, %d ms of sound was waiting\n",late/1000000,q/192); due=t; } if(!due) due=t; due+=n*1000000000LL/192000; tot+=n; for(int i=0;i<n/2;i++){ int v=abs(b[i]); if(v>peak) peak=v; } }
        if(now()-rep>2000000000LL){ rep=now(); if((peak||d>=0)&&tot/1920000!=said) printf("%.1f s of sound, loudest %d, %d gaps\n",tot/192000.0,peak,gaps), said=tot/1920000, peak=0; } } }
