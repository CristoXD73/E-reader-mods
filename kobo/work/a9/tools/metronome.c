/* metronome SECONDS : wakes every 10 ms at the highest priority (FIFO 98) and counts how late that is. Lateness here = the simulator (or the kernel) itself. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sched.h>
#include <unistd.h>
#include <sys/syscall.h>
int main(int c,char**v){ struct sched_param sp={98}; int r=syscall(SYS_sched_setscheduler,0,SCHED_FIFO,&sp); struct timespec t,n; clock_gettime(CLOCK_MONOTONIC,&t); int N=atoi(v[1])*100,a=0,b=0,d=0; double worst=0,sum=0;
    for(int i=0;i<N;i++){ t.tv_nsec+=10000000; if(t.tv_nsec>=1000000000){ t.tv_nsec-=1000000000; t.tv_sec++; } clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&t,0); clock_gettime(CLOCK_MONOTONIC,&n); double l=(n.tv_sec-t.tv_sec)*1e3+(n.tv_nsec-t.tv_nsec)/1e6; sum+=l; if(l>worst) worst=l; if(l>5) a++; if(l>20) b++; if(l>50) d++; if(l>100) t=n; }
    printf("%s, %d beats: average %.1f ms late, worst %.0f ms; over 5 ms: %d, over 20 ms: %d, over 50 ms: %d\n",r?"NOT real-time":"real-time",N,sum/N,worst,a,b,d); }
