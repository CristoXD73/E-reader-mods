/* hog MB : holds that much memory, locked, so the simulator has as little free as the real Kobo */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdio.h>
#include <sys/mman.h>
int main(int c,char**v){ size_t n=atoi(v[1])*1048576UL; char*p=mmap(0,n,3,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); if(p==MAP_FAILED||mlock(p,n)) { perror("hog"); return 1; } memset(p,1,n); printf("holding %s MB\n",v[1]); fflush(stdout); for(;;) pause(); }
