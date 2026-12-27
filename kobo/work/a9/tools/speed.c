/* speed : how fast the simulated processor is right now (fixed work, 5 rounds, ms each; alone and on both processors) */
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>
static double now(){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static unsigned work(void){static unsigned m[65536];unsigned x=1,i;for(i=0;i<12000000;i++){x=x*1664525+1013904223;m[x>>16]+=x;}return m[5];}
int main(void){int i;volatile unsigned s=0;printf("alone:");for(i=0;i<5;i++){double a=now();s+=work();printf(" %.0f",now()-a);}printf("\n");fflush(stdout);
  printf("both:");fflush(stdout);double a=now();if(!fork()){for(i=0;i<4;i++)s+=work();_exit(0);}for(i=0;i<4;i++)s+=work();wait(0);printf(" %.0f per round\n",(now()-a)/4);}
