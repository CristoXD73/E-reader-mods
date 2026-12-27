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
/* Colour fades. Audible's home page has two screen-sized ones behind everything. Without a graphics chip each is worked out again in
 * floating point, pixel by pixel, in every frame: 93% of the app's time (measured 2026-12-13, see android/NOTES.md). E-ink shows 16 greys
 * and hardly any of it, so big fades become up to 24 flat stripes (or a coarse grid for round ones), which are plain fast fills.
 * Skia in this build: paint +8 shader, +0x28 colour (ARGB), copied size 0x60; shader table slot 8 = asAGradient; shader +8 = its matrix. */
typedef struct { int n; uint32_t *c; float *o, p[4], r[2]; int tile; uint32_t fl; } fadei;
typedef void (*drect)(void *, void *, uint64_t, float, float, float, float, uint64_t);
typedef void (*drrect)(void *, void *, uint64_t, float, float, float, float, float, float, uint64_t);
static drect rrect; static drrect rround;
static float root(float x) { float y; __asm__("vsqrt.f32 %0, %1" : "=t"(y) : "t"(x)); return y; }
static float fabs_(float x) { return x < 0 ? -x : x; }
static uint32_t fadeat(const fadei *g, float t, unsigned pa) {
    uint32_t a, b; int k = 0; if (!(t > 0)) t = 0; if (t > 1) t = 1;
    while (k < g->n - 1 && g->o[k + 1] < t) k++;
    a = g->c[k]; b = k < g->n - 1 ? g->c[k + 1] : a; float d = k < g->n - 1 ? g->o[k + 1] - g->o[k] : 0; int f = d > 0 ? (int)((t - g->o[k]) / d * 256) : 0; if (f < 0) f = 0; if (f > 256) f = 256;
    uint32_t v = 0; for (int sh = 0; sh < 32; sh += 8) { int x = a >> sh & 255, y = b >> sh & 255; x += (y - x) * f >> 8; if (sh == 24) x = x * (int)pa / 255; v |= (uint32_t)x << sh; }
    return v;
}
static int fade(uint32_t paint, fadei *g, uint32_t *flat) {          /* is this paint a colour fade? then also make a plain copy of it */
    void *sh = paint ? *(void **)(paint + 8) : 0; if (!sh) return 0;
    int (*as)(void *, fadei *) = (int (*)(void *, fadei *))(*(void ***)sh)[8]; g->n = 16; int ty = as(sh, g);
    if (ty < 2 || g->n < 1 || g->n > 16) return 0;
    for (int i = 0; i < 24; i++) flat[i] = ((uint32_t *)paint)[i]; flat[2] = 0; return ty;
}
static int near_(uint32_t a, uint32_t b) { for (int sh = 0; sh < 32; sh += 8) { int d = (int)(a >> sh & 255) - (int)(b >> sh & 255); if (d > 3 || d < -3) return 0; } return 1; }
static void frect(void *e, void *k, uint64_t cv, float l, float t, float r, float b, uint64_t paint) {
    uint32_t col[16], flat[24]; float off[16]; fadei g; g.c = col; g.o = off; float w = r - l, h = b - t; int ty = 0;
    if (w > 0 && h > 0 && w * h > 20000) ty = fade((uint32_t)paint, &g, flat);
    if (!ty) { rrect(e, k, cv, l, t, r, b, paint); return; }
    unsigned pa = flat[10] >> 24; const float *m = (const float *)(*(char **)((uint32_t)paint + 8) + 8); static const float one[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    if (!(m[6] == 0 && m[7] == 0 && m[8] == 1)) m = one;
    float ax = m[0] * g.p[0] + m[1] * g.p[1] + m[2], ay = m[3] * g.p[0] + m[4] * g.p[1] + m[5], bx = m[0] * g.p[2] + m[1] * g.p[3] + m[2], by = m[3] * g.p[2] + m[4] * g.p[3] + m[5];
    float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy, rad = g.r[0] * root(fabs_(m[0] * m[4] - m[1] * m[3])); int nx = 24, ny = 32;
    if (ty == 2) { if (fabs_(dx) * h <= fabs_(dy) * w * 0.1f || fabs_(dx) < 0.5f) { nx = 1; ny = 24; } else if (fabs_(dy) * w <= fabs_(dx) * h * 0.1f || fabs_(dy) < 0.5f) { nx = 24; ny = 1; } }
    else if (ty != 3) nx = ny = 1;
    if (ny > 1 && h < ny) ny = 1; if (nx > 1 && w < nx) nx = 1;
    int wide = nx >= ny;                                             /* join equal neighbours along the longer direction */
    for (int i = 0; i < (wide ? ny : nx); i++) { uint32_t cur = 0; float from = 0; int n = wide ? nx : ny, other = wide ? ny : nx; float len = wide ? w : h, olen = wide ? h : w;
        float o0 = (int)(olen * i / other), o1 = i == other - 1 ? olen : (int)(olen * (i + 1) / other);
        for (int j = 0; j <= n; j++) { float s0 = j == n ? len : (int)(len * j / n); uint32_t c = 0;
            if (j < n) { float u = len * (j + 0.5f) / n, v = (o0 + o1) * 0.5f, x = l + (wide ? u : v), y = t + (wide ? v : u), q;
                if (ty == 2) q = l2 > 0 ? ((x - ax) * dx + (y - ay) * dy) / l2 : 1; else if (ty == 3) q = rad > 0 ? root((x - ax) * (x - ax) + (y - ay) * (y - ay)) / rad : 1; else q = 0.5f;
                c = fadeat(&g, q, pa); }
            if (j == 0) { cur = c; from = 0; continue; }
            if (j < n && near_(c, cur)) continue;
            if (cur >> 24) { flat[10] = cur; if (wide) rrect(e, k, cv, l + from, t + o0, l + s0, t + o1, (uint32_t)flat); else rrect(e, k, cv, l + o0, t + from, l + o1, t + s0, (uint32_t)flat); }
            cur = c; from = s0; } }
}
static void fround(void *e, void *k, uint64_t cv, float l, float t, float r, float b, float rx, float ry, uint64_t paint) {
    uint32_t col[16], flat[24]; float off[16]; fadei g; g.c = col; g.o = off; int ty = 0;
    if ((r - l) * (b - t) > 20000) ty = fade((uint32_t)paint, &g, flat);
    if (!ty) { rround(e, k, cv, l, t, r, b, rx, ry, paint); return; }
    flat[10] = fadeat(&g, 0.5f, flat[10] >> 24); if (flat[10] >> 24) rround(e, k, cv, l, t, r, b, rx, ry, (uint32_t)flat);
}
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
        void *to = m[i].fn;
        if (base && seq(m[i].name, "nDrawRect") && seq(s, "(JFFFFJ)V")) { rrect = (drect)to; to = (void *)frect; }
        if (base && seq(m[i].name, "nDrawRoundRect") && seq(s, "(JFFFFFFJ)V")) { rround = (drrect)to; to = (void *)fround; }
        *p++ = 0xe51ff004; *p++ = (uint32_t)to;     /* jump to Android's own function, or to the fade shortcut above */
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
/* ---- Android's own locks ----
 * Android 9's runtime (libart) waits on its locks with "shared between programs" futexes. On this 32-bit kernel each of those first takes the program's
 * memory lock (get_user_pages), the one the main thread needs for every new page: with ~60 busy threads Audible's screen queued for it 30% of the time.
 * The locks are never shared, so mark them private, as Android itself does since version 10. Only for calls from libart: sound buffers (libaudioclient)
 * and message queues (libfmq) use the same function and really are shared between programs. */
int dladdr(const void *a, void *i); int *__errno(void);
static unsigned long artlo; static int arttry;
X long syscall(long n, long a, long b, long c, long d, long e, long f);
long syscall(long n, long a, long b, long c, long d, long e, long f) {
    if (n == 240 /* futex */ && !(b & 128)) {
        unsigned long ra = (unsigned long)__builtin_return_address(0);
        if (!artlo && arttry < 64) { struct { const char *file; void *base; const char *sym; void *at; } i = {0, 0, 0, 0}; arttry++;
            if (dladdr((void *)ra, &i) && i.file) { const char *p = i.file, *w = "libart.so"; while (*p) p++; while (p > i.file && p[-1] != '/') p--; while (*w && *p == *w) { p++; w++; } if (!*w && !*p) artlo = (unsigned long)i.base; } }
        if (artlo && ra - artlo < 0x470000) b |= 128;
    }
    long r = sc6(n, a, b, c, d, e, f); if ((unsigned long)r > -4096UL) { *__errno() = -r; return -1; } return r;
}
