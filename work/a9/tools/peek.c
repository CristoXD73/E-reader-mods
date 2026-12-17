/* peek PID [TID] [WORDS]: where is this thread? prints code addresses found on its stack as library+offset (no debugger needed) */
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
static struct { unsigned s,e,o; char n[100]; } m[4096]; static int nm;
static void show(unsigned a){ for(int i=0;i<nm;i++) if(a>=m[i].s&&a<m[i].e){ printf("%s 0x%x\n",m[i].n,a-m[i].s+m[i].o); return; } }
int main(int c,char**v){ int p=atoi(v[1]),t=c>2?atoi(v[2]):p,n=c>3?atoi(v[3]):600; char f[80],l[512]; snprintf(f,80,"/proc/%d/maps",p); FILE*q=fopen(f,"r");
    while(q&&fgets(l,512,q)){ char r[8],nn[300]=""; unsigned s,e,o; if(sscanf(l,"%x-%x %7s %x %*s %*s %299s",&s,&e,r,&o,nn)>=4&&r[2]=='x'&&nm<4096){ m[nm].s=s; m[nm].e=e; m[nm].o=o; char*b=strrchr(nn,'/'); snprintf(m[nm].n,100,"%s",b?b+1:nn); nm++; } }
    snprintf(f,80,"/proc/%d/task/%d/syscall",p,t); q=fopen(f,"r"); if(!q||!fgets(l,512,q)) return 1; printf("syscall %s",l); char*sp=strstr(l,"0x"),*w[12]; int k=0; for(char*x=strtok(l," \n");x&&k<12;x=strtok(0," \n")) w[k++]=x; (void)sp; if(k<3) return 1;
    unsigned s=strtoul(w[k-2],0,0),pc=strtoul(w[k-1],0,0); show(pc); snprintf(f,80,"/proc/%d/mem",p); int h=open(f,O_RDONLY); unsigned b[4096]; if(n>4096) n=4096; int g=pread(h,b,n*4,s); for(int i=0;i<g/4;i++) show(b[i]); return 0; }
