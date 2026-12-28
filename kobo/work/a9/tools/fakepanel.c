/* fakepanel: the real Kobo's touch panel (cyttsp5_mt, driver style MT_A) for the simulator. Sends what Kobo's kernel source says the driver sends.
 * fakepanel WIDTH PRESSURE & then: echo "tap X Y" > /tmp/panel  |  echo "swipe X1 Y1 X2 Y2" > /tmp/panel   (upright screen positions) */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <linux/input.h>
#include <linux/uinput.h>
struct ev { uint32_t s, u; uint16_t t, c; int32_t v; }; static int u, W = 0, P = 60, id;
static void e(int t, int c, int v) { struct ev x = {0, 0, t, c, v}; write(u, &x, sizeof x); }
static void fr(int ax, int ay) { int x = ay, y = 1072 - ax; e(1, BTN_TOOL_FINGER, 1); e(1, BTN_TOOL_PEN, 0); e(1, BTN_TOUCH, 1); e(3, ABS_MT_TRACKING_ID, id); e(3, ABS_MT_DISTANCE, 0); e(3, ABS_MT_POSITION_X, x); e(3, ABS_MT_POSITION_Y, y); e(3, ABS_MT_PRESSURE, P);
    e(3, ABS_X, x); e(3, ABS_Y, y); e(3, ABS_PRESSURE, 1024); e(3, ABS_MT_TOUCH_MAJOR, W); e(3, ABS_MT_TOUCH_MINOR, W); e(3, ABS_MT_ORIENTATION, 0); e(0, SYN_MT_REPORT, 0); e(0, SYN_REPORT, 0); usleep(10000); }
static void up(void) { e(3, ABS_PRESSURE, 0); e(1, BTN_TOUCH, 0); e(1, BTN_TOOL_FINGER, 0); e(1, BTN_TOOL_PEN, 0); e(0, SYN_REPORT, 0); id = (id + 1) % 15; }
int main(int c, char **v) { if (c > 1) W = atoi(v[1]); if (c > 2) P = atoi(v[2]); u = open("/dev/uinput", O_WRONLY); if (u < 0) { perror("uinput"); return 1; }
    int k[] = {BTN_TOUCH, BTN_TOOL_FINGER, BTN_TOOL_PEN, KEY_POWER}, a[][2] = {{ABS_X, 0}, {ABS_Y, 0}, {ABS_PRESSURE, 0}, {ABS_MT_POSITION_X, 1447}, {ABS_MT_POSITION_Y, 1071}, {ABS_MT_PRESSURE, 255}, {ABS_MT_TRACKING_ID, 15}, {ABS_MT_TOUCH_MAJOR, 255}, {ABS_MT_TOUCH_MINOR, 255}, {ABS_MT_ORIENTATION, 127}, {ABS_MT_TOOL_TYPE, 1}, {ABS_MT_DISTANCE, 255}};
    ioctl(u, UI_SET_EVBIT, EV_KEY); ioctl(u, UI_SET_EVBIT, EV_ABS); ioctl(u, UI_SET_EVBIT, EV_REL); ioctl(u, UI_SET_PROPBIT, INPUT_PROP_DIRECT); struct uinput_user_dev d; memset(&d, 0, sizeof d); strcpy(d.name, "cyttsp5_mt");
    for (unsigned i = 0; i < 4; i++) ioctl(u, UI_SET_KEYBIT, k[i]); for (unsigned i = 0; i < 12; i++) { ioctl(u, UI_SET_ABSBIT, a[i][0]); d.absmax[a[i][0]] = a[i][1]; }
    if (write(u, &d, sizeof d) != sizeof d || ioctl(u, UI_DEV_CREATE)) { perror("create"); return 1; } unlink("/tmp/panel"); mkfifo("/tmp/panel", 0600);
    for (;;) { FILE *f = fopen("/tmp/panel", "r"); char l[99]; int x, y, p, q; while (f && fgets(l, 99, f)) { if (sscanf(l, "tap %d %d", &x, &y) == 2) { for (int i = 0; i < 8; i++) fr(x, y); up(); } else if (sscanf(l, "swipe %d %d %d %d", &x, &y, &p, &q) == 4) { for (int i = 0; i <= 30; i++) fr(x + (p - x) * i / 30, y + (q - y) * i / 30); up(); } } if (f) fclose(f); } }
