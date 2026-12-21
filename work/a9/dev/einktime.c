/* einktime: how long the e-paper takes for each kind of update, measured with the screen driver itself.
 * Draws in a 240 x 240 square at the top left, times "update sent" -> "update finished", then puts the square
 * back as it was. Same program on the real Kobo and in the simulator (whose times should match the Kobo's).
 *   einktime [/dev/fb0]       prints one line per kind: fastest, typical and slowest time in ms
 * The numbers go into device/kernel-parts/driver/w_fb.c (ms_a2, ms_du, ms_gray, ms_color, ms_init). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>
#include "../boot/hwtcon_ioctl_cmd.h"

#define S 240
static int fd; static uint8_t *fb; static int bpp, line; static uint32_t mk = 7000;
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void fill(int k, int kind){   /* kind 0: black/white, 1: grays, 2: colors */
	for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
		int stripe = ((x / 20) + (y / 20) + k) & 1; uint32_t c;
		if (kind == 0) c = stripe ? 0x000000 : 0xffffff;
		else if (kind == 1) c = stripe ? 0x404040 : 0xa0a0a0;
		else c = stripe ? 0x2020d0 : 0xd02020;          /* red / blue (bytes: R G B) */
		uint8_t *p = fb + y * line + x * (bpp / 8);
		if (bpp == 32) *(uint32_t *)p = 0xff000000 | c; else if (bpp == 16) *(uint16_t *)p = 0; else *p = stripe ? 0x30 : 0xd0;
	}
}
static uint32_t send(int mode, int full, unsigned flags){
	struct hwtcon_update_data u; memset(&u, 0, sizeof u);
	u.update_region.left = 0; u.update_region.top = 0; u.update_region.width = S; u.update_region.height = S;
	u.waveform_mode = mode; u.update_mode = full ? UPDATE_MODE_FULL : UPDATE_MODE_PARTIAL; u.update_marker = ++mk; u.flags = flags;
	if (ioctl(fd, HWTCON_SEND_UPDATE, &u) < 0) perror("send update");
	return u.update_marker;
}
static void wait_done(uint32_t m){ struct hwtcon_update_marker_data w = { m, 0 }; if (ioctl(fd, HWTCON_WAIT_FOR_UPDATE_COMPLETE, &w) < 0) perror("wait"); }
static int cmp(const void *a, const void *b){ double d = *(const double *)a - *(const double *)b; return d < 0 ? -1 : d > 0; }

int main(int argc, char **argv){
	const char *dev = argc > 1 ? argv[1] : "/dev/fb0";
	struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
	fd = open(dev, O_RDWR); if (fd < 0) { perror(dev); return 1; }
	if (ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f)) { perror("screen info"); return 1; }
	bpp = v.bits_per_pixel; line = f.line_length;
	fb = mmap(0, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); if (fb == MAP_FAILED) { perror("mmap"); return 1; }
	printf("screen %ux%u, %d bits a pixel\n", v.xres, v.yres, bpp);
	uint8_t *keep = malloc(S * line); memcpy(keep, fb, S * line);
	struct { const char *name; int mode, kind, full; unsigned flags; } k[] = {
		{ "A2    (fastest, black/white)", WAVEFORM_MODE_A2, 0, 0, 0 },
		{ "DU    (black/white)", WAVEFORM_MODE_DU, 0, 0, 0 },
		{ "GL16  (grays)", WAVEFORM_MODE_GL16, 1, 0, 0 },
		{ "GC16  (grays, clean)", WAVEFORM_MODE_GC16, 1, 0, 0 },
		{ "GLRC16 (color)", WAVEFORM_MODE_GLRC16, 2, 0, 0 },
		{ "GCC16 (color, clean)", WAVEFORM_MODE_GCC16, 2, 0, 0 },
		{ "AUTO  black/white", WAVEFORM_MODE_AUTO, 0, 0, 0 },
		{ "AUTO  grays", WAVEFORM_MODE_AUTO, 1, 0, 0 },
		{ "AUTO  color", WAVEFORM_MODE_AUTO, 2, 0, 0 },
		{ "GC16 full (flash)", WAVEFORM_MODE_GC16, 1, 1, 0 },
	};
	for (unsigned i = 0; i < sizeof k / sizeof *k; i++) {
		double t[5];
		for (int r = 0; r < 5; r++) { fill(r, k[i].kind); double a = now(); wait_done(send(k[i].mode, k[i].full, k[i].flags)); t[r] = now() - a; }
		qsort(t, 5, sizeof *t, cmp);
		printf("%-30s %4.0f %4.0f %4.0f ms\n", k[i].name, t[0], t[2], t[4]);
	}
	/* top speed: 10 A2 updates of the same square sent at once, then wait for the last */
	{ double a = now(); uint32_t m = 0; for (int r = 0; r < 10; r++) { fill(r, 0); m = send(WAVEFORM_MODE_A2, 0, 0); usleep(5000); } wait_done(m);
	  double t = now() - a; printf("10 A2 updates sent back to back: %.0f ms (merged ones count as one)\n", t); }
	memcpy(fb, keep, S * line); wait_done(send(WAVEFORM_MODE_GC16, 0, 0));
	return 0;
}
