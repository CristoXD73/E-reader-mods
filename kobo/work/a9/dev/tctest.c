/* tctest DEVICE: reads a touch device and prints what a9touch would hand to Android (touchconv.h). For testing a9dev's fake fingers in the simulator. */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <linux/input.h>
#define W 1072
#define H 1448
struct ev { uint32_t sec, usec; uint16_t type, code; int32_t value; };
#include "../boot/touchconv.h"
int main(int c, char **v) { int fd = open(v[1], O_RDONLY); struct ev in[64], out[64]; int n; if (fd < 0) return 1;
    setvbuf(stdout, 0, _IOLBF, 0);
    while ((n = read(fd, in, sizeof in)) > 0) for (int i = 0; i < n / (int)sizeof *in; i++) { int k = tc_feed(in + i, out); for (int j = 0; j < k; j++) {
            if (out[j].type == EV_ABS && out[j].code == ABS_MT_POSITION_X) printf("x=%d ", out[j].value); else if (out[j].type == EV_ABS && out[j].code == ABS_MT_POSITION_Y) printf("y=%d ", out[j].value);
            else if (out[j].type == EV_KEY && out[j].code == BTN_TOUCH) printf("%s ", out[j].value ? "DOWN" : "UP"); else if (out[j].type == EV_SYN) printf("|\n"); } } return 0; }
