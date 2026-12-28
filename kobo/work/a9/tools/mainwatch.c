/* mainwatch NAME SECONDS : waits for a new program NAME, then looks 20 times a second what its main thread does. Per second: running, waiting for a
 * processor (schedstat), waiting for disk/memory (D), sleeping (with the kernel function), pages loaded from disk, and how many tasks want a processor. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <time.h>
#include <sched.h>
#include <sys/syscall.h>
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9; }
static int rd(const char*f,char*b,int n){ FILE*h=fopen(f,"r"); if(!h) return 0; n=fread(b,1,n-1,h); fclose(h); b[n>0?n:0]=0; return n; }
static int findp(const char*w,int not){ DIR*d=opendir("/proc"); struct dirent*e; int r=0; while((e=readdir(d))){ int p=atoi(e->d_name); if(p<=0||p==not) continue; char f[64],b[200]; snprintf(f,64,"/proc/%d/cmdline",p); if(rd(f,b,200)>0&&!strcmp(b,w)) r=p; } closedir(d); return r; }
int main(int c,char**v){ struct sched_param sp={3}; syscall(SYS_sched_setscheduler,0,SCHED_FIFO,&sp); int old=findp(v[1],0),p; printf("watching\n"); fflush(stdout); double t0=now(); while(!(p=findp(v[1],old))){ usleep(100000); if(now()-t0>60) return 1; } t0=now();
    char f[80],b[800]; unsigned long long run0=0,wait0=0,run,wait; unsigned long mf0=0,mf; printf("  s  running wait-cpu  disk sleep  loads tasks  mostly in\n");
    for(int s=0;s<atoi(v[2]);s++){ int D=0,S=0,N=0,q=0; char wn[40][40]; int wc[40]={0},nw=0; while(now()<t0+s+1){ usleep(50000); N++; snprintf(f,80,"/proc/%d/task/%d/stat",p,p); if(!rd(f,b,800)) return 0; char*x=strrchr(b,')')+2; char st=*x; if(st=='D') D++; if(st=='S') S++; rd("/proc/loadavg",f,80); char*y=strchr(f,'/'); if(y){ while(y>f&&y[-1]!=' ') y--; q+=atoi(y); }
            if(st!='R'){ char g[80],w[40]=""; snprintf(g,80,"/proc/%d/task/%d/wchan",p,p); rd(g,w,40); int i; for(i=0;i<nw&&strcmp(wn[i],w);i++); if(i<40){ if(i==nw){ strcpy(wn[nw++],w); } wc[i]++; } } }
        snprintf(f,80,"/proc/%d/task/%d/schedstat",p,p); rd(f,b,800); sscanf(b,"%llu %llu",&run,&wait); snprintf(f,80,"/proc/%d/task/%d/stat",p,p); if(!rd(f,b,800)) return 0; sscanf(strrchr(b,')')+2,"%*c %*d %*d %*d %*d %*d %*u %*u %*u %lu",&mf); int m=0; for(int i=1;i<nw;i++) if(wc[i]>wc[m]) m=i;
        printf("%3d  %5.0f%% %6.0f%% %4d%% %4d%% %6lu %4.1f  %s\n",s,(run-run0)/1e7,(wait-wait0)/1e7,D*100/(N?N:1),S*100/(N?N:1),mf-mf0,(double)q/(N?N:1),nw?wn[m]:""); fflush(stdout); run0=run; wait0=wait; mf0=mf; } }
