/* koboegl: Android looks for a graphics-chip driver at startup (libGLES_android.so). This one says "no chip",
 * so apps fall back to drawing in plain memory (kobogfx.c). Every function answers "no" / nothing. */
#define X __attribute__((visibility("default")))
#define Z(n) X long n(long a,long b,long c,long d){ return 0; }
X void *eglGetDisplay(void *n){ return (void *)1; }
X int eglGetError(void){ return 0x3001; /* EGL_NOT_INITIALIZED */ }
X const char *eglQueryString(void *d, int n){ return n==0x3053?"Kobo (no graphics chip)":n==0x3054?"1.4":n==0x308D?"OpenGL_ES":""; }
X void *eglGetProcAddress(const char *n){ return 0; }
Z(eglInitialize) Z(eglTerminate) Z(eglGetConfigs) Z(eglChooseConfig) Z(eglGetConfigAttrib) Z(eglCreateWindowSurface)
Z(eglCreatePbufferSurface) Z(eglCreatePixmapSurface) Z(eglDestroySurface) Z(eglQuerySurface) Z(eglBindAPI) Z(eglQueryAPI)
Z(eglWaitClient) Z(eglReleaseThread) Z(eglCreatePbufferFromClientBuffer) Z(eglSurfaceAttrib) Z(eglBindTexImage)
Z(eglReleaseTexImage) Z(eglSwapInterval) Z(eglCreateContext) Z(eglDestroyContext) Z(eglMakeCurrent) Z(eglGetCurrentContext)
Z(eglGetCurrentSurface) Z(eglGetCurrentDisplay) Z(eglQueryContext) Z(eglWaitGL) Z(eglWaitNative) Z(eglSwapBuffers) Z(eglCopyBuffers)
