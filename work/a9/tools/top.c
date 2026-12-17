/* top SECONDS [N] : processor time per thread, all programs (light: one pass over /proc at start and end) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <time.h>
static struct e { int p,t; long u,s; } a[6000]; static int na; struct r { int p,t; long u,s; char c[20],g[20]; } b[6000]; static int nb;
static int rd(int p,int t,long*u,long*s,char*c){ char f[64],l[600]; snprintf(f,64,"/proc/%d/task/%d/stat",p,t); FILE*h=fopen(f,"r"); if(!h) return 0; int n=fread(l,1,599,h); fclose(h); if(n<=0) return 0; l[n]=0; char*x=strchr(l,'('),*y=strrchr(l,')'); if(!x||!y) return 0; int k=y-x-1; if(k>19)k=19; memcpy(c,x+1,k); c[k]=0; return sscanf(y+2,"%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %ld %ld",u,s)==2; }
static void scan(int second){ DIR*d=opendir("/proc"); struct dirent*e; while((e=readdir(d))){ int p=atoi(e->d_name); if(p<=0) continue; char f[64],g[20]=""; long gu,gs; rd(p,p,&gu,&gs,g); snprintf(f,64,"/proc/%d/task",p); DIR*q=opendir(f); if(!q) continue; struct dirent*x; while((x=readdir(q))){ int t=atoi(x->d_name); long u,s; char c[20]; if(t<=0||!rd(p,t,&u,&s,c)) continue;
      if(!second){ if(na<6000) a[na++]=(struct e){p,t,u,s}; } else { long ou=0,os=0; for(int i=0;i<na;i++) if(a[i].t==t){ ou=a[i].u; os=a[i].s; break; } if(u-ou+s-os>0&&nb<6000){ struct r*z=&b[nb++]; z->p=p; z->t=t; z->u=u-ou; z->s=s-os; strcpy(z->c,c); strcpy(z->g,g); } } } closedir(q); } closedir(d); }
static int cmp(const void*x,const void*y){ const struct r*p=x,*q=y; return (q->u+q->s)-(p->u+p->s); }
int main(int c,char**v){ int n=c>2?atoi(v[2]):25; struct timespec t0,t1; scan(0); clock_gettime(CLOCK_MONOTONIC,&t0); sleep(atoi(v[1])); scan(1); clock_gettime(CLOCK_MONOTONIC,&t1); qsort(b,nb,sizeof*b,cmp); long tot=0; for(int i=0;i<nb;i++) tot+=b[i].u+b[i].s; double w=t1.tv_sec-t0.tv_sec+(t1.tv_nsec-t0.tv_nsec)/1e9; printf("%.1f s, %.0f%% of 2 processors busy\n",w,tot/w/2);
  for(int i=0;i<nb&&i<n;i++) printf("%5.1f%% (user %ld kernel %ld) %d %s / %s\n",(b[i].u+b[i].s)/w,b[i].u,b[i].s,b[i].t,b[i].g,b[i].c); }
