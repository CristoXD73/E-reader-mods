/* Only for linking libkobogfx: the real libdl.so is in every Android process. */
void *dlsym(void *h, const char *n) { return 0; }
void *dlopen(const char *f, int fl) { return 0; }
int dladdr(const void *a, void *i) { return 0; }
int *__errno(void) { return 0; }   /* really in libc.so; found by name */
