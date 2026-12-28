"""patch_kobogfx.py FILE : Android measures the exact memory use (PSS) of its apps over and over: 66 times during one start. This kernel has to walk through
all memory of the app for it, and the app cannot get or give back memory meanwhile. Android skips the measurement when the file cannot be opened (PSS 0 is ignored)."""
import sys; p=sys.argv[1]; s=open(p).read(); assert 'smaps' not in s
s+='''
/* no PSS measurements of OTHER programs: /proc/PID/smaps "cannot be opened" (libandroid_runtime uses fopen; a program may still read its own) */
extern __attribute__((visibility("default"))) void *fopen(const char *p, const char *m) {
    static void *(*real)(const char *, const char *);
    if (p && p[0] == '/' && p[1] == 'p' && p[2] == 'r' && p[3] == 'o' && p[4] == 'c' && p[5] == '/' && p[6] >= '1' && p[6] <= '9') {
        const char *q = p + 6; long n = 0; while (*q >= '0' && *q <= '9') n = n * 10 + *q++ - '0';
        if (q[0] == '/' && q[1] == 's' && q[2] == 'm' && q[3] == 'a' && q[4] == 'p' && q[5] == 's' && n != sc6(20 /* getpid */, 0, 0, 0, 0, 0, 0)) return 0;
    }
    if (!real) { void *h = dlopen("libc.so", 4); real = h ? dlsym(h, "fopen") : 0; if (!real) real = dlsym((void *)0xfffffffe, "fopen"); }
    return real ? real(p, m) : 0;
}
'''
open(p,'w').write(s)
