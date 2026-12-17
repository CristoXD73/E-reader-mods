/* a9touch: the Kobo's touch panel sits sideways behind the screen and reports plain pixels: its x runs down
 * the long side, its y runs right-to-left along the short side. Kobo's reader turns that around itself;
 * Android expects screen coordinates. a9touch takes the panel for itself (EVIOCGRAB), hides it from Android
 * and re-sends every touch, turned the right way, through a new touch screen made with uinput.
 * Runs inside Android's root as a service of a9boot; the grab ends when it stops.
 *
 * It does the same for the buttons (power, cover): otherwise every press while Android is on screen waits in a queue for Kobo's reader, which would act
 * on all of them when it comes back (and fall asleep at once), and the other way round.
 *
 * Nap (see a9boot.c): a tap on the round Home button, or SIGUSR1 from a9boot, lets go of panel and buttons and tells a9boot (SIGUSR1) that Android can be
 * frozen. Android itself never hears of that tap: it has no home screen here, only an empty page. SIGUSR2 from a9boot: take everything back, wake the screen. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <time.h>
#include <unistd.h>
#include <linux/input.h>
#include <linux/uinput.h>
#define W 1072
#define H 1448
struct ev { uint32_t sec, usec; uint16_t type, code; int32_t value; }; /* the 32-bit kernel's layout, whatever libc thinks time_t is */
#include "touchconv.h"
/* the round Home button in Android's bar at the bottom (90 pixels high) */
enum { HX0 = 446, HX1 = 626, HY0 = 1360 };
static int has(int fd, int type, int code, int max) { unsigned long b[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0}; if (ioctl(fd, EVIOCGBIT(type, max), b) < 0) return 0; return b[code / (8 * sizeof(long))] >> (code % (8 * sizeof(long))) & 1; }
static int open_ev(int i) { char f[96], v[32]; unsigned ma, mi; snprintf(f, sizeof f, "/sys/class/input/event%d/dev", i); FILE *h = fopen(f, "re"); if (!h) return -1;
    int ok = fgets(v, sizeof v, h) && sscanf(v, "%u:%u", &ma, &mi) == 2; fclose(h); if (!ok) return -1;
    unlink("/dev/.a9panel"); if (mknod("/dev/.a9panel", S_IFCHR | 0600, makedev(ma, mi))) return -1; int fd = open("/dev/.a9panel", O_RDONLY | O_CLOEXEC | O_NONBLOCK); unlink("/dev/.a9panel"); return fd; }
static int u = -1; static struct { int fd; char name[60], path[40]; } key[6]; static int nkey;
static void emit(int type, int code, int value) { struct ev e = {0, 0, type, code, value}; if (write(u, &e, sizeof e) < 0) {} }
static void press(int code) { emit(EV_KEY, code, 1); emit(EV_SYN, SYN_REPORT, 0); emit(EV_KEY, code, 0); emit(EV_SYN, SYN_REPORT, 0); }
static void drain(int fd) { struct ev e[64]; while (read(fd, e, sizeof e) > 0) {} }
static int playing(void) { char b[300]; int p = 0; FILE *f = fopen("/proc/net/unix", "re"); if (!f) return 0; while (fgets(b, sizeof b, f)) if (strstr(b, " 03 ") && strstr(b, "@kobo-sound")) p = 1; fclose(f); return p; }
int main(void) {
    setvbuf(stderr, 0, _IOLBF, 0); int src = -1, srcn = -1; char path[64], sys[64];
    for (int t = 0; t < 50 && src < 0; t++) { for (int i = 0; i < 32 && src < 0; i++) { int fd = open_ev(i); if (fd < 0) continue;
            unsigned long pr = 0; ioctl(fd, EVIOCGPROP(sizeof pr), &pr); char nm[80] = ""; ioctl(fd, EVIOCGNAME(sizeof nm), nm);
            if (has(fd, EV_ABS, ABS_MT_POSITION_X, ABS_MAX) && ((pr >> INPUT_PROP_DIRECT & 1) || t > 4) && /* not every driver says it is a touch screen: after a second, take any touch device */ !strstr(nm, "(Android)")) { src = fd; srcn = i; snprintf(path, sizeof path, "/dev/input/event%d", i); fprintf(stderr, "touch: panel \"%s\" (event%d)\n", nm, i); } else close(fd); }
        if (src < 0) usleep(200000); }
    if (src < 0) { fprintf(stderr, "touch: no touch panel found\n"); return 1; }
    if (ioctl(src, EVIOCGRAB, 1)) { fprintf(stderr, "touch: cannot take the panel: %s\n", strerror(errno)); return 1; }
    u = open("/dev/uinput", O_WRONLY | O_CLOEXEC); if (u < 0) { fprintf(stderr, "touch: no uinput: %s\n", strerror(errno)); return 1; }
    ioctl(u, UI_SET_EVBIT, EV_SYN); ioctl(u, UI_SET_EVBIT, EV_KEY); ioctl(u, UI_SET_EVBIT, EV_ABS); ioctl(u, UI_SET_KEYBIT, BTN_TOUCH); ioctl(u, UI_SET_PROPBIT, INPUT_PROP_DIRECT);
    struct uinput_user_dev d; memset(&d, 0, sizeof d); snprintf(d.name, sizeof d.name, "Kobo touch screen (Android)"); d.id.bustype = BUS_VIRTUAL; d.id.vendor = 0x2237; d.id.product = 0x4b01; d.id.version = 1;
    int ax[][2] = {{ABS_X, W - 1}, {ABS_Y, H - 1}, {ABS_MT_SLOT, 9}, {ABS_MT_TRACKING_ID, 65535}, {ABS_MT_POSITION_X, W - 1}, {ABS_MT_POSITION_Y, H - 1}};
    for (unsigned i = 0; i < sizeof ax / sizeof *ax; i++) { ioctl(u, UI_SET_ABSBIT, ax[i][0]); d.absmax[ax[i][0]] = ax[i][1]; }
    /* the buttons: every other device that has a power button or a cover switch. A full keyboard (only the simulator has one) keeps its other keys for Android. */
    ioctl(u, UI_SET_KEYBIT, KEY_WAKEUP); ioctl(u, UI_SET_KEYBIT, KEY_PAUSECD);
    for (int i = 0; i < 16 && nkey < 6; i++) { if (i == srcn) continue; int fd = open_ev(i); if (fd < 0) continue; char nm[80] = ""; ioctl(fd, EVIOCGNAME(sizeof nm), nm);
        if (!has(fd, EV_KEY, KEY_POWER, KEY_MAX) && strcmp(nm, "gpio-keys")) { close(fd); continue; }
        for (int k = 1; k < KEY_MAX; k++) if ((k < BTN_MISC || k >= KEY_OK) && has(fd, EV_KEY, k, KEY_MAX)) ioctl(u, UI_SET_KEYBIT, k);
        if (ioctl(fd, EVIOCGRAB, 1)) { fprintf(stderr, "touch: cannot take \"%s\": %s\n", nm, strerror(errno)); close(fd); continue; }
        key[nkey].fd = fd; snprintf(key[nkey].name, 60, "%.59s", nm); snprintf(key[nkey].path, 40, "/dev/input/event%d", i); unlink(key[nkey].path); fprintf(stderr, "touch: buttons \"%s\" (event%d)\n", nm, i); nkey++; }
    if (write(u, &d, sizeof d) != sizeof d || ioctl(u, UI_DEV_CREATE)) { fprintf(stderr, "touch: cannot make the new touch screen: %s\n", strerror(errno)); return 1; }
    /* make its device file inside Android's /dev/input (Android watches that folder), and hide the raw panel */
    char sn[32] = ""; if (ioctl(u, UI_GET_SYSNAME(sizeof sn), sn) >= 0) { snprintf(sys, sizeof sys, "/sys/devices/virtual/input/%s", sn); DIR *dd = opendir(sys); struct dirent *e;
        for (int t = 0; !dd && t < 20; t++) { usleep(100000); dd = opendir(sys); }
        while (dd && (e = readdir(dd))) if (!strncmp(e->d_name, "event", 5)) { char f[400], v[32]; unsigned ma, mi; snprintf(f, sizeof f, "%s/%s/dev", sys, e->d_name); FILE *h = fopen(f, "re");
            if (h && fgets(v, sizeof v, h) && sscanf(v, "%u:%u", &ma, &mi) == 2) { char n[300]; snprintf(n, sizeof n, "/dev/input/%s", e->d_name); unlink(n);
                /* Android opens it the moment it appears: create it already owned by group input (1004) */
                umask(0); if (setegid(1004)) {} int r = mknod(n, S_IFCHR | 0660, makedev(ma, mi)); if (setegid(0)) {}
                if (r) fprintf(stderr, "touch: mknod %s: %s\n", n, strerror(errno)); else fprintf(stderr, "touch: Android gets %s\n", n); }
            if (h) fclose(h); }
        if (dd) closedir(dd); }
    unlink(path); /* Android sees only the turned touch screen */
    sigset_t ss; sigemptyset(&ss); sigaddset(&ss, SIGUSR1); sigaddset(&ss, SIGUSR2); sigprocmask(SIG_BLOCK, &ss, 0); int sf = signalfd(-1, &ss, SFD_CLOEXEC | SFD_NONBLOCK);
    struct ev in[64], out[256]; int away = 0, home = 0, leave = 0;
    for (;;) { struct pollfd q[8] = {{src, POLLIN, 0}, {sf, POLLIN, 0}}; for (int i = 0; i < nkey; i++) q[2 + i] = (struct pollfd){key[i].fd, POLLIN, 0};
        if (poll(q + (away ? 1 : 0), away ? 1 : 2 + nkey, -1) < 0) continue;
        struct signalfd_siginfo si; while (read(sf, &si, sizeof si) == sizeof si) { if (si.ssi_signo == SIGUSR1) leave = 1; else if (away) {
                drain(src); for (int i = 0; i < nkey; i++) drain(key[i].fd); memset(tc, 0, sizeof tc); tc_down = 0; tc_touch = -1; tc_ax = tc_ay = tc_aid = -1; home = 0;
                if (ioctl(src, EVIOCGRAB, 1)) fprintf(stderr, "touch: cannot take the panel back: %s\n", strerror(errno)); for (int i = 0; i < nkey; i++) ioctl(key[i].fd, EVIOCGRAB, 1);
                away = 0; press(KEY_WAKEUP); } }
        if (!away) { for (int i = 0; i < nkey; i++) if (q[2 + i].revents & POLLIN) { int n = read(key[i].fd, in, sizeof in); if (n > 0 && write(u, in, n) < 0) fprintf(stderr, "touch: send: %s\n", strerror(errno)); }
            if (q[0].revents) { int n = read(src, in, sizeof in); if (n <= 0) { if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue; fprintf(stderr, "touch: panel gone\n"); return 1; } n /= sizeof *in; int k = 0;
                for (int i = 0; i < n; i++) { int m = tc_feed(in + i, out + k); if (m) { int on = 0, w = 0; for (int f = 0; f < 10; f++) if (tc[f].on) { on++; w = f; } /* one finger that comes down on the Home button: keep this touch from Android until it is lifted */
                        if (!home && on == 1 && tc[w].y >= HY0 && tc[w].x >= HX0 && tc[w].x <= HX1 && out[k + 1].code == ABS_MT_TRACKING_ID) home = 1;
                        if (home) { m = 0; if (on && (on > 1 || tc[w].y < HY0 - 60 || tc[w].x < HX0 - 60 || tc[w].x > HX1 + 60)) home = 2; /* slid away: nothing */ if (!on) { if (home == 1) leave = 1; home = 0; } } }
                    k += m; if (k > 190) { if (write(u, out, k * sizeof *out) < 0) {} k = 0; } }
                if (k && write(u, out, k * sizeof *out) < 0) fprintf(stderr, "touch: send: %s\n", strerror(errno)); } }
        if (leave && !away) { if (playing()) { press(KEY_PAUSECD); for (int t = 0; t < 30 && playing(); t++) usleep(100000); } /* pause the book first, so that its place is kept */
            for (int i = 0; i < 10; i++) if (tc[i].was) { emit(EV_ABS, ABS_MT_SLOT, i); emit(EV_ABS, ABS_MT_TRACKING_ID, -1); tc[i].was = 0; } if (tc_down) emit(EV_KEY, BTN_TOUCH, 0); emit(EV_SYN, SYN_REPORT, 0);
            ioctl(src, EVIOCGRAB, 0); for (int i = 0; i < nkey; i++) ioctl(key[i].fd, EVIOCGRAB, 0); away = 1; kill(getppid(), SIGUSR1); }
        leave = 0; } }
