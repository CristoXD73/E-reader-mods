/* kgba: Game Boy Advance (and Game Boy) player for the Kobo Clara Colour, built on mGBA 0.10.5 (MPL-2.0, work/gba/dl).
 * Runs in place of Kobo's reader, which it pauses, and gives back on "Quit" or the power button.
 *   parent: saves the screen, pauses the reader (and makes it let go of the power button), runs the game in a child,
 *           and whatever way the child ends (even a crash) puts the screen back and wakes the reader.
 *   child:  the game list (games in /mnt/onboard/GBA), the game on the top of the screen, touch buttons under it.
 * Screen: mGBA draws 60 frames a second in memory; a second thread puts the newest one on the e-ink panel as fast as the
 * panel takes it. "Fast" (default) = black and white with dots for grey (A2 waveform, quickest); "Colour" = slower, in colour.
 * Sound: 48 kHz stereo to the same helper Android uses (kobosound-bt, socket @kobo-sound), which plays it on USB headphones in the USB-C port
 * or else on Bluetooth headphones. sound.sh (next to kgba) starts those helpers for the game and stops them after. No headphones: no sound. */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/ptrace.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <mgba/core/core.h>
#include <mgba/core/serialize.h>
#include <mgba-util/vfs.h>
#include <mgba/core/blip_buf.h>
#include "../../a9/boot/hwtcon_ioctl_cmd.h"
struct font { int h; const unsigned short *w; const int *o; const unsigned char *d; };
#include "../../a9/boot/font.h"

#define W 1072
#define H 1448
#define GAMES "/mnt/onboard/GBA"
static FILE *logf_;
static void say(const char *f, ...) { va_list a; struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); if (!logf_) logf_ = fopen("/tmp/kgba.log", "ae"); if (!logf_) return;
    fprintf(logf_, "%ld.%02ld [%d] ", (long)t.tv_sec, t.tv_nsec / 10000000, getpid()); va_start(a, f); vfprintf(logf_, f, a); va_end(a); fputc('\n', logf_); fflush(logf_); }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

/* ---------------- the screen ---------------- */
static int fbfd = -1; static uint32_t *fb; static uint32_t mk = 7000;
static void fbopen(void) { fbfd = open("/dev/fb0", O_RDWR | O_CLOEXEC); if (fbfd < 0) return; fb = mmap(0, W * H * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fbfd, 0); if (fb == MAP_FAILED) fb = 0; }
static uint32_t refresh(int x, int y, int w, int h, int wave, int full) { struct hwtcon_update_data u; memset(&u, 0, sizeof u); u.update_region.left = x; u.update_region.top = y; u.update_region.width = w; u.update_region.height = h;
    u.waveform_mode = wave; u.update_mode = full ? UPDATE_MODE_FULL : UPDATE_MODE_PARTIAL; u.update_marker = ++mk; if (ioctl(fbfd, HWTCON_SEND_UPDATE, &u) < 0) say("refresh: %s", strerror(errno)); return u.update_marker; }
static void waitdone(uint32_t m) { struct hwtcon_update_marker_data d = {m, 0}; ioctl(fbfd, HWTCON_WAIT_FOR_UPDATE_COMPLETE, &d); }
static void box(int x, int y, int w, int h, uint32_t c) { for (int j = y; j < y + h && j < H; j++) for (int i = x; i < x + w && i < W; i++) if (i >= 0 && j >= 0) fb[j * W + i] = 0xff000000 | c; }
static void frame_(int x, int y, int w, int h, int t, uint32_t c) { box(x, y, w, t, c); box(x, y + h - t, w, t, c); box(x, y, t, h, c); box(x + w - t, y, t, h, c); }
static void disc(int cx, int cy, int r, uint32_t c, int ring) { for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) { int d = i * i + j * j; if (d <= r * r && (!ring || d >= (r - ring) * (r - ring))) { int x = cx + i, y = cy + j; if (x >= 0 && x < W && y >= 0 && y < H) fb[y * W + x] = 0xff000000 | c; } } }
static int textw(const struct font *f, const char *s) { int w = 0; for (; *s; s++) { int c = (unsigned char)*s; if (c < 32 || c > 126) c = '?'; w += f->w[c - 32]; } return w; }
static int text(int x, int y, const struct font *f, const char *s, int g) { for (; *s && x < W - 10; s++) { int c = (unsigned char)*s; if (c < 32 || c > 126) c = '?'; c -= 32; int w = f->w[c]; const unsigned char *d = f->d + f->o[c];
        for (int j = 0; j < f->h && y + j < H; j++) for (int i = 0; i < w && x + i < W; i++) { int a = d[j * w + i]; if (a) { uint32_t o = fb[(y + j) * W + x + i]; int b = o & 255; int v = b - (b - g) * a / 255; fb[(y + j) * W + x + i] = 0xff000000 | v * 0x10101; } } x += w; } return x; }
static void ctext(int cx, int y, const struct font *f, const char *s, int g) { text(cx - textw(f, s) / 2, y, f, s, g); }

/* ---------------- touch and buttons ---------------- */
static int tfd = -1, kfd = -1;
static int has(int fd, int type, int code) { unsigned long b[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0}; if (ioctl(fd, EVIOCGBIT(type, KEY_MAX), b) < 0) return 0; return b[code / (8 * sizeof(long))] >> (code % (8 * sizeof(long))) & 1; }
static void inputs(void) { for (int i = 0; i < 16; i++) { char p[32]; snprintf(p, sizeof p, "/dev/input/event%d", i); int f = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC); if (f < 0) continue;
        if (tfd < 0 && has(f, EV_ABS, ABS_MT_POSITION_X)) { tfd = f; ioctl(f, EVIOCGRAB, 1); continue; }
        if (kfd < 0 && has(f, EV_KEY, KEY_POWER)) { kfd = f; ioctl(f, EVIOCGRAB, 1); continue; } close(f); }
    say("touch panel %s, power button %s", tfd >= 0 ? "found" : "MISSING", kfd >= 0 ? "found" : "missing"); }
#define MAXF 10
static int fx[MAXF], fy[MAXF], nf, cx_, cy_, cur, power;   /* fingers being reported now (screen coordinates) */
static int tx[MAXF], ty[MAXF], tn;   /* the fingers of the last complete report */
static void poll_input(void) { struct input_event e[64]; int n;
    while (tfd >= 0 && (n = read(tfd, e, sizeof e)) > 0) for (int i = 0; i < n / (int)sizeof *e; i++) {   /* the panel: multi-touch "type A", turned: raw x = screen y, raw y = 1071 - screen x */
        if (e[i].type == EV_ABS && e[i].code == ABS_MT_POSITION_X) { cy_ = e[i].value; cur = 1; }
        else if (e[i].type == EV_ABS && e[i].code == ABS_MT_POSITION_Y) { cx_ = W - 1 - e[i].value; cur = 1; }
        else if (e[i].type == EV_SYN && e[i].code == SYN_MT_REPORT) { if (cur && nf < MAXF) { fx[nf] = cx_; fy[nf] = cy_; nf++; } cur = 0; }
        else if (e[i].type == EV_SYN && e[i].code == SYN_REPORT) { static int lx[MAXF], ly[MAXF], ln; if (cur && nf < MAXF) { fx[nf] = cx_; fy[nf] = cy_; nf++; } cur = 0;
            memcpy(lx, fx, sizeof lx); memcpy(ly, fy, sizeof ly); ln = nf; nf = 0; memcpy(tx, lx, sizeof tx); memcpy(ty, ly, sizeof ty); tn = ln; }
        else if (e[i].type == EV_KEY && e[i].code == BTN_TOUCH && !e[i].value) { tn = 0; nf = 0; } }
    while (kfd >= 0 && (n = read(kfd, e, sizeof e)) > 0) for (int i = 0; i < n / (int)sizeof *e; i++) if (e[i].type == EV_KEY && e[i].code == KEY_POWER && e[i].value == 1) power = 1; }
static int tap(int *x, int *y) { static int was; poll_input(); int down = tn > 0; if (down && !was) { *x = tx[0]; *y = ty[0]; } int r = down && !was; was = down; return r; }

/* ---------------- the game list ---------------- */
static char names[200][256]; static int nnames;
static int cmpn(const void *a, const void *b) { return strcasecmp(a, b); }
static int game_file(const char *n) { const char *e = strrchr(n, '.'); return n[0] != '.' && e && (!strcasecmp(e, ".gba") || !strcasecmp(e, ".gb") || !strcasecmp(e, ".gbc")); }
static void scan(void) { nnames = 0; mkdir(GAMES, 0755); DIR *d = opendir(GAMES); struct dirent *e; if (!d) return; while ((e = readdir(d)) && nnames < 200) if (game_file(e->d_name)) snprintf(names[nnames++], 256, "%s", e->d_name); closedir(d); qsort(names, nnames, 256, cmpn); }
#define ROW 96
#define TOP 190
#define PER 12
static void button(int x, int y, int w, int h, const char *s) { box(x, y, w, h, 0xffffff); frame_(x, y, w, h, 3, 0x000000); ctext(x + w / 2, y + (h - txt.h) / 2, &txt, s, 0); }
static void draw_list(int page) { box(0, 0, W, H, 0xffffff); text(60, 60, &big, "Games", 0); button(W - 260, 50, 200, 90, "Quit");
    if (!nnames) { text(60, TOP + 40, &txt, "No games yet.", 0); text(60, TOP + 110, &txt, "On the Mac, open http://localhost:8765", 90); text(60, TOP + 170, &txt, "and drop your .gba files there (cable plugged in).", 90); }
    for (int i = page * PER; i < nnames && i < (page + 1) * PER; i++) { int y = TOP + (i - page * PER) * ROW; box(60, y + ROW - 2, W - 120, 2, 0xcccccc); char s[60]; snprintf(s, sizeof s, "%.52s", names[i]); char *dot = strrchr(s, '.'); if (dot && strlen(names[i]) < 53) *dot = 0; text(70, y + (ROW - txt.h) / 2, &txt, s, 0); }
    if (nnames > PER) { char s[40]; snprintf(s, sizeof s, "Page %d of %d", page + 1, (nnames + PER - 1) / PER); ctext(W / 2, H - 110, &txt, s, 90); if (page) button(60, H - 140, 200, 90, "Back"); if ((page + 1) * PER < nnames) button(W - 260, H - 140, 200, 90, "Next"); }
    refresh(0, 0, W, H, WAVEFORM_MODE_GC16, 1); }
static int pick(void) { int page = 0; scan(); draw_list(page); for (;;) { int x, y; usleep(20000); if (power) return -1; if (!tap(&x, &y)) continue;
        if (x > W - 270 && y < 150) return -1;
        if (y > H - 150 && nnames > PER) { if (x < 280 && page) { page--; draw_list(page); } else if (x > W - 280 && (page + 1) * PER < nnames) { page++; draw_list(page); } continue; }
        int i = page * PER + (y - TOP) / ROW; if (y >= TOP && y < TOP + PER * ROW && i < nnames && i >= page * PER) return i; } }

/* ---------------- playing ---------------- */
enum { KA = 1, KB = 2, KSEL = 4, KSTART = 8, KRIGHT = 16, KLEFT = 32, KUP = 64, KDOWN = 128, KR = 256, KL = 512 };
static int gx, gy, gs, gw, gh;   /* where the game sits and how big (scale) */
#define CTOP 760
#define DPX 250
#define DPY 1090
#define AX 900
#define AY 1010
#define BX 700
#define BY 1150
static struct { int x, y, w, h; } bL = {40, CTOP, 300, 110}, bR = {W - 340, CTOP, 300, 110}, bSel = {330, 1310, 190, 80}, bStart = {550, 1310, 190, 80}, bQuit = {W - 230, 1330, 190, 80}, bMode = {40, 1330, 220, 80};
static int in(int x, int y, int bx, int by, int bw, int bh) { return x >= bx && x < bx + bw && y >= by && y < by + bh; }
static int keys_now(int *quit, int *mode) { int k = 0; for (int i = 0; i < tn; i++) { int x = tx[i], y = ty[i];
        if (in(x, y, bL.x, bL.y, bL.w, bL.h + 30)) k |= KL; else if (in(x, y, bR.x, bR.y, bR.w, bR.h + 30)) k |= KR;
        else if (in(x, y, bSel.x - 10, bSel.y - 20, bSel.w + 10, bSel.h + 40)) k |= KSEL; else if (in(x, y, bStart.x, bStart.y - 20, bStart.w + 10, bStart.h + 40)) k |= KSTART;
        else if (in(x, y, bQuit.x, bQuit.y, bQuit.w, bQuit.h)) *quit = 1; else if (in(x, y, bMode.x, bMode.y, bMode.w, bMode.h)) *mode = 1;
        else if (x < 540 && y > CTOP + 120 && y < 1300) { int dx = x - DPX, dy = y - DPY; if (dx * dx + dy * dy > 30 * 30) { double a = atan2(dy, dx) * 180 / M_PI;   /* 8 directions, 45 degrees each */
                if (a > -67.5 && a < 67.5) k |= KRIGHT; if (a > 112.5 || a < -112.5) k |= KLEFT; if (a > 22.5 && a < 157.5) k |= KDOWN; if (a < -22.5 && a > -157.5) k |= KUP; } }
        else if (x >= 540 && y > CTOP + 120 && y < 1300) { int da = (x - AX) * (x - AX) + (y - AY) * (y - AY), db = (x - BX) * (x - BX) + (y - BY) * (y - BY); k |= da < db ? KA : KB; } }
    return k; }
static int fast = 1;   /* 1: black and white, quickest; 0: colour */
static void draw_pad(void) { box(0, CTOP - 20, W, H - CTOP + 20, 0xffffff); box(40, CTOP - 22, W - 80, 2, 0xbbbbbb);
    button(bL.x, bL.y, bL.w, bL.h, "L"); button(bR.x, bR.y, bR.w, bR.h, "R");
    int a = 70, l = 170;   /* the cross */
    box(DPX - a, DPY - l, 2 * a, 2 * l, 0x222222); box(DPX - l, DPY - a, 2 * l, 2 * a, 0x222222); disc(DPX, DPY, 34, 0x555555, 0);
    disc(AX, AY, 100, 0x222222, 0); ctext(AX, AY - big.h / 2, &big, "A", 255); disc(BX, BY, 100, 0x222222, 0); ctext(BX, BY - big.h / 2, &big, "B", 255);
    button(bSel.x, bSel.y, bSel.w, bSel.h, "Select"); button(bStart.x, bStart.y, bStart.w, bStart.h, "Start");
    button(bQuit.x, bQuit.y, bQuit.w, bQuit.h, "Quit"); button(bMode.x, bMode.y, bMode.w, bMode.h, fast ? "Colour" : "Fast"); }

/* the newest picture, from the game to the panel */
static uint32_t *vbuf, *shown; static volatile int fresh, run_disp; static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static volatile int redraw_all; static int updates; static double upd_t;
static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static void *display(void *_) { (void)_; uint32_t *pic = malloc(256 * 224 * 4); uint32_t last = 0;
    while (run_disp) { pthread_mutex_lock(&mu); while (!fresh && run_disp) pthread_cond_wait(&cv, &mu); memcpy(pic, vbuf, gw * gh * 4); fresh = 0; pthread_mutex_unlock(&mu); if (!run_disp) break;
        if (last) waitdone(last);   /* the panel takes one picture at a time: the newest one goes next */
        int ff = fast;
        for (int y = 0; y < gh; y++) for (int x = 0; x < gw; x++) { uint32_t c = pic[y * gw + x]; int r = c & 255, g = c >> 8 & 255, b = c >> 16 & 255;   /* mGBA: 0x00BBGGRR */
            uint32_t *o = fb + (gy + y * gs) * W + gx + x * gs;
            if (ff) { int lum = (r * 77 + g * 151 + b * 28) >> 8, lv = (lum * 17) >> 8; for (int j = 0; j < gs; j++) for (int i = 0; i < gs; i++) o[j * W + i] = bayer[j & 3][i & 3] < lv ? 0xffffffff : 0xff000000; }
            else { uint32_t v = 0xff000000 | r << 16 | g << 8 | b; for (int j = 0; j < gs; j++) for (int i = 0; i < gs; i++) o[j * W + i] = v; } }
        last = refresh(gx, gy, gw * gs, gh * gs, ff ? WAVEFORM_MODE_A2 : WAVEFORM_MODE_GLR16, 0); updates++; }
    if (last) waitdone(last); free(pic); return 0; }

/* ---------------- sound ---------------- */
static int snd = -1; static double sndretry; static char pend[9600]; static int npend;   /* at most 50 ms waiting: rather drop sound than hold the game up */
static void sound_rates(struct mCore *c) { c->setAudioBufferSize(c, 2048); for (int ch = 0; ch < 2; ch++) { blip_t *b = c->getAudioChannel(c, ch); if (b) blip_set_rates(b, c->frequency(c), 48000); } }
static void sound_out(struct mCore *c) { blip_t *l = c->getAudioChannel(c, 0), *r = c->getAudioChannel(c, 1); static int16_t s[2048 * 2]; if (!l || !r) return;
    for (;;) { int n = blip_samples_avail(l); if (n <= 0) break; if (n > 2048) n = 2048; n = blip_read_samples(l, s, n, 1); blip_read_samples(r, s + 1, n, 1);
        if (npend + n * 4 <= (int)sizeof pend) { memcpy(pend + npend, s, n * 4); npend += n * 4; } }
    if (snd < 0) { if (now() < sndretry) { npend = 0; return; } sndretry = now() + 1;
        snd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0); struct sockaddr_un a = {.sun_family = AF_UNIX}; memcpy(a.sun_path + 1, "kobo-sound", 10);
        if (snd >= 0 && connect(snd, (void *)&a, 13)) { close(snd); snd = -1; } if (snd < 0) { npend = 0; return; } int z = 8192; setsockopt(snd, SOL_SOCKET, SO_SNDBUF, &z, 4); say("sound: connected"); }
    while (npend > 0) { ssize_t w = send(snd, pend, npend, MSG_DONTWAIT | MSG_NOSIGNAL); if (w > 0) { memmove(pend, pend + w, npend - w); npend -= w; continue; }
        if (w < 0 && errno != EAGAIN && errno != EINTR) { close(snd); snd = -1; npend = 0; } break; } }   /* EAGAIN: full, the rest goes next frame (whole frames stay together) */
static void sound_helpers(const char *what) { pid_t p = fork(); if (!p) { char me[300], sh[320]; int k = readlink("/proc/self/exe", me, sizeof me - 1); if (k > 0) { me[k] = 0; char *e = strrchr(me, '/'); if (e) *e = 0; }
        snprintf(sh, sizeof sh, "%s/sound.sh", k > 0 ? me : "/mnt/onboard/.adds/gba"); execl("/bin/sh", "sh", sh, what, (char *)0); _exit(127); }
    int st; if (p > 0) waitpid(p, &st, 0); }
static void governor(int fastcpu) { static char was[4][32]; for (int i = 0; i < 4; i++) { char p[80]; snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_governor", i); int f = open(p, O_RDWR | O_CLOEXEC); if (f < 0) continue;
        if (fastcpu) { int n = read(f, was[i], 31); if (n > 0) { was[i][n] = 0; was[i][strcspn(was[i], "\n")] = 0; } if (write(f, "performance", 11) < 0) {} } else if (was[i][0]) { if (write(f, was[i], strlen(was[i])) < 0) {} } close(f); } }

static int play(const char *name) { char path[400], st[420]; snprintf(path, sizeof path, GAMES "/%s", name); snprintf(st, sizeof st, "%s.resume", path);
    struct mCore *core = mCoreFind(path); if (!core) { say("not a game mGBA knows: %s", name); return 0; }
    if (!core->init(core)) { say("core init failed"); return 0; } mCoreInitConfig(core, NULL);
    unsigned w, h; core->desiredVideoDimensions(core, &w, &h); gw = w; gh = h; vbuf = calloc(256 * 224, 4); shown = calloc(256 * 224, 4); uint32_t *buf = calloc(256 * 224, 4); core->setVideoBuffer(core, buf, w);
    if (!mCoreLoadFile(core, path)) { say("could not load %s", name); core->deinit(core); return 0; } mCoreAutoloadSave(core); core->reset(core);
    struct VFile *vf = VFileOpen(st, O_RDONLY); if (vf) { int ok = mCoreLoadStateNamed(core, vf, 0); vf->close(vf); say("back where you left off: %s", ok ? "yes" : "no"); } sound_rates(core);
    gs = gw >= 240 ? 4 : 5; gx = (W - gw * gs) / 2; gy = 40; fast = 1;
    box(0, 0, W, H, 0xffffff); frame_(gx - 6, gy - 6, gw * gs + 12, gh * gs + 12, 3, 0x000000); draw_pad(); refresh(0, 0, W, H, WAVEFORM_MODE_GC16, 1);
    governor(1); run_disp = 1; pthread_t th; pthread_create(&th, 0, display, 0);
    double t = now(), frame = gw >= 240 ? 280896.0 / 16777216.0 : 70224.0 / 4194304.0, stat = t; int frames = 0, quit = 0, modehit = 0, moded = 0;
    say("playing %s (%ux%u, x%d)", name, w, h, gs);
    while (!quit && !power) { poll_input(); int mode = 0; core->setKeys(core, keys_now(&quit, &mode)); if (mode && !moded) modehit = 1; moded = mode;
        core->runFrame(core); sound_out(core); frames++;
        pthread_mutex_lock(&mu); memcpy(vbuf, buf, gw * gh * 4); fresh = 1; pthread_cond_signal(&cv); pthread_mutex_unlock(&mu);
        if (modehit) { modehit = 0; pthread_mutex_lock(&mu); fast = !fast; pthread_mutex_unlock(&mu); draw_pad(); refresh(0, CTOP - 20, W, H - CTOP + 20, WAVEFORM_MODE_GC16, 0); }
        t += frame; double d = t - now(); if (d > 0) { struct timespec z = {0, (long)(d * 1e9)}; nanosleep(&z, 0); } else if (d < -0.25) t = now();   /* far behind: do not race to catch up */
        if (now() - stat >= 10) { say("%.1f game frames/s, %.1f screen updates/s", frames / (now() - stat), updates / (now() - stat)); frames = updates = 0; stat = now(); } }
    run_disp = 0; pthread_mutex_lock(&mu); pthread_cond_signal(&cv); pthread_mutex_unlock(&mu); pthread_join(th, 0); governor(0);
    vf = VFileOpen(st, O_WRONLY | O_CREAT | O_TRUNC); if (vf) { int ok = mCoreSaveStateNamed(core, vf, SAVESTATE_SAVEDATA | SAVESTATE_RTC); vf->close(vf); say("kept your place: %s", ok ? "yes" : "no"); }
    if (snd >= 0) { close(snd); snd = -1; } npend = 0;
    core->deinit(core);   /* writes the game's own save (.sav) */
    sync(); free(buf); free(vbuf); free(shown); int r = power; power = 0; return !r; }   /* power button: straight back to the reader */

static int child(void) { fbopen(); if (!fb) { say("no screen"); return 1; } inputs();
    for (;;) { int i = pick(); if (i < 0) break; if (!play(names[i])) break; }
    for (int t = 0; t < 100 && tn; t++) { usleep(10000); poll_input(); }   /* hand back only with no finger on the panel */
    return 0; }

/* ---------------- the parent: pause the reader, and always give it back ---------------- */
static int frz[8], nfrz;
static void ungrab(int pid) { char f[64], l[64]; int fds[8], n = 0; snprintf(f, sizeof f, "/proc/%d/fd", pid); DIR *d = opendir(f); struct dirent *e; if (!d) return;   /* from a9boot.c: the reader holds the power button (EVIOCGRAB) */
    while ((e = readdir(d)) && n < 8) { char q[320]; snprintf(q, sizeof q, "/proc/%d/fd/%s", pid, e->d_name); int k = readlink(q, l, 63); if (k <= 0) continue; l[k] = 0; if (!strncmp(l, "/dev/input/event", 16)) fds[n++] = atoi(e->d_name); } closedir(d); if (!n) return;
    int st, ok = 0, free_ = 0; if (ptrace(PTRACE_ATTACH, pid, 0, 0)) { say("buttons: %s", strerror(errno)); return; } if (waitpid(pid, &st, __WALL) != pid || !WIFSTOPPED(st)) { ptrace(PTRACE_DETACH, pid, 0, 0); return; }
    unsigned long was[18], r[18], at = 0; if (!ptrace(PTRACE_GETREGS, pid, 0, was)) { int thumb = was[16] >> 5 & 1;
        for (int o = 0; o <= 8 && !at; o += 2) { errno = 0; unsigned long a = was[15] - o, w = ptrace(PTRACE_PEEKTEXT, pid, (void *)(a & ~3UL), 0); if (errno) continue; if (thumb) { if ((w >> ((a & 2) * 8) & 0xffff) == 0xdf00) at = a; } else if (!(a & 3) && w == 0xef000000) at = a; }
        for (int t = 0; t < 4 && at && ok + free_ < n; t++) for (int i = 0; i < n; i++) { if (!i) ok = free_ = 0; memcpy(r, was, sizeof r); r[0] = fds[i]; r[1] = 0x40044590; r[2] = 0; r[7] = 54; r[12] = 0; r[15] = at; r[17] = (unsigned long)-1; if (ptrace(PTRACE_SETREGS, pid, 0, r)) break;
            for (int k = 0; k < 10; k++) { if (ptrace(PTRACE_SYSCALL, pid, 0, 0) || waitpid(pid, &st, __WALL) != pid || !WIFSTOPPED(st)) break;
                if ((WSTOPSIG(st) & 0x7f) != SIGTRAP || ptrace(PTRACE_GETREGS, pid, 0, r) || r[12] != 1 || r[7] != 54 || r[15] == at) continue; if (!r[0]) ok++; else if ((long)r[0] == -EINVAL) free_++; break; } }
        ptrace(PTRACE_SETREGS, pid, 0, was); }
    ptrace(PTRACE_DETACH, pid, 0, (void *)SIGSTOP); say("buttons: %d of %d free", ok + free_, n); }
static void freeze(const char *name, int let_go) { DIR *d = opendir("/proc"); struct dirent *e; if (!d) return; while ((e = readdir(d))) { int i = atoi(e->d_name); if (i < 2) continue; char p[40], c[64]; snprintf(p, sizeof p, "/proc/%d/comm", i);
        int f = open(p, O_RDONLY | O_CLOEXEC); if (f < 0) continue; int n = read(f, c, 63); close(f); if (n < 1) continue; c[n - 1] = 0; if (strcmp(c, name) || nfrz >= 8) continue;
        if (let_go) ungrab(i); kill(i, SIGSTOP); frz[nfrz++] = i; say("paused %s (%d)", name, i); } closedir(d); }
int main(void) {
    if (getenv("KGBA_CHILD")) return child();
    if (fork()) return 0; setsid(); if (fork()) return 0;   /* away from the menu that started us */
    int z = open("/dev/null", O_RDWR); dup2(z, 0); dup2(z, 1); dup2(z, 2);
    say("starting"); fbopen(); uint32_t *keep = fb ? malloc(W * H * 4) : 0; if (keep) memcpy(keep, fb, W * H * 4);
    freeze("sickel", 0); freeze("nickel", 1);
    sound_helpers("start");
    pid_t c = fork(); if (!c) { setenv("KGBA_CHILD", "1", 1); char me[300]; int k = readlink("/proc/self/exe", me, sizeof me - 1); if (k > 0) { me[k] = 0; execl(me, "kgba", (char *)0); } _exit(child()); }
    int st = 0; if (c > 0) waitpid(c, &st, 0); say("game ended (%s %d)", WIFSIGNALED(st) ? "signal" : "exit", WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st));
    sound_helpers("stop");
    if (keep && fb) { memcpy(fb, keep, W * H * 4); refresh(0, 0, W, H, WAVEFORM_MODE_GC16, 1); }
    for (int i = nfrz - 1; i >= 0; i--) kill(frz[i], SIGCONT); say("the reader is back"); return 0; }
