/* kobocodec: starts Android's own sound decoders (AAC, MP3, ...) and offers them to apps.
 * On a phone the vendor's "media.codec" program does this; the Kobo has none, so MediaCodecList was empty and Audible said AP-4190.
 * The decoders are already in the system image. This only creates the two objects from libstagefright_omx.so and registers them.
 * Built without Android's headers: the C++ functions are called by their real names. */
#include <stdint.h>
typedef void *(*ctor_t)(void *);
extern void *omx_ctor(void *) __asm__("_ZN7android8hardware5media3omx4V1_014implementation3OmxC1Ev");
extern void *store_ctor(void *, const char *, const char *const *, const char *, const char *, const char *) __asm__("_ZN7android8hardware5media3omx4V1_014implementation8OmxStoreC1EPKcPKS7_S7_S7_S7_");
extern int omx_reg(void *, const void *) __asm__("_ZN7android8hardware5media3omx4V1_04IOmx17registerAsServiceERKNSt3__112basic_stringIcNS5_11char_traitsIcEENS5_9allocatorIcEEEE");
extern int store_reg(void *, const void *) __asm__("_ZN7android8hardware5media3omx4V1_09IOmxStore17registerAsServiceERKNSt3__112basic_stringIcNS5_11char_traitsIcEENS5_9allocatorIcEEEE");
extern void pool(unsigned, int) __asm__("_ZN7android8hardware22configureRpcThreadpoolEjb");
extern void join(void) __asm__("_ZN7android8hardware17joinRpcThreadpoolEv");
extern void *calloc(unsigned, unsigned); extern int dprintf(int, const char *, ...); extern void *signal(int, void *); extern void _exit(int);
int main(int argc, char **argv) {
    static const char *const dirs[] = { "/vendor/etc", "/system/etc", 0 };
    static const struct { unsigned char n; char s[11]; } name = { 7 << 1, "default" };   /* a std::string holding "default" */
    signal(13, (void *)1); pool(8, 0);
    void *omx = calloc(1, 262144), *store = calloc(1, 262144);   /* Omx itself is 0x160b8 bytes (it holds the list of names) */
    omx_ctor(omx); int a = omx_reg(omx, &name);
    store_ctor(store, "default", dirs, "media_codecs.xml", "media_codecs_performance.xml", "/data/misc/media/media_codecs_profiling_results.xml"); int b = store_reg(store, &name);
    dprintf(2, "kobocodec: decoders registered: %d, list registered: %d (0 is good)\n", a, b);
    if (a || b) _exit(1);
    join(); return 0;
}
extern void __libc_init(void *, void *, int (*)(int, char **), void *);
typedef void (*fn)(void);
extern fn __preinit_array_start[] __attribute__((weak,visibility("hidden"))), __init_array_start[] __attribute__((weak,visibility("hidden"))), __fini_array_start[] __attribute__((weak,visibility("hidden")));
__attribute__((section(".init_array"),used)) static fn ia[] = { (fn)-1, 0 };
__attribute__((section(".fini_array"),used)) static fn fa[] = { (fn)-1, 0 };
__attribute__((section(".preinit_array"),used)) static fn pa[] = { (fn)-1, 0 };
__attribute__((used)) static void start_c(void *sp) { struct { fn *p, *i, *f; } s = { pa, ia, fa }; __libc_init(sp, 0, main, &s); }
__attribute__((naked)) void _start(void) { __asm__("mov r0, sp\n b start_c"); }
