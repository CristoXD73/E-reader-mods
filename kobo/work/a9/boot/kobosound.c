/* kobosound: takes the sound Android's driver (audio.primary.default.so) produces and passes it on.
 *   kobosound tcp HOST PORT    simulator: to bin/sound on the Mac
 *   kobosound none             nowhere, in real time
 * Sound format: 48 kHz, stereo, 16-bit. One Android at a time. Falls back to "none" while the other side is not there. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
static long long now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000000000LL+t.tv_nsec; }
static int dial(const char*h,int p){ int s=socket(AF_INET,SOCK_STREAM|SOCK_CLOEXEC,0),z=32768,one=1; struct timeval tv={1,0}; setsockopt(s,SOL_SOCKET,SO_SNDBUF,&z,4); setsockopt(s,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv); setsockopt(s,IPPROTO_TCP,TCP_NODELAY,&one,4);
    struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(p)}; inet_pton(AF_INET,h,&a.sin_addr); if(connect(s,(void*)&a,sizeof a)){ close(s); return -1; } return s; }
int main(int c,char**v){ signal(SIGPIPE,SIG_IGN); int tcp=c>3&&!strcmp(v[1],"tcp"); int l=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0); struct sockaddr_un a={.sun_family=AF_UNIX}; memcpy(a.sun_path+1,"kobo-sound",10);
    if(bind(l,(void*)&a,13)&&errno==EADDRINUSE){ fprintf(stderr,"kobosound: the Bluetooth program outside Android plays the sound\n"); for(;;) pause(); }   /* the real Kobo: kobosound-bt */
    if(listen(l,2)){ perror("kobosound"); return 1; } fprintf(stderr,"kobosound: ready (%s)\n",tcp?"to the Mac":"silent");
    static char b[16384]; for(;;){ int s=accept4(l,0,0,SOCK_CLOEXEC); if(s<0) continue; int z=16384; setsockopt(s,SOL_SOCKET,SO_RCVBUF,&z,4); int o=tcp?dial(v[2],atoi(v[3])):-1; long long next=now(),total=0,t0=next; fprintf(stderr,"kobosound: playing%s\n",o<0?" to nobody":"");
        for(;;){ int n=read(s,b,sizeof b); if(n<=0) break; total+=n; if(o>=0){ int k=0; while(k<n){ int r=send(o,b+k,n-k,0); if(r<=0){ if(r<0&&errno==EINTR) continue; close(o); o=-1; next=now(); fprintf(stderr,"kobosound: the other side left\n"); break; } k+=r; } }
            { next+=n*1000000000LL/192000; long long d=next-now()-(o>=0?150000000LL:0); /* keep the Mac only 0.15 s ahead, so pause reacts at once */ if(d>0){ struct timespec t={d/1000000000,d%1000000000}; nanosleep(&t,0); } else if(d<-500000000LL) next=now(); } }
        close(s); if(o>=0) close(o); fprintf(stderr,"kobosound: stopped after %.1f s of sound in %.1f s\n",total/192000.0,(now()-t0)/1e9); } }
