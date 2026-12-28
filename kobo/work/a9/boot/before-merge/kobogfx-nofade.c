/* kobogfx: lets Android draw without a graphics chip.
 * Loaded into every Android process (LD_PRELOAD). It replaces Android's "GraphicBufferMapper" and
 * "GraphicBufferAllocator", which normally talk to the chip's driver, with plain shared memory:
 * a picture buffer is one memory file (memfd) plus a few numbers. a9screen hands these out and reads them.
 * No C library: it runs inside Android's own (bionic) processes, so it only makes raw system calls. */
#include <stdint.h>
#include <stddef.h>
#define X __attribute__((visibility("default")))
typedef struct { int version, numFds, numInts; int data[]; } nh; /* Android's native_handle */
typedef struct { int32_t l, t, r, b; } rect;
#define MAGIC 0x4b4f424f /* "KOBO" */
#define NI 4             /* sent ints: magic, size, stride, format.  data[5] (not sent) = where it is mapped here */
static long sc6(long n, long a, long b, long c, long d, long e, long f) {
    register long r0 __asm__("r0") = a, r1 __asm__("r1") = b, r2 __asm__("r2") = c, r3 __asm__("r3") = d, r4 __asm__("r4") = e, r5 __asm__("r5") = f, r7 __asm__("r7") = n;
    __asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5), "r"(r7) : "memory");
    return r0;
}
#define SYS_close 6
#define SYS_dup 41
#define SYS_munmap 91
#define SYS_ftruncate 93
#define SYS_mmap2 192
#define SYS_memfd_create 385
static void *map(long len) { long r = sc6(SYS_mmap2, 0, len, 3, 0x22, -1, 0); return (unsigned long)r > -4096UL ? 0 : (void *)r; } /* RW, private anon */
/* tiny lock-free-enough allocator for handles: fixed 64-byte slots */
static volatile int lk; static void *freel; static char *pool; static int left;
static void lock_(void) { while (__atomic_exchange_n(&lk, 1, __ATOMIC_ACQUIRE)) {} }
static void unlock_(void) { __atomic_store_n(&lk, 0, __ATOMIC_RELEASE); }
static nh *hnew(int fds, int ints) {
    if ((3 + fds + ints) * 4 > 64) return 0;
    lock_(); void *p = freel; if (p) freel = *(void **)p; else { if (left < 64) { pool = map(65536); left = pool ? 65536 : 0; } if (left) { p = pool; pool += 64; left -= 64; } } unlock_();
    if (!p) return 0; nh *h = p; h->version = 12; h->numFds = fds; h->numInts = ints; for (int i = 0; i < fds + ints; i++) h->data[i] = 0; return h;
}
static void hfree(nh *h) { lock_(); *(void **)h = freel; freel = h; unlock_(); }
static int ours(const nh *h) { return h && h->numFds == 1 && h->numInts >= NI && h->data[1] == MAGIC; }
static void *addr(nh *h) {
    if (h->numInts < NI + 1) return 0; void *a = (void *)h->data[1 + NI];
    if (!a) { long r = sc6(SYS_mmap2, 0, h->data[2], 3, 1 /* shared */, h->data[0], 0); if ((unsigned long)r > -4096UL) return 0;
        int exp = 0; if (!__atomic_compare_exchange_n(&h->data[1 + NI], &exp, (int)r, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) { sc6(SYS_munmap, r, h->data[2], 0, 0, 0, 0); } a = (void *)h->data[1 + NI]; }
    return a;
}
static int bpp(int f) { return f == 4 ? 2 : f == 3 ? 3 : (f == 0x20203859 || f == 0x32315659 || f == 0x11 || f == 0x23) ? 2 : 4; }
/* ---- GraphicBufferMapper ---- */
X void *m_ctor(void *t) __asm__("_ZN7android19GraphicBufferMapperC1Ev");
X void *m_ctor2(void *t) __asm__("_ZN7android19GraphicBufferMapperC2Ev");
void *m_ctor(void *t) { *(void **)t = 0; return t; }
void *m_ctor2(void *t) { *(void **)t = 0; return t; }
X void preload(void) __asm__("_ZN7android19GraphicBufferMapper10preloadHalEv");
void preload(void) {}
X int imp(void *t, const nh *raw, uint32_t w, uint32_t h, uint32_t lc, int32_t fmt, uint64_t use, uint32_t stride, const nh **out) __asm__("_ZN7android19GraphicBufferMapper12importBufferEPK13native_handlejjjiyjPS3_");
int imp(void *t, const nh *raw, uint32_t w, uint32_t h, uint32_t lc, int32_t fmt, uint64_t use, uint32_t stride, const nh **out) {
    if (!raw || raw->numFds < 1) return -22;
    int extra = ours(raw) ? 1 : 0; nh *c = hnew(raw->numFds, raw->numInts + extra); if (!c) return -12;
    for (int i = 0; i < raw->numFds; i++) { c->data[i] = sc6(SYS_dup, raw->data[i], 0, 0, 0, 0, 0); if (c->data[i] < 0) { for (int j = 0; j < i; j++) sc6(SYS_close, c->data[j], 0, 0, 0, 0, 0); hfree(c); return -24; } }
    for (int i = 0; i < raw->numInts; i++) c->data[raw->numFds + i] = raw->data[raw->numFds + i];
    *out = c; return 0;
}
X int tsize(void *t, const nh *h, uint32_t *fds, uint32_t *ints) __asm__("_ZN7android19GraphicBufferMapper16getTransportSizeEPK13native_handlePjS4_");
int tsize(void *t, const nh *h, uint32_t *fds, uint32_t *ints) { *fds = h->numFds; *ints = ours(h) ? NI : h->numInts; return 0; }
X int fbuf(void *t, const nh *h) __asm__("_ZN7android19GraphicBufferMapper10freeBufferEPK13native_handle");
int fbuf(void *t, const nh *h_) {
    nh *h = (nh *)h_; if (!h) return 0;
    if (ours(h) && h->numInts > NI && h->data[1 + NI]) sc6(SYS_munmap, h->data[1 + NI], h->data[2], 0, 0, 0, 0);
    for (int i = 0; i < h->numFds; i++) sc6(SYS_close, h->data[i], 0, 0, 0, 0, 0);
    hfree(h); return 0;
}
static int lk_(const nh *h, void **v) { if (!ours(h)) { *v = 0; return -22; } *v = addr((nh *)h); return *v ? 0 : -12; }
static void nofence(int f) { if (f >= 0) sc6(SYS_close, f, 0, 0, 0, 0, 0); }
X int lock1(void *t, const nh *h, uint32_t u, const rect *r, void **v) __asm__("_ZN7android19GraphicBufferMapper4lockEPK13native_handlejRKNS_4RectEPPv");
int lock1(void *t, const nh *h, uint32_t u, const rect *r, void **v) { return lk_(h, v); }
X int lock2(void *t, const nh *h, uint32_t u, const rect *r, void **v, int f) __asm__("_ZN7android19GraphicBufferMapper9lockAsyncEPK13native_handlejRKNS_4RectEPPvi");
int lock2(void *t, const nh *h, uint32_t u, const rect *r, void **v, int f) { nofence(f); return lk_(h, v); }
X int lock3(void *t, const nh *h, uint64_t pu, uint64_t cu, const rect *r, void **v, int f) __asm__("_ZN7android19GraphicBufferMapper9lockAsyncEPK13native_handleyyRKNS_4RectEPPvi");
int lock3(void *t, const nh *h, uint64_t pu, uint64_t cu, const rect *r, void **v, int f) { nofence(f); return lk_(h, v); }
X int ylock1(void *t, const nh *h, uint32_t u, const rect *r, void *y) __asm__("_ZN7android19GraphicBufferMapper9lockYCbCrEPK13native_handlejRKNS_4RectEP13android_ycbcr");
int ylock1(void *t, const nh *h, uint32_t u, const rect *r, void *y) { return -22; }
X int ylock2(void *t, const nh *h, uint32_t u, const rect *r, void *y, int f) __asm__("_ZN7android19GraphicBufferMapper14lockAsyncYCbCrEPK13native_handlejRKNS_4RectEP13android_ycbcri");
int ylock2(void *t, const nh *h, uint32_t u, const rect *r, void *y, int f) { nofence(f); return -22; }
X int unl1(void *t, const nh *h) __asm__("_ZN7android19GraphicBufferMapper6unlockEPK13native_handle");
int unl1(void *t, const nh *h) { return 0; }
X int unl2(void *t, const nh *h, int *f) __asm__("_ZN7android19GraphicBufferMapper11unlockAsyncEPK13native_handlePi");
int unl2(void *t, const nh *h, int *f) { if (f) *f = -1; return 0; }
/* ---- GraphicBufferAllocator ---- */
X void *a_ctor(void *t) __asm__("_ZN7android22GraphicBufferAllocatorC1Ev");
X void *a_ctor2(void *t) __asm__("_ZN7android22GraphicBufferAllocatorC2Ev");
X void *a_dtor(void *t) __asm__("_ZN7android22GraphicBufferAllocatorD1Ev");
X void *a_dtor2(void *t) __asm__("_ZN7android22GraphicBufferAllocatorD2Ev");
void *a_ctor(void *t) { ((void **)t)[0] = 0; ((void **)t)[1] = 0; return t; }
void *a_ctor2(void *t) { ((void **)t)[0] = 0; ((void **)t)[1] = 0; return t; }
void *a_dtor(void *t) { return t; }
void *a_dtor2(void *t) { return t; }
X void a_dump(void *t, void *s) __asm__("_ZNK7android22GraphicBufferAllocator4dumpERNS_7String8E");
void a_dump(void *t, void *s) {}
X void a_dlog(void) __asm__("_ZN7android22GraphicBufferAllocator15dumpToSystemLogEv");
void a_dlog(void) {}
/* shared by a9screen's design: one memfd, ints = magic, size, stride, format */
X int a_alloc(void *t, uint32_t w, uint32_t h, int32_t fmt, uint32_t lc, uint64_t use, const nh **out, uint32_t *ostride, uint64_t id, void *name)
    __asm__("_ZN7android22GraphicBufferAllocator8allocateEjjijyPPK13native_handlePjyNSt3__112basic_stringIcNS6_11char_traitsIcEENS6_9allocatorIcEEEE");
int a_alloc(void *t, uint32_t w, uint32_t h, int32_t fmt, uint32_t lc, uint64_t use, const nh **out, uint32_t *ostride, uint64_t id, void *name) {
    if (!w) w = 1; if (!h) h = 1; if (!lc) lc = 1;
    uint32_t stride = (w + 7) & ~7u; long size = (long)stride * h * lc * bpp(fmt); size = (size + 4095) & ~4095L;
    int fd = sc6(SYS_memfd_create, (long)"kobo-gfx", 0, 0, 0, 0, 0); if (fd < 0) return -12;
    if (sc6(SYS_ftruncate, fd, size, 0, 0, 0, 0) < 0) { sc6(SYS_close, fd, 0, 0, 0, 0, 0); return -12; }
    nh *c = hnew(1, NI + 1); if (!c) { sc6(SYS_close, fd, 0, 0, 0, 0, 0); return -12; }
    c->data[0] = fd; c->data[1] = MAGIC; c->data[2] = size; c->data[3] = stride; c->data[4] = fmt; c->data[5] = 0;
    *out = c; *ostride = stride; return 0;
}
X int a_free(void *t, const nh *h) __asm__("_ZN7android22GraphicBufferAllocator4freeEPK13native_handle");
int a_free(void *t, const nh *h) { return fbuf(t, h); }
/* the compiler may call these; keep them private to this library */

/* Hardware pictures. Android 8+ can keep a picture ("Bitmap") on the graphics chip. Asking for one makes
 * Android's drawing thread start the chip's GL driver, and with no chip it aborts the app. So hand back an
 * ordinary picture in memory instead: same size, same pixels. Callers only see a normal Bitmap.
 * Layout of Skia's SkBitmap in this build (checked in libhwui's own code): +4 pixels, +8 row bytes,
 * +0xc SkImageInfo (+0x14 height, +0x18 colour type). Functions are looked up when first needed. */
void *dlsym(void *h, const char *n); void *dlopen(const char *f, int fl);
typedef void *(*fbm_ctor)(void *); typedef int (*fbm_set)(void *, const void *, size_t); typedef void (*fheap)(void **, void *);
static fbm_ctor bm_ctor, bm_dtor; static fbm_set bm_set; static fheap heap;
static void *find(const char *n) { void *f = dlsym((void *)0xffffffff, n); if (!f) { void *h = dlopen("libhwui.so", 4); if (h) f = dlsym(h, n); } return f; }
X void hwbitmap(void **ret, void *src) __asm__("_ZN7android6Bitmap22allocateHardwareBitmapER8SkBitmap");
void hwbitmap(void **ret, void *src) {
    *ret = 0;
    if (!heap) { bm_ctor = (fbm_ctor)find("_ZN8SkBitmapC1Ev"); bm_dtor = (fbm_ctor)find("_ZN8SkBitmapD1Ev");
        bm_set = (fbm_set)find("_ZN8SkBitmap7setInfoERK11SkImageInfoj"); heap = (fheap)find("_ZN7android6Bitmap18allocateHeapBitmapEP8SkBitmap"); }
    if (!bm_ctor || !bm_dtor || !bm_set || !heap) return;
    char *s = src; const void *px = *(void **)(s + 4); size_t rb = *(size_t *)(s + 8); int h = *(int *)(s + 0x14);
    if (!px || h <= 0) return;
    void *tmp[16]; __builtin_memset(tmp, 0, sizeof tmp); bm_ctor(tmp);
    if (bm_set(tmp, s + 0xc, rb)) { heap(ret, tmp); void *dp = tmp[1]; if (*ret && dp) __builtin_memcpy(dp, px, rb * (size_t)h); }
    bm_dtor(tmp); }
__attribute__((visibility("hidden"))) void *memset(void *d, int c, size_t n) { unsigned char *p = d; while (n--) *p++ = c; return d; }
__attribute__((visibility("hidden"))) void *memcpy(void *d, const void *s, size_t n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }

/* Empty canvases. Apps built with Jetpack Compose (Audible) draw once into a "placeholder" Canvas that claims
 * to be hardware accelerated; Android then gives it no native canvas at all (handle 0). With a graphics chip
 * nothing ever draws on it directly. Without one, View.draw does, and Android crashed on the empty handle
 * (CanvasJNI::save, null pointer). So while Android registers its Canvas functions, put a small check in front
 * of each: handle 0 = do nothing. Functions that return a save count answer 1, as a fresh canvas would. */
typedef struct { const char *name, *sig; void *fn; } jnim;
static int seq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int has(const char *s, char c) { while (*s) if (*s++ == c) return 1; return 0; }
X int regn(void *env, const char *cls, const jnim *m, int n) __asm__("jniRegisterNativeMethods");
int regn(void *env, const char *cls, const jnim *m, int n) {
    static int (*real)(void *, const char *, const jnim *, int);
    if (!real) { void *h = dlopen("libnativehelper.so", 4 /* RTLD_NOLOAD */); if (!h) h = dlopen("libnativehelper.so", 2); if (h) real = (int (*)(void *, const char *, const jnim *, int))dlsym(h, "jniRegisterNativeMethods"); }
    if (!real) return -1;
    int base = seq(cls, "android/graphics/BaseCanvas"), canv = seq(cls, "android/graphics/Canvas");
    if ((!base && !canv) || n > 100) return real(env, cls, m, n);
    uint32_t *c = map(8192); long x = c ? sc6(125 /* mprotect */, (long)c, 8192, 7, 0, 0, 0) : -1; if (x < 0) return real(env, cls, m, n);
    jnim *t = (jnim *)(c + 1024); uint32_t *p = c;                          /* first page: checks, second: the changed list */
    for (int i = 0; i < n; i++) { t[i] = m[i]; const char *s = m[i].sig;
        if (s[0] != '(' || s[1] != 'J') continue;                         /* first argument must be the canvas handle */
        /* @CriticalNative functions (only plain numbers) get the handle in r0:r1, the others, after env and class, in r2:r3 */
        int crit = canv && !has(s, 'L') && !has(s, '[') && !seq(m[i].name, "nSetCompatibilityVersion");
        int one = seq(m[i].name, "nSave") || seq(m[i].name, "nSaveLayer") || seq(m[i].name, "nSaveLayerAlpha") || seq(m[i].name, "nGetSaveCount")
            || seq(m[i].name, "nRestore") || seq(m[i].name, "nClipRect") || seq(m[i].name, "nClipPath"); /* yes/no answers: 0 from nRestore makes Java throw "Underflow in restore" */
        uint32_t *f = p;
        *p++ = crit ? 0xe190c001 : 0xe192c003;      /* orrs ip, r0, r1   or   orrs ip, r2, r3 */
        *p++ = 0x03a00000 | one;                    /* moveq r0, #0 or #1 */
        *p++ = 0x03a01000;                          /* moveq r1, #0 */
        *p++ = 0x012fff1e;                          /* bxeq lr */
        *p++ = 0xe51ff004; *p++ = (uint32_t)m[i].fn; /* jump to Android's own function */
        t[i].fn = f; }
    sc6(0xf0002 /* flush the processor's instruction cache */, (long)c, (long)p, 0, 0, 0, 0);
    sc6(125, (long)c, 4096, 5, 0, 0, 0);
    return real(env, cls, t, n);
}

/* ---- sound ----
 * Android asks a separate vendor service for its sound driver. The Kobo has no such service, and Android's own "load the driver directly"
 * class (DevicesFactoryHalLocal, in libaudiohal@2.0.so) is enough, so hand that out instead. Only audioserver ever calls this. */
X void sndmake(void **ret) __asm__("_ZN7android26DevicesFactoryHalInterface6createEv");
void sndmake(void **ret) {
    *ret = 0; void *h = dlopen("libaudiohal@2.0.so", 1); if (!h) return;
    char *vt = dlsym(h, "_ZTVN7android22DevicesFactoryHalLocalE"); void *(*base)(void *) = dlsym(h, "_ZN7android7RefBaseC2Ev"); void (*inc)(void *, void *) = dlsym(h, "_ZNK7android7RefBase9incStrongEPKv"); void *(*alloc)(uint32_t) = dlsym(h, "malloc");
    if (!vt || !base || !inc || !alloc) return;
    void *o = alloc(64); base(o); *(void **)o = vt + 8; inc(o, ret); *ret = o;
    void *d = dlopen("/vendor/lib/hw/audio.primary.default.so", 1); void (*give)(void *) = d ? dlsym(d, "kobo_set_alloc") : 0; if (give) give(alloc);
}
