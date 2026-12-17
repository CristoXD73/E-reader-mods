/* lockwatch NAME SECONDS : waits for a new program NAME. Whenever its main thread queues for the program's memory lock (do_page_fault / mmap / munmap in
 * state D), notes what every other thread does that is not queuing or sleeping: one of those holds the lock. Prints the totals per thread name. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <time.h>
#include <sched.h>
#include <sys/syscall.h>
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9; }
static int rd(const char*f,char*b,int n){ FILE*h=fopen(f,"r"); if(!h){ b[0]=0; return 0; } n=fread(b,1,n-1,h); fclose(h); b[n>0?n:0]=0; return n; }
static int findp(const char*w,int not){ DIR*d=opendir("/proc"); struct dirent*e; int r=0; while((e=readdir(d))){ int p=atoi(e->d_name); if(p<=0||p==not) continue; char f[64],b[200]; snprintf(f,64,"/proc/%d/cmdline",p); if(rd(f,b,200)>0&&!strcmp(b,w)) r=p; } closedir(d); return r; }
static struct { char k[90]; int n; } T[600]; static int nt;
static void add(const char*k){ int i; for(i=0;i<nt&&strcmp(T[i].k,k);i++); if(i==600) return; if(i==nt){ snprintf(T[nt++].k,90,"%s",k); } T[i].n++; }
static int cmp(const void*a,const void*b){ return ((int*)((char*)b+92))[0]-((int*)((char*)a+92))[0]; }
int main(int c,char**v){ struct sched_param sp={3}; syscall(SYS_sched_setscheduler,0,SCHED_FIFO,&sp); int old=findp(v[1],0),p; double t0=now(); while(!(p=findp(v[1],old))){ usleep(100000); if(now()-t0>60) return 1; } t0=now();
    char f[90],b[800],w[60],g[90]; int N=0,Q=0; while(now()<t0+atoi(v[2])){ usleep(120000); N++; snprintf(f,90,"/proc/%d/task/%d/stat",p,p); if(!rd(f,b,800)) break; char*x=strrchr(b,')'); if(!x||x[2]!='D') continue; snprintf(g,90,"/proc/%d/task/%d/wchan",p,p); rd(g,w,60); if(strcmp(w,"do_page_fault")&&strcmp(w,"vm_mmap_pgoff")&&strcmp(w,"SyS_munmap")&&strcmp(w,"SyS_mprotect")) continue; Q++;
        snprintf(f,90,"/proc/%d/task",p); DIR*d=opendir(f); struct dirent*e; if(!d) break; while((e=readdir(d))){ int t=atoi(e->d_name); if(t<=0||t==p) continue; snprintf(g,90,"/proc/%d/task/%d/stat",p,t); if(!rd(g,b,800)) continue; x=strrchr(b,')'); if(!x||x[2]=='S') continue; char st=x[2]; *x=0; char*n=strchr(b,'(')+1; snprintf(g,90,"/proc/%d/task/%d/wchan",p,t); rd(g,w,60); for(char*z=n;*z;z++) if(*z>='0'&&*z<='9') *z='#'; char k[90]; snprintf(k,90,"%-18s %c %s",n,st,w); add(k); } closedir(d); }
    printf("%d looks, main thread queued for the memory lock in %d\n",N,Q); for(int i=0;i<nt;i++) for(int j=i+1;j<nt;j++) if(T[j].n>T[i].n){ char tk[90]; int tn=T[i].n; memcpy(tk,T[i].k,90); T[i]=T[j]; memcpy(T[j].k,tk,90); T[j].n=tn; } for(int i=0;i<nt&&i<32;i++) printf("%5d  %s\n",T[i].n,T[i].k); }
