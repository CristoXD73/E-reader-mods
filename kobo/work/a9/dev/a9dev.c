/* a9dev: the dev link. Lets the Mac drive the real Kobo over the charging cable, the way bin/kobosim drives the simulator.
 *
 * The Kobo's kernel can be a USB serial port (CDC ACM, function "acm" in configfs); macOS knows that without a driver (/dev/cu.usbmodem...).
 * Over that port the Mac (bin/kobo) runs commands as root: their output streams back, files go in through stdin and out through stdout.
 *
 *   a9dev on / off / toggle    switch the link on (a daemon; it copies itself to /tmp first) or off. The menu button uses "toggle".
 *   a9dev serve TTY            serve on that port in the foreground (the simulator: its third virtio port)
 *   a9dev serve -              serve on stdin/stdout until they close: the link over Wi-Fi, through SSH (a9ssh, bin/kobo with no cable)
 *   a9dev tap X Y [MS] | swipe X1 Y1 X2 Y2 [MS] | key power   a finger or a button, written into the panel's own device: whoever reads it
 *                              (Kobo's reader, or a9touch for Android) sees it as a real touch. Screen pixels, 0,0 top left.
 *   a9dev fbdump               the screen: one text line "A9FB width height bits stride roff goff boff", then the pixels
 *
 * USB disk mode: while the link is on, the Kobo's own script for "Connect" (/usr/local/Kobo/udev/usb) is covered by a small wrapper (a bind mount,
 * gone at the next restart) that takes the port away first and gives it back after the disk is ejected. Only one of them can have the cable.
 *
 * Frames, both ways: 0xA9, type, length (2 bytes, little end first), payload.
 *   Mac:  1 HELLO nonce   2 EXEC timeout_ms(4) command   3 IN data   4 INEOF   5 KILL signal(1)
 *   Kobo: 1 HELLO nonce+info   6 OUT data   7 ERR data   8 EXIT status(4)   9 FAIL message
 * HELLO also ends whatever was still running for a Mac that went away. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#define W 1072
#define H 1448
#define G "/sys/kernel/config/usb_gadget/g1"   /* the Kobo's own gadget: its kernel holds only one (configfs.c names every gadget "android0"), so the link and the USB disk take turns on it */
#define ACM G "/configs/c.1/acm.dev"
#define KOBOUSB "/usr/local/Kobo/udev/usb"
#define PIDF "/tmp/a9dev.pid"
#define LOGF "/tmp/a9dev.log"
/* the log: /tmp/a9dev.log, and a copy on the storage (.adds/a9dev/log.txt) that can be read on the Mac when the link itself does not work */
static void lg(const char *f, ...) { char m[400]; struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); int n = snprintf(m, sizeof m, "%ld.%02ld [%d] ", (long)t.tv_sec, t.tv_nsec / 10000000, getpid());
    va_list a; va_start(a, f); vsnprintf(m + n, sizeof m - n - 1, f, a); va_end(a); strcat(m, "\n");
    const char *to[2] = {LOGF, "/mnt/onboard/.adds/a9dev/log.txt"}; for (int i = 0; i < 2; i++) { int o = open(to[i], O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644); if (o >= 0) { if (write(o, m, strlen(m)) < 0) {} close(o); } } }
static int put(const char *path, const char *v) { int f = open(path, O_WRONLY | O_CLOEXEC); if (f < 0) return -1; int r = write(f, v, strlen(v)) < 0 ? -1 : 0; close(f); return r; }
static int get(const char *path, char *b, int n) { int f = open(path, O_RDONLY | O_CLOEXEC); if (f < 0) return -1; int k = read(f, b, n - 1); close(f); if (k < 0) k = 0; b[k] = 0; while (k > 0 && (b[k - 1] == '\n' || b[k - 1] == ' ')) b[--k] = 0; return k; }
static int64_t ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000; }

/* ---------------- a finger, a button, the screen ---------------- */
struct ev32 { uint32_t sec, usec; uint16_t type, code; int32_t value; }; /* the 32-bit kernel's layout */
static int has(int fd, int type, int code) { unsigned long b[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0}; if (ioctl(fd, EVIOCGBIT(type, KEY_MAX), b) < 0) return 0; return b[code / (8 * sizeof(long))] >> (code % (8 * sizeof(long))) & 1; }
/* /dev/input may be hidden (Android's a9touch unlinks the panel's node): make our own node from /sys */
static int open_ev(int i) { char f[96], v[32], n[40]; unsigned ma, mi; snprintf(f, sizeof f, "/sys/class/input/event%d/dev", i); if (get(f, v, sizeof v) <= 0 || sscanf(v, "%u:%u", &ma, &mi) != 2) return -1;
    snprintf(n, sizeof n, "/tmp/.a9dev-ev%d", i); unlink(n); if (mknod(n, S_IFCHR | 0600, makedev(ma, mi))) return -1; int fd = open(n, O_RDWR | O_CLOEXEC); unlink(n); return fd; }
static int find_dev(int want_touch, int key) { const char *o = want_touch ? getenv("A9DEV_TOUCH") : 0; if (o) return open(o, O_RDWR | O_CLOEXEC);   /* tests: a stand-in panel */
    for (int i = 0; i < 32; i++) { int fd = open_ev(i); if (fd < 0) continue; char nm[80] = ""; ioctl(fd, EVIOCGNAME(sizeof nm), nm);
        if (!strstr(nm, "(Android)") && (want_touch ? has(fd, EV_ABS, ABS_MT_POSITION_X) : has(fd, EV_KEY, key) && !has(fd, EV_ABS, ABS_MT_POSITION_X))) return fd; close(fd); } return -1; }
static struct ev32 evs[64]; static int nevs;
static void e(int t, int c, int v) { if (nevs < 64) evs[nevs++] = (struct ev32){0, 0, (uint16_t)t, (uint16_t)c, v}; }
static void flush(int fd) { if (nevs && write(fd, evs, nevs * sizeof *evs) < 0) fprintf(stderr, "a9dev: write: %s\n", strerror(errno)); nevs = 0; }
static int clip(int v, int m) { return v < 0 ? 0 : v > m ? m : v; }
/* The panel sits sideways: its x runs down the long side, its y from right to left (as a9touch's touchconv.h). Plain pixels on both the Kobo and the simulator.
 * Two styles: slots (the simulator) or none (the Kobo's cyttsp5, copied from what it really sends, see last-android.log.gz "touch: raw"). */
static void finger(int fd, int on, int x, int y, int first) { int rx = clip(y, H - 1), ry = W - 1 - clip(x, W - 1), slots = has(fd, EV_ABS, ABS_MT_SLOT);
    static int id = 100;
    if (slots) { e(EV_ABS, ABS_MT_SLOT, 0); if (!on) { e(EV_ABS, ABS_MT_TRACKING_ID, -1); e(EV_KEY, BTN_TOUCH, 0); if (has(fd, EV_KEY, BTN_TOOL_FINGER)) e(EV_KEY, BTN_TOOL_FINGER, 0); e(EV_SYN, SYN_REPORT, 0); return; }
        if (first) { e(EV_ABS, ABS_MT_TRACKING_ID, id++); if (id > 30000) id = 100; e(EV_ABS, ABS_MT_POSITION_X, rx ^ 1); e(EV_ABS, ABS_MT_POSITION_Y, ry ^ 1); } /* Linux drops a value equal to the last one */
        e(EV_ABS, ABS_MT_POSITION_X, rx); e(EV_ABS, ABS_MT_POSITION_Y, ry); if (has(fd, EV_ABS, ABS_X)) { e(EV_ABS, ABS_X, rx); e(EV_ABS, ABS_Y, ry); }
        if (first) { e(EV_KEY, BTN_TOUCH, 1); if (has(fd, EV_KEY, BTN_TOOL_FINGER)) e(EV_KEY, BTN_TOOL_FINGER, 1); } e(EV_SYN, SYN_REPORT, 0); return; }
    if (!on) { e(EV_ABS, ABS_X, rx); e(EV_ABS, ABS_Y, ry); e(EV_ABS, ABS_PRESSURE, 0); e(EV_KEY, BTN_TOUCH, 0); e(EV_SYN, SYN_REPORT, 0); e(EV_KEY, BTN_TOOL_FINGER, 0); e(EV_SYN, SYN_REPORT, 0); return; }
    if (first) { e(EV_KEY, BTN_TOOL_FINGER, 1); e(EV_KEY, BTN_TOUCH, 1); }
    e(EV_ABS, ABS_MT_TRACKING_ID, 0); e(EV_ABS, ABS_MT_DISTANCE, 0); e(EV_ABS, ABS_MT_POSITION_X, rx); e(EV_ABS, ABS_MT_POSITION_Y, ry); e(EV_ABS, ABS_MT_PRESSURE, 1);
    e(EV_ABS, ABS_X, rx); e(EV_ABS, ABS_Y, ry); e(EV_ABS, ABS_PRESSURE, 1024); e(EV_ABS, ABS_MT_TOUCH_MAJOR, 0); e(EV_ABS, ABS_MT_TOUCH_MINOR, 0); e(EV_ABS, ABS_MT_ORIENTATION, 0);
    e(EV_SYN, SYN_MT_REPORT, 0); e(EV_SYN, SYN_REPORT, 0); }
static int touch(int x1, int y1, int x2, int y2, int dur) { int fd = find_dev(1, 0); if (fd < 0) { fprintf(stderr, "a9dev: no touch panel\n"); return 1; }
    int steps = (x1 == x2 && y1 == y2) ? 1 : dur / 16 + 1; finger(fd, 1, x1, y1, 1); flush(fd);
    for (int i = 1; i <= steps; i++) { usleep(dur * 1000 / steps); if (x1 != x2 || y1 != y2) { finger(fd, 1, x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps, 0); flush(fd); } }
    finger(fd, 0, x2, y2, 0); flush(fd); close(fd); return 0; }
static int key(const char *name) { int code = !strcmp(name, "power") ? KEY_POWER : atoi(name); if (code <= 0) { fprintf(stderr, "a9dev: which key?\n"); return 2; }
    int fd = find_dev(0, code); if (fd < 0) { fprintf(stderr, "a9dev: no device has key %d\n", code); return 1; }
    e(EV_KEY, code, 1); e(EV_SYN, SYN_REPORT, 0); flush(fd); usleep(80000); e(EV_KEY, code, 0); e(EV_SYN, SYN_REPORT, 0); flush(fd); close(fd); return 0; }
static int fbdump(void) { int f = open("/dev/fb0", O_RDONLY | O_CLOEXEC); struct fb_var_screeninfo v; struct fb_fix_screeninfo x; if (f < 0 || ioctl(f, FBIOGET_VSCREENINFO, &v) || ioctl(f, FBIOGET_FSCREENINFO, &x)) { fprintf(stderr, "a9dev: no screen: %s\n", strerror(errno)); return 1; }
    int bpp = v.bits_per_pixel, row = v.xres * bpp / 8; printf("A9FB %u %u %d %d %u %u %u\n", v.xres, v.yres, bpp, row, v.red.offset, v.green.offset, v.blue.offset); fflush(stdout);
    char *b = malloc(x.line_length); if (!b) return 1;
    for (unsigned y = 0; y < v.yres; y++) { off_t o = (off_t)(y + v.yoffset) * x.line_length + (off_t)v.xoffset * bpp / 8; if (pread(f, b, row, o) != row) { fprintf(stderr, "a9dev: screen read: %s\n", strerror(errno)); return 1; }
        for (int k = 0; k < row;) { int n = write(1, b + k, row - k); if (n <= 0) return 1; k += n; } } return 0; }

/* ---------------- the USB port ---------------- */
static void mkdirs(const char *p) { char b[200]; snprintf(b, sizeof b, "%s", p); for (char *q = b + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(b, 0755); *q = '/'; } mkdir(b, 0755); }
static int udc(char *b, int n) { DIR *d = opendir("/sys/class/udc"); struct dirent *x; b[0] = 0; if (!d) return 0; while ((x = readdir(d))) if (x->d_name[0] != '.') { snprintf(b, n, "%s", x->d_name); break; } closedir(d); return b[0] != 0; }
static void attach(void) {   /* the port onto the cable, unless the Kobo is a USB disk right now */
    char g1[64] = "", u[64]; get(G "/UDC", g1, sizeof g1);
    if (g1[0]) { if (access(ACM, F_OK)) lg("the Kobo is a USB disk right now: the port comes when it is ejected"); return; }
    unlink(G "/configs/c.1/mass_storage.0");   /* left from an earlier Connect */
    put(G "/idVendor", "0x1d6b"); put(G "/idProduct", "0x0104"); put(G "/bcdDevice", "0x0100"); put(G "/bcdUSB", "0x0200");
    put(G "/bDeviceClass", "0xEF"); put(G "/bDeviceSubClass", "0x02"); put(G "/bDeviceProtocol", "0x01");     /* several interfaces with an association: how macOS finds the serial port */
    put(G "/strings/0x409/manufacturer", "Kobo"); put(G "/strings/0x409/product", "Kobo dev link"); put(G "/strings/0x409/serialnumber", "a9dev");
    mkdirs(G "/configs/c.1/strings/0x409"); put(G "/configs/c.1/strings/0x409/configuration", "dev link"); put(G "/configs/c.1/MaxPower", "100");
    if (symlink(G "/functions/acm.dev", ACM) && errno != EEXIST) { lg("link: %s", strerror(errno)); return; }
    if (!udc(u, sizeof u)) { lg("no USB port controller"); return; }
    if (put(G "/UDC", u)) { lg("UDC %s: %s", u, strerror(errno)); return; }
    lg("on the cable (%s)", u);
    int f = fork(); if (f == 0) { if (fork()) _exit(0); sleep(3); char st[64] = "?", q[200]; snprintf(q, sizeof q, "/sys/class/udc/%s/state", u); get(q, st, sizeof st); lg("3 s later the port is: %s", st); _exit(0); }   /* "configured": the Mac took it */
    if (f > 0) waitpid(f, 0, 0); }
static int gadget_up(char *tty, int n) {
    if (access("/sys/kernel/config/usb_gadget", F_OK)) mount("none", "/sys/kernel/config", "configfs", 0, 0);
    if (access("/sys/kernel/config/usb_gadget", F_OK)) { lg("no USB gadget support"); return -1; }
    { const char *o = "/sys/kernel/config/usb_gadget/a9dev"; if (!access(o, F_OK)) { char b[120]; snprintf(b, sizeof b, "%s/UDC", o); put(b, ""); const char *d[] = {"/configs/c.1/acm.dev", "/configs/c.1/strings/0x409", "/configs/c.1", "/functions/acm.dev", "/strings/0x409", ""};   /* an older link's own gadget */
        for (int i = 0; i < 6; i++) { snprintf(b, sizeof b, "%s%s", o, d[i]); if (i) rmdir(b); else unlink(b); } } }
    lg("gadget: making the port"); mkdirs(G "/strings/0x409/");
    if (mkdir(G "/functions/acm.dev", 0755) && errno != EEXIST) { lg("port: %s", strerror(errno)); return -1; }
    char pn[16] = "0"; get(G "/functions/acm.dev/port_num", pn, sizeof pn); pn[strcspn(pn, "\n")] = 0; snprintf(tty, n, "/dev/ttyGS%s", pn);
    attach(); return 0; }
static void gadget_down(void) { if (!access(ACM, F_OK)) { put(G "/UDC", ""); unlink(ACM); } rmdir(G "/functions/acm.dev"); }   /* g1 stays: the Kobo's Connect makes it again anyway */
static int covered(void) { FILE *f = fopen("/proc/mounts", "re"); char l[400]; int c = 0; if (!f) return 0; while (fgets(l, sizeof l, f)) if (strstr(l, " " KOBOUSB " ")) c = 1; fclose(f); return c; }
static void wrapper_up(void) { if (covered() || access(KOBOUSB, F_OK)) return; char b[16384]; int i = open(KOBOUSB, O_RDONLY | O_CLOEXEC), n = i < 0 ? -1 : read(i, b, sizeof b); if (i >= 0) close(i); if (n <= 0) return;
    int o = open("/tmp/a9dev-usb.orig", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0755); if (o < 0 || write(o, b, n) != n) { lg("wrapper: %s", strerror(errno)); if (o >= 0) close(o); return; } close(o);
    FILE *w = fopen("/tmp/a9dev-usb", "we"); if (!w) return;
    fprintf(w, "#!/bin/sh\n# a9dev: the dev link and the Kobo's USB disk take turns on the one USB gadget (see a9dev.c). Gone at the next restart.\nG=" G "\n"
               "if [ \"$ACTION\" = add ] && [ -e $G/configs/c.1/acm.dev ]; then echo \"\" > $G/UDC 2>/dev/null; rm -f $G/configs/c.1/acm.dev; for f in bDeviceClass bDeviceSubClass bDeviceProtocol; do echo 0 > $G/$f; done; fi\n"
               "sh /tmp/a9dev-usb.orig \"$@\"; r=$?\n"
               "[ \"$ACTION\" = remove ] && p=$(cat " PIDF " 2>/dev/null) && [ -n \"$p\" ] && kill -USR1 $p 2>/dev/null\nexit $r\n");
    fclose(w); chmod("/tmp/a9dev-usb", 0755); if (mount("/tmp/a9dev-usb", KOBOUSB, 0, MS_BIND, 0)) lg("wrapper: %s", strerror(errno)); }
static void wrapper_down(void) { if (covered()) umount2(KOBOUSB, MNT_DETACH); }

/* ---------------- no deep sleep while the Mac has the cable ----------------
   Nickel sends the Kobo to deep sleep by writing "mem" to /sys/power/state itself, past the kernel's wake locks, and deep sleep cuts USB.
   While the Mac holds the port, a plain file covers /sys/power/state: the reader still shows its sleep screen, the Kobo stays reachable.
   A process of its own, so the cover goes even if the link stops; it goes as soon as the cable is out (then the Kobo sleeps as usual). */
#define PSTATE "/sys/power/state"
static int pcovered(void) { FILE *f = fopen("/proc/mounts", "re"); char l[400]; int c = 0; if (!f) return 0; while (fgets(l, sizeof l, f)) if (strstr(l, " " PSTATE " ")) c = 1; fclose(f); return c; }
static void keeper(int link) {
    int f = fork(); if (f) { if (f > 0) waitpid(f, 0, 0); return; }
    setsid(); if (fork()) _exit(0); for (int i = 3; i < 1024; i++) close(i);
    for (;;) {
        char u[64], q[200], st[64] = ""; if (udc(u, sizeof u)) { snprintf(q, sizeof q, "/sys/class/udc/%s/state", u); get(q, st, sizeof st); }
        int alive = kill(link, 0) == 0, want = alive && !strncmp(st, "configured", 10), on = pcovered();
        if (want && !on) { close(open("/tmp/a9dev-nosleep", O_WRONLY | O_CREAT | O_CLOEXEC, 0644)); if (mount("/tmp/a9dev-nosleep", PSTATE, 0, MS_BIND, 0)) lg("keep awake: %s", strerror(errno)); else lg("the Mac has the cable: no deep sleep"); }
        if (!want && on) { umount2(PSTATE, MNT_DETACH); lg(alive ? "cable out: deep sleep as usual" : "link stopped: deep sleep as usual"); }
        if (!alive && !pcovered()) _exit(0);
        sleep(1); } }

/* ---------------- serving ---------------- */
static int tty = -1, wfd = -1, stdio; static volatile sig_atomic_t quit;   /* wfd: where answers go, when not back into tty (stdio: stdout) */
static int child, cin = -1, cout = -1, cerr = -1, ineof, gone; static int64_t deadline, exited_at; static int status; static char *ib; static size_t il, icap;
static int wall(const void *p, size_t n) { const char *b = p; int o = wfd >= 0 ? wfd : tty; while (n) { int k = write(o, b, n); if (k > 0) { b += k; n -= k; continue; } if (k < 0 && errno == EINTR) continue;
        if (k < 0 && errno == EAGAIN) { struct pollfd q = {o, POLLOUT, 0}; if (poll(&q, 1, 4000) > 0) continue; } return -1; } return 0; }   /* nobody reading for 4 s: the Mac went away */
static void frame(int type, const void *p, int n) { if (gone) return; uint8_t h[4] = {0xA9, (uint8_t)type, (uint8_t)(n & 255), (uint8_t)(n >> 8)}; if (wall(h, 4) || (n && wall(p, n))) { gone = 1; lg("the Mac stopped reading"); } }
static void reap(int sig) { if (!child) return; if (sig) kill(-child, sig); }
static void end_child(void) { if (!child) return; kill(-child, SIGKILL); waitpid(child, 0, 0); child = 0; if (cin >= 0) close(cin); if (cout >= 0) close(cout); if (cerr >= 0) close(cerr); cin = cout = cerr = -1; il = 0; ineof = 0; exited_at = 0; }
static void run(const uint8_t *p, int n) { if (child) { frame(9, "busy", 4); return; } if (n < 4) return; uint32_t t; memcpy(&t, p, 4); char *cmd = strndup((const char *)p + 4, n - 4); int a[2], b[2], c[2];
    if (!cmd || pipe2(a, O_CLOEXEC) || pipe2(b, O_CLOEXEC) || pipe2(c, O_CLOEXEC)) { frame(9, "no pipes", 8); free(cmd); return; }
    int f = fork(); if (f == 0) { setsid(); dup2(a[0], 0); dup2(b[1], 1); dup2(c[1], 2); signal(SIGPIPE, SIG_DFL); signal(SIGCHLD, SIG_DFL); execl("/bin/sh", "sh", "-c", cmd, (char *)0); _exit(127); }
    close(a[0]); close(b[1]); close(c[1]); free(cmd); if (f < 0) { close(a[1]); close(b[0]); close(c[0]); frame(9, "no fork", 7); return; }
    child = f; cin = a[1]; cout = b[0]; cerr = c[0]; fcntl(cin, F_SETFL, O_NONBLOCK); fcntl(cout, F_SETFL, O_NONBLOCK); fcntl(cerr, F_SETFL, O_NONBLOCK); deadline = t ? ms() + t : 0; exited_at = 0; il = 0; ineof = 0; }
static void handle(int type, const uint8_t *p, int n) {
    if (type == 1) { end_child(); gone = 0; char info[200], up[40] = "?"; get("/proc/uptime", up, sizeof up); char *s = strchr(up, ' '); if (s) *s = 0;
        int k = snprintf(info, sizeof info, "a9dev 1 uptime %s", up); uint8_t o[260]; if (n > 32) n = 32; memcpy(o, p, n); memcpy(o + n, info, k); frame(1, o, n + k); }
    else if (type == 2) run(p, n);
    else if (type == 3 && child && cin >= 0) { if (il + n > icap) { icap = (il + n) * 2; ib = realloc(ib, icap); } memcpy(ib + il, p, n); il += n; }
    else if (type == 4) ineof = 1;
    else if (type == 5) reap(n ? p[0] : SIGTERM); }
static void onterm(int s) { (void)s; quit = 1; }
static volatile sig_atomic_t again; static int is_daemon; static void onusr1(int s) { (void)s; again = 1; }   /* the USB disk was ejected: the port goes back on the cable */
static int topen(const char *path) { int f = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC); if (f < 0) return -1; struct termios t; if (!tcgetattr(f, &t)) { cfmakeraw(&t); tcsetattr(f, TCSANOW, &t); } return f; }
static int serve(const char *path) { static uint8_t rb[70000]; size_t rn = 0; signal(SIGPIPE, SIG_IGN); signal(SIGTERM, onterm); signal(SIGINT, onterm); int64_t retry = 0;
    if (is_daemon) signal(SIGUSR1, onusr1);
    if (!strcmp(path, "-")) { stdio = 1; tty = 0; wfd = 1; fcntl(0, F_SETFL, fcntl(0, F_GETFL) | O_NONBLOCK); }   /* the connection ends: so does this */
    while (!quit) {
        if (again) { again = 0; lg("the USB disk is ejected: back on the cable"); attach(); }
        if (tty < 0 && stdio) break;
        if (tty < 0 && ms() >= retry) { tty = topen(path); retry = ms() + 1000; if (tty >= 0) { static int said; rn = 0; if (!said++) lg("port %s open", path); } }
        struct pollfd q[4] = {{tty, (il < (1 << 18)) ? POLLIN : 0, 0}, {cout, POLLIN, 0}, {cerr, POLLIN, 0}, {cin, (il || ineof) ? POLLOUT : 0, 0}}; int to = 1000;
        if (child) { to = 200; if (deadline && ms() > deadline) { reap(SIGKILL); deadline = 0; frame(7, "a9dev: timed out\n", 17); } }
        if (poll(q, 4, to) < 0 && errno != EINTR) break;
        if (tty >= 0 && (q[0].revents & (POLLERR | POLLHUP | POLLNVAL)) && !(q[0].revents & POLLIN)) { close(tty); tty = -1; retry = ms() + 300; }
        if (tty >= 0 && (q[0].revents & POLLIN)) { int k = read(tty, rb + rn, sizeof rb - rn); if (k > 0) rn += k; else if (k == 0 || (errno != EAGAIN && errno != EINTR)) { close(tty); tty = -1; retry = ms() + 300; }
            size_t i = 0; while (rn - i >= 4) { if (rb[i] != 0xA9) { i++; continue; } int len = rb[i + 2] | rb[i + 3] << 8; if (rn - i < 4 + (size_t)len) break; handle(rb[i + 1], rb + i + 4, len); i += 4 + len; }
            memmove(rb, rb + i, rn - i); rn -= i; if (rn == sizeof rb) rn = 0; }
        if (cin >= 0 && il) { int k = write(cin, ib, il); if (k > 0) { memmove(ib, ib + k, il - k); il -= k; } else if (k < 0 && errno == EPIPE) { il = 0; close(cin); cin = -1; } }
        if (cin >= 0 && !il && ineof) { close(cin); cin = -1; ineof = 0; }
        static uint8_t ob[16384]; for (int s = 0; s < 2; s++) { int *fd = s ? &cerr : &cout; if (*fd < 0 || !(q[1 + s].revents & (POLLIN | POLLHUP))) continue;
            int k = read(*fd, ob, sizeof ob); if (k > 0) frame(s ? 7 : 6, ob, k); else if (k == 0 || errno != EAGAIN) { close(*fd); *fd = -1; } }
        if (child && !exited_at) { int st; if (waitpid(child, &st, WNOHANG) == child) { status = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st); exited_at = ms(); } }
        if (child && exited_at && ((cout < 0 && cerr < 0) || ms() - exited_at > 400)) {   /* something it left behind can hold its output open: do not wait for that */
            int32_t s = status; child = 0; if (cin >= 0) close(cin); if (cout >= 0) close(cout); if (cerr >= 0) close(cerr); cin = cout = cerr = -1; il = 0; ineof = 0; exited_at = 0; frame(8, &s, 4); } }
    end_child(); return 0; }

/* ---------------- switching on and off ---------------- */
static int running(void) { char b[20]; if (get(PIDF, b, sizeof b) <= 0) return 0; int p = atoi(b); char f[40], c[64] = ""; snprintf(f, sizeof f, "/proc/%d/cmdline", p); get(f, c, sizeof c); return strstr(c, "a9dev") ? p : 0; }
static void tail(void) { char b[4096]; int f = open(LOGF, O_RDONLY | O_CLOEXEC); if (f < 0) return; int n = read(f, b, sizeof b - 1); close(f); if (n <= 0) return; b[n] = 0;
    char *p = b + n; for (int k = 0; k < 6 && p > b; ) { p--; if (*p == '\n' && p != b + n - 1) k++; } if (*p == '\n') p++; printf("%s", p); }
static int on(const char *self) {
    { int k = open("/tmp/a9dev.onlock", O_RDWR | O_CREAT | O_CLOEXEC, 0644); if (k >= 0) flock(k, LOCK_EX); }   /* at a start several events call "on" at once: one at a time (held until exit) */
    if (running()) { printf("Dev link is already on.\n"); return 0; }
    { int i = open(LOGF, O_RDONLY | O_CLOEXEC), o = open("/mnt/onboard/.adds/a9dev/log.txt", O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644); char b[8192]; int n;   /* what earlier runs wrote, for the Mac to read */
        if (i >= 0 && o >= 0 && access("/tmp/.a9dev-saved", F_OK)) { if (write(o, "--- earlier\n", 12) < 0) {} while ((n = read(i, b, sizeof b)) > 0) if (write(o, b, n) < 0) break; close(open("/tmp/.a9dev-saved", O_WRONLY | O_CREAT | O_CLOEXEC, 0644)); }
        if (i >= 0) close(i); if (o >= 0) close(o); }
    lg("on: switching on");
    char me[300]; int k = readlink("/proc/self/exe", me, sizeof me - 1); if (k > 0) me[k] = 0; else snprintf(me, sizeof me, "%s", self);
    if (strcmp(me, "/tmp/a9dev")) { int i = open(me, O_RDONLY | O_CLOEXEC), o = open("/tmp/a9dev.new", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0755); char b[65536]; int n;   /* the USB disk mode takes /mnt/onboard away */
        if (i < 0 || o < 0) { printf("Dev link: cannot copy itself.\n"); return 1; } while ((n = read(i, b, sizeof b)) > 0) if (write(o, b, n) != n) break; close(i); close(o);
        if (rename("/tmp/a9dev.new", "/tmp/a9dev")) lg("on: rename: %s", strerror(errno)); }
    lg("on: starting the daemon"); int f = fork(); if (f < 0) { printf("Dev link: no fork.\n"); return 1; }
    if (f == 0) { setsid(); if (fork()) _exit(0); int z = open("/dev/null", O_RDWR); dup2(z, 0); dup2(z, 1); dup2(z, 2); for (int i = 3; i < 1024; i++) close(i); execl("/tmp/a9dev", "a9dev", "daemon", (char *)0); lg("on: exec: %s", strerror(errno)); _exit(1); }
    waitpid(f, 0, 0); for (int i = 0; i < 20 && !running(); i++) usleep(100000); usleep(300000);
    if (running()) printf("Dev link is on: connect the Kobo to the Mac with its cable.\n"); else printf("Dev link did not start:\n");
    tail(); return 0; }
static int off(void) { int p = running(); if (!p) { printf("Dev link is off.\n"); return 0; } kill(p, SIGTERM); for (int i = 0; i < 30 && running(); i++) usleep(100000); printf("Dev link is off.\n"); return 0; }
static int daemon_(void) { char b[20]; snprintf(b, sizeof b, "%d\n", getpid()); { int f = open(PIDF, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644); if (f >= 0) { if (write(f, b, strlen(b)) < 0) {} close(f); } }
    char t[40]; lg("daemon running"); if (gadget_up(t, sizeof t)) { unlink(PIDF); return 1; } lg("cover for Connect"); wrapper_up(); keeper(getpid()); lg("serving %s", t); is_daemon = 1; serve(t); if (tty >= 0) close(tty); tty = -1; /* first: the kernel waits for the port to be closed before it lets it go */ wrapper_down(); gadget_down(); lg("off"); unlink(PIDF); return 0; }

int main(int c, char **v) {
    { char me[300]; int k = readlink("/proc/self/exe", me, sizeof me - 1); if (k > 0) { me[k] = 0; setenv("A9DEV", me, 1); } }   /* for the commands: "$A9DEV" tap ... */
    if (c >= 2 && !strcmp(v[1], "on")) return on(v[0]);
    if (c >= 2 && !strcmp(v[1], "off")) return off();
    if (c >= 2 && !strcmp(v[1], "toggle")) return running() ? off() : on(v[0]);
    if (c >= 2 && !strcmp(v[1], "daemon")) return daemon_();
    if (c >= 3 && !strcmp(v[1], "serve")) return serve(v[2]);
    if (c >= 4 && !strcmp(v[1], "tap")) return touch(atoi(v[2]), atoi(v[3]), atoi(v[2]), atoi(v[3]), c > 4 ? atoi(v[4]) : 80);
    if (c >= 6 && !strcmp(v[1], "swipe")) return touch(atoi(v[2]), atoi(v[3]), atoi(v[4]), atoi(v[5]), c > 6 ? atoi(v[6]) : 300);
    if (c >= 3 && !strcmp(v[1], "key")) return key(v[2]);
    if (c >= 2 && !strcmp(v[1], "fbdump")) return fbdump();
    fprintf(stderr, "a9dev on|off|toggle | serve TTY | tap X Y [MS] | swipe X1 Y1 X2 Y2 [MS] | key power | fbdump\n"); return 2; }
