/* a9touch: the Kobo's touch panel sits sideways behind the screen and reports plain pixels: its x runs down
 * the long side, its y runs right-to-left along the short side. Kobo's reader turns that around itself;
 * Android expects screen coordinates. a9touch takes the panel for itself (EVIOCGRAB), hides it from Android
 * and re-sends every touch, turned the right way, through a new touch screen made with uinput.
 * Runs inside Android's root as a service of a9boot; the grab ends when it stops. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#include <linux/input.h>
#include <linux/uinput.h>
#define W 1072
#define H 1448
struct ev { uint32_t sec, usec; uint16_t type, code; int32_t value; }; /* the 32-bit kernel's layout, whatever libc thinks time_t is */
static int has(int fd, int type, int code, int max) { unsigned long b[16] = {0}; if (ioctl(fd, EVIOCGBIT(type, max), b) < 0) return 0; return b[code / (8 * sizeof(long))] >> (code % (8 * sizeof(long))) & 1; }
int main(void) {
    setvbuf(stderr, 0, _IOLBF, 0); int src = -1; char path[64], sys[64];
    for (int t = 0; t < 50 && src < 0; t++) { for (int i = 0; i < 32 && src < 0; i++) { char f[96], v[32]; unsigned ma, mi; snprintf(f, sizeof f, "/sys/class/input/event%d/dev", i); FILE *h = fopen(f, "re");
            if (!h) continue; int ok = fgets(v, sizeof v, h) && sscanf(v, "%u:%u", &ma, &mi) == 2; fclose(h); if (!ok) continue;
            unlink("/dev/.a9panel"); if (mknod("/dev/.a9panel", S_IFCHR | 0600, makedev(ma, mi))) continue; int fd = open("/dev/.a9panel", O_RDONLY | O_CLOEXEC); unlink("/dev/.a9panel"); if (fd < 0) continue;
            unsigned long pr = 0; ioctl(fd, EVIOCGPROP(sizeof pr), &pr); char nm[80] = ""; ioctl(fd, EVIOCGNAME(sizeof nm), nm);
            if (has(fd, EV_ABS, ABS_MT_POSITION_X, ABS_MAX) && (pr >> INPUT_PROP_DIRECT & 1) && !strstr(nm, "(Android)")) { src = fd; snprintf(path, sizeof path, "/dev/input/event%d", i); fprintf(stderr, "touch: panel \"%s\" (event%d)\n", nm, i); } else close(fd); }
        if (src < 0) usleep(200000); }
    if (src < 0) { fprintf(stderr, "touch: no touch panel found\n"); return 1; }
    if (ioctl(src, EVIOCGRAB, 1)) { fprintf(stderr, "touch: cannot take the panel: %s\n", strerror(errno)); return 1; }
    int u = open("/dev/uinput", O_WRONLY | O_CLOEXEC); if (u < 0) { fprintf(stderr, "touch: no uinput: %s\n", strerror(errno)); return 1; }
    ioctl(u, UI_SET_EVBIT, EV_SYN); ioctl(u, UI_SET_EVBIT, EV_KEY); ioctl(u, UI_SET_EVBIT, EV_ABS); ioctl(u, UI_SET_KEYBIT, BTN_TOUCH); ioctl(u, UI_SET_PROPBIT, INPUT_PROP_DIRECT);
    struct uinput_user_dev d; memset(&d, 0, sizeof d); snprintf(d.name, sizeof d.name, "Kobo touch screen (Android)"); d.id.bustype = BUS_VIRTUAL; d.id.vendor = 0x2237; d.id.product = 0x4b01; d.id.version = 1;
    int ax[][2] = {{ABS_X, W - 1}, {ABS_Y, H - 1}, {ABS_MT_SLOT, 9}, {ABS_MT_TRACKING_ID, 65535}, {ABS_MT_POSITION_X, W - 1}, {ABS_MT_POSITION_Y, H - 1}};
    for (unsigned i = 0; i < sizeof ax / sizeof *ax; i++) { ioctl(u, UI_SET_ABSBIT, ax[i][0]); d.absmax[ax[i][0]] = ax[i][1]; }
    if (write(u, &d, sizeof d) != sizeof d || ioctl(u, UI_DEV_CREATE)) { fprintf(stderr, "touch: cannot make the new touch screen: %s\n", strerror(errno)); return 1; }
    /* make its device file inside Android's /dev/input (Android watches that folder), and hide the raw panel */
    char sn[32] = ""; if (ioctl(u, UI_GET_SYSNAME(sizeof sn), sn) >= 0) { snprintf(sys, sizeof sys, "/sys/devices/virtual/input/%s", sn); DIR *dd = opendir(sys); struct dirent *e;
        for (int t = 0; !dd && t < 20; t++) { usleep(100000); dd = opendir(sys); }
        while (dd && (e = readdir(dd))) if (!strncmp(e->d_name, "event", 5)) { char f[128], v[32]; unsigned ma, mi; snprintf(f, sizeof f, "%s/%s/dev", sys, e->d_name); FILE *h = fopen(f, "re");
            if (h && fgets(v, sizeof v, h) && sscanf(v, "%u:%u", &ma, &mi) == 2) { char n[64]; snprintf(n, sizeof n, "/dev/input/%s", e->d_name); unlink(n);
                /* Android opens it the moment it appears: create it already owned by group input (1004) */
                umask(0); if (setegid(1004)) {} int r = mknod(n, S_IFCHR | 0660, makedev(ma, mi)); if (setegid(0)) {}
                if (r) fprintf(stderr, "touch: mknod %s: %s\n", n, strerror(errno)); else fprintf(stderr, "touch: Android gets %s\n", n); }
            if (h) fclose(h); }
        if (dd) closedir(dd); }
    unlink(path); /* Android sees only the turned touch screen */
    struct ev in[64], out[160]; int slot = 0, act[10] = {0}, down = 0; /* Android needs BTN_TOUCH; the panel only sends contacts */
    for (;;) { int n = read(src, in, sizeof in); if (n <= 0) { if (n < 0 && errno == EINTR) continue; fprintf(stderr, "touch: panel gone\n"); return 1; } n /= sizeof *in; int k = 0;
        for (int i = 0; i < n; i++) { struct ev e = in[i];
            if (e.type == EV_ABS) switch (e.code) {
                case ABS_MT_SLOT: slot = e.value >= 0 && e.value < 10 ? e.value : 0; break;
                case ABS_MT_TRACKING_ID: act[slot] = e.value >= 0; break;
                case ABS_MT_POSITION_X: e.code = ABS_MT_POSITION_Y; e.value = e.value < 0 ? 0 : e.value > H - 1 ? H - 1 : e.value; break;
                case ABS_MT_POSITION_Y: e.code = ABS_MT_POSITION_X; e.value = W - 1 - (e.value < 0 ? 0 : e.value > W - 1 ? W - 1 : e.value); break;
                case ABS_X: e.code = ABS_Y; e.value = e.value < 0 ? 0 : e.value > H - 1 ? H - 1 : e.value; break;
                case ABS_Y: e.code = ABS_X; e.value = W - 1 - (e.value < 0 ? 0 : e.value > W - 1 ? W - 1 : e.value); break;
                case ABS_MT_PRESSURE: case ABS_MT_TOUCH_MAJOR: case ABS_MT_TOUCH_MINOR: case ABS_MT_WIDTH_MAJOR: case ABS_PRESSURE: continue; }
            if (e.type == EV_KEY) continue; /* BTN_TOUCH is made below */
            if (e.type == EV_SYN && e.code == SYN_REPORT) { int any = 0; for (int j = 0; j < 10; j++) any |= act[j]; if (any != down) { down = any; out[k++] = (struct ev){e.sec, e.usec, EV_KEY, BTN_TOUCH, down}; } }
            out[k++] = e; if (k > 150) { if (write(u, out, k * sizeof *out) < 0) {} k = 0; } }
        if (k && write(u, out, k * sizeof *out) < 0) fprintf(stderr, "touch: send: %s\n", strerror(errno)); } }
