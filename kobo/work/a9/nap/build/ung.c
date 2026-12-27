#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
int main(int c,char**v){ int pid=atoi(v[1]),st; if(ptrace(PTRACE_ATTACH,pid,0,0)){ perror("attach"); return 1; } waitpid(pid,&st,__WALL); printf("stop %x\n",st); unsigned long was[18],r[18]; ptrace(PTRACE_GETREGS,pid,0,was); for(int i=0;i<18;i++) printf("%lx ",was[i]); puts(""); unsigned long at=0; int thumb=was[16]>>5&1;
 for(int o=0;o<=8&&!at;o+=2){ errno=0; unsigned long a=was[15]-o,w=ptrace(PTRACE_PEEKTEXT,pid,(void*)(a&~3UL),0); if(errno) continue; if(thumb){ if((w>>((a&2)*8)&0xffff)==0xdf00) at=a; } else if(!(a&3)&&w==0xef000000) at=a; } printf("thumb %d at %lx\n",thumb,at);
 for(int i=2;i<c;i++){ memcpy(r,was,sizeof r); r[0]=atoi(v[i]); r[1]=0x40044590; r[2]=0; r[7]=54; r[12]=0; r[15]=at; r[17]=-1; ptrace(PTRACE_SETREGS,pid,0,r);
   for(int k=0;k<10;k++){ int e=ptrace(PTRACE_SYSCALL,pid,0,0); int w=waitpid(pid,&st,__WALL); ptrace(PTRACE_GETREGS,pid,0,r); printf("fd %s k %d: e %d w %d st %x r0 %ld r7 %ld pc %lx ip %lx\n",v[i],k,e,w,st,(long)r[0],r[7],r[15],r[12]); if((WSTOPSIG(st)&0x7f)!=SIGTRAP||r[12]!=1||r[7]!=54||r[15]==at) continue; break; } }
 ptrace(PTRACE_SETREGS,pid,0,was); ptrace(PTRACE_DETACH,pid,0,(void*)SIGSTOP); return 0; }
