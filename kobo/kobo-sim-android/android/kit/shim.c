/* Simulator only: gives Android 9 its "ashmem" memory on a newer Linux that dropped it. */
static long sc(long n,long a,long b,long c){ register long r7 __asm__("r7")=n,r0 __asm__("r0")=a,r1 __asm__("r1")=b,r2 __asm__("r2")=c; __asm__ volatile("svc 0":"+r"(r0):"r"(r7),"r"(r1),"r"(r2):"memory"); return r0; }
#define API __attribute__((visibility("default")))
API int ashmem_create_region(const char *name,unsigned size){ long f=sc(385,(long)(name?name:"ashmem"),1,0); if(f<0) return -1; if(sc(93,f,size,0)<0){ sc(6,f,0,0); return -1; } return f; }
API int ashmem_valid(int fd){ return fd>=0; }
API int ashmem_set_prot_region(int fd,int prot){ (void)fd;(void)prot; return 0; }
API int ashmem_pin_region(int fd,unsigned o,unsigned l){ (void)fd;(void)o;(void)l; return 0; }
API int ashmem_unpin_region(int fd,unsigned o,unsigned l){ (void)fd;(void)o;(void)l; return 0; }
API int ashmem_get_size_region(int fd){ long e=sc(19,fd,0,2); sc(19,fd,0,0); return e; }
