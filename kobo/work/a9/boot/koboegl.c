/* koboegl: Android looks for a graphics-chip driver at startup (libGLES_android.so). The Kobo has no chip, and apps
 * draw in plain memory (kobogfx.c; qemu.gles=0 keeps Android itself away from this driver). But the web page engine
 * (Chromium 77 in Android WebView) refuses to work without one: it must be able to open a driver, even though
 * pages in a plain-memory window are painted by the processor. So this is a pretend chip: OpenGL ES 2.0 that can be
 * opened, accepts every command and draws nothing. Windows cannot be opened with it (that would show nothing). */
#include <stdint.h>
#define X __attribute__((visibility("default")))
static int err = 0x3000; static volatile int ids = 1;
static int next(void) { return __atomic_fetch_add(&ids, 1, __ATOMIC_RELAXED); }
static long nop(long a, long b, long c, long d) { return 0; }
/* ---- EGL ---- */
X void *eglGetDisplay(void *n) { return (void *)1; }
X int eglGetError(void) { int e = err; err = 0x3000; return e; }
X int eglInitialize(void *d, int *a, int *b) { if (a) *a = 1; if (b) *b = 4; return 1; }
X const char *eglQueryString(void *d, int n) { return n == 0x3053 ? "Kobo (no graphics chip)" : n == 0x3054 ? "1.4" : n == 0x308D ? "OpenGL_ES" : ""; }
X int eglGetConfigs(void *d, void **c, int size, int *n) { if (n) *n = c && size < 1 ? 0 : 1; if (c && size > 0) *c = (void *)1; return 1; }
X int eglChooseConfig(void *d, const int *at, void **c, int size, int *n) { return eglGetConfigs(d, c, size, n); }
X int eglGetConfigAttrib(void *d, void *c, int a, int *v) {
    int r = 0; switch (a) { case 0x3020: r = 32; break; case 0x3021: case 0x3022: case 0x3023: case 0x3024: case 0x3026: r = 8; break; case 0x3025: r = 24; break;
        case 0x3027: case 0x3034: r = 0x3038; break; case 0x3028: case 0x302E: case 0x303B: case 0x303C: r = 1; break; case 0x302A: case 0x302C: r = 4096; break;
        case 0x302B: r = 4096 * 4096; break; case 0x3033: r = 5; break; case 0x303F: r = 0x308E; break; case 0x3040: case 0x3042: r = 4; break; }
    if (v) *v = r; return 1; }
X void *eglCreateWindowSurface(void *d, void *c, void *w, const int *a) { err = 0x300B; return 0; } /* bad native window */
X void *eglCreatePixmapSurface(void *d, void *c, void *w, const int *a) { err = 0x300A; return 0; }
X void *eglCreatePbufferSurface(void *d, void *c, const int *a) { return (void *)(intptr_t)(0x1000 + next()); }
X void *eglCreatePbufferFromClientBuffer(void *d, int t, void *b, void *c, const int *a) { err = 0x300C; return 0; }
X void *eglCreateContext(void *d, void *c, void *s, const int *a) { return (void *)(intptr_t)(0x100000 + next()); }
X int eglQuerySurface(void *d, void *s, int a, int *v) { if (v) *v = a == 0x3056 || a == 0x3057 || a == 0x3028 ? 1 : 0; return 1; }
X int eglQueryContext(void *d, void *c, int a, int *v) { if (v) *v = a == 0x3028 ? 1 : a == 0x3098 ? 2 : a == 0x3097 ? 0x30A0 : 0; return 1; }
X int eglQueryAPI(void) { return 0x30A0; }
#define Y(n) X long n(long a, long b, long c, long d) { return 1; }
Y(eglTerminate) Y(eglDestroySurface) Y(eglBindAPI) Y(eglWaitClient) Y(eglReleaseThread) Y(eglSurfaceAttrib) Y(eglSwapInterval) Y(eglDestroyContext)
Y(eglMakeCurrent) Y(eglWaitGL) Y(eglWaitNative) Y(eglSwapBuffers) Y(eglGetCurrentDisplay)
#define Z(n) X long n(long a, long b, long c, long d) { return 0; }
Z(eglBindTexImage) Z(eglReleaseTexImage) Z(eglGetCurrentContext) Z(eglGetCurrentSurface) Z(eglCopyBuffers)
X void *eglGetProcAddress(const char *n) { return n && n[0] == 'g' && n[1] == 'l' ? (void *)nop : 0; } /* every other gl function: accept, do nothing */
/* ---- OpenGL ES 2.0: only the functions whose answer matters ---- */
X const char *glGetString(unsigned n) { return n == 0x1F00 ? "Kobo" : n == 0x1F01 ? "No graphics chip" : n == 0x1F02 ? "OpenGL ES 2.0 (pretend)" : n == 0x8B8C ? "OpenGL ES GLSL ES 1.00"
    : n == 0x1F03 ? "GL_OES_rgb8_rgba8 GL_EXT_texture_format_BGRA8888 GL_OES_packed_depth_stencil GL_OES_element_index_uint GL_OES_texture_npot" : 0; }
static int num(unsigned n, int *v) { switch (n) {
    case 0x0D33: case 0x851C: case 0x84E8: *v = 4096; return 1;                           /* largest texture, cube map, renderbuffer */
    case 0x0D3A: v[0] = v[1] = 4096; return 2; case 0x0BA2: case 0x0C10: v[0] = v[1] = 0; v[2] = v[3] = 1; return 4;   /* viewport limits; viewport, scissor */
    case 0x8869: case 0x8872: *v = 16; return 1; case 0x8B4D: *v = 32; return 1; case 0x8B4C: *v = 16; return 1;        /* attributes, texture units */
    case 0x8DFB: *v = 256; return 1; case 0x8DFD: *v = 224; return 1; case 0x8DFC: *v = 15; return 1;                   /* uniform and varying vectors */
    case 0x8B4A: *v = 1024; return 1; case 0x8B49: *v = 896; return 1; case 0x8B4B: *v = 60; return 1;
    case 0x0D52: case 0x0D53: case 0x0D54: case 0x0D55: case 0x0D57: *v = 8; return 1; case 0x0D56: *v = 24; return 1;
    case 0x8B9A: *v = 0x1401; return 1; case 0x8B9B: *v = 0x1908; return 1; case 0x0CF5: case 0x0D05: *v = 4; return 1; case 0x8DFA: *v = 1; return 1;
    case 0x846D: case 0x846E: v[0] = v[1] = 1; return 2; } *v = 0; return 1; }
X void glGetIntegerv(unsigned n, int *v) { if (v) num(n, v); }
static uint32_t flt(int x) { if (x <= 0) return 0; int e = 31 - __builtin_clz(x); uint32_t m = e > 23 ? (uint32_t)x >> (e - 23) : (uint32_t)x << (23 - e); return (uint32_t)(e + 127) << 23 | (m & 0x7fffff); } /* whole number to float, without a library */
X void glGetFloatv(unsigned n, uint32_t *v) { int t[4]; if (v) for (int k = num(n, t), i = 0; i < k; i++) v[i] = flt(t[i]); }
X void glGetBooleanv(unsigned n, unsigned char *v) { int t[4]; if (v) for (int k = num(n, t), i = 0; i < k; i++) v[i] = t[i] != 0; }
#define G(n) X void n(int c, unsigned *v) { for (int i = 0; i < c; i++) v[i] = next(); }
G(glGenTextures) G(glGenBuffers) G(glGenFramebuffers) G(glGenRenderbuffers)
X unsigned glCreateShader(unsigned t) { return next(); }
X unsigned glCreateProgram(void) { return next(); }
X void glGetShaderiv(unsigned s, unsigned n, int *v) { if (v) *v = n == 0x8B81; }                                  /* compiled: yes */
X void glGetProgramiv(unsigned s, unsigned n, int *v) { if (v) *v = n == 0x8B82 || n == 0x8B83; }                   /* linked, valid: yes */
static void text(int size, int *len, char *s) { if (len) *len = 0; if (s && size > 0) *s = 0; }
X void glGetShaderInfoLog(unsigned s, int z, int *l, char *t) { text(z, l, t); }
X void glGetProgramInfoLog(unsigned s, int z, int *l, char *t) { text(z, l, t); }
X void glGetShaderSource(unsigned s, int z, int *l, char *t) { text(z, l, t); }
X void glGetShaderPrecisionFormat(unsigned s, unsigned t, int *r, int *p) { int f = t <= 0x8DF2; if (r) { r[0] = f ? 127 : 31; r[1] = f ? 127 : 30; } if (p) *p = f ? 23 : 0; }
X unsigned glCheckFramebufferStatus(unsigned t) { return 0x8CD5; }                                                  /* complete */
#define O(n) X void n(unsigned a, unsigned b, int *v) { if (v) *v = 0; }
O(glGetTexParameteriv) O(glGetBufferParameteriv) O(glGetRenderbufferParameteriv) O(glGetVertexAttribiv) O(glGetUniformiv)
X void glGetFramebufferAttachmentParameteriv(unsigned a, unsigned b, unsigned c, int *v) { if (v) *v = 0; }
