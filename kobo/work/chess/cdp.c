/* cdp: talk to an Android web engine's inspection port (Chrome DevTools Protocol) from the Kobo, as root.
 *   cdp [-s SOCKET] [-k] METHOD [PARAMS_JSON] [METHOD [PARAMS_JSON] ...]
 * Sends each command to the first page and prints each answer on its own line. -k: stay connected afterwards (scripts added with
 * Page.addScriptToEvaluateOnNewDocument only last while connected), until the page's app closes.
 * SOCKET: the abstract socket's name (default: the first "webview_devtools_remote_*" in /proc/net/unix).
 * Build: zig cc -target arm-linux-musleabihf -mcpu=cortex_a7 -Os -static -s -o cdp cdp.c */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/socket.h>
#include <sys/un.h>

static int dial(const char *name) {
    int s = socket(AF_UNIX, SOCK_STREAM, 0); struct sockaddr_un a = {0}; a.sun_family = AF_UNIX;
    size_t n = strlen(name); if (n > sizeof a.sun_path - 2) n = sizeof a.sun_path - 2;
    memcpy(a.sun_path + 1, name, n);                                   /* abstract: starts with a zero byte */
    if (connect(s, (struct sockaddr *)&a, offsetof(struct sockaddr_un, sun_path) + 1 + n) < 0) { perror("connect"); exit(1); }
    return s;
}
static void put(int s, const void *b, size_t n) { const char *p = b; while (n) { ssize_t w = write(s, p, n); if (w <= 0) { perror("write"); exit(1); } p += w; n -= w; } }
static void get(int s, void *b, size_t n) { char *p = b; while (n) { ssize_t r = read(s, p, n); if (r <= 0) exit(r ? 1 : 0); p += r; n -= r; } }
static char *readall_http(int s, size_t *len) {                       /* an HTTP answer: headers, then Content-Length bytes */
    size_t cap = 1 << 16, n = 0; char *b = malloc(cap); long body = -1; char *h;
    for (;;) {
        if (n + 1 >= cap) b = realloc(b, cap *= 2);
        ssize_t r = read(s, b + n, cap - n - 1); if (r <= 0) break; n += r; b[n] = 0;
        if (!(h = strstr(b, "\r\n\r\n"))) continue;
        char *cl = strcasestr(b, "Content-Length:"); if (!cl) continue;
        body = atol(cl + 15); if ((long)(n - (h + 4 - b)) >= body) break;
    }
    *len = n; return b;
}
static char *frame(int s, size_t *len) {                              /* one whole message (joins continuation frames) */
    size_t n = 0; char *m = NULL; unsigned char h[2];
    for (;;) {
        get(s, h, 2); uint64_t l = h[1] & 0x7f;
        if (l == 126) { unsigned char e[2]; get(s, e, 2); l = (e[0] << 8) | e[1]; }
        else if (l == 127) { unsigned char e[8]; get(s, e, 8); l = 0; for (int i = 0; i < 8; i++) l = (l << 8) | e[i]; }
        m = realloc(m, n + l + 1); get(s, m + n, l); n += l; m[n] = 0;
        int op = h[0] & 0x0f;
        if (op == 8) exit(0);                                           /* closed */
        if (op == 9 || op == 10) { n -= l; continue; }                  /* ping/pong: skip */
        if (h[0] & 0x80) { *len = n; return m; }
    }
}
static void send_text(int s, const char *t) {
    size_t n = strlen(t); unsigned char h[14]; int k = 0; h[k++] = 0x81;
    if (n < 126) h[k++] = 0x80 | n;
    else if (n < 65536) { h[k++] = 0x80 | 126; h[k++] = n >> 8; h[k++] = n; }
    else { h[k++] = 0x80 | 127; for (int i = 7; i >= 0; i--) h[k++] = (uint64_t)n >> (8 * i); }
    unsigned char mask[4] = {0x37, 0xa1, 0x5c, 0x0e}; memcpy(h + k, mask, 4); k += 4; put(s, h, k);
    char *b = malloc(n); for (size_t i = 0; i < n; i++) b[i] = t[i] ^ mask[i & 3]; put(s, b, n); free(b);
}
int main(int argc, char **argv) {
    const char *sock = NULL; int keep = 0, i = 1; static char found[108];
    for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (!strcmp(argv[i], "-k")) keep = 1;
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) sock = argv[++i];
        else { fprintf(stderr, "cdp [-s SOCKET] [-k] METHOD [PARAMS_JSON] ...\n"); return 2; }
    }
    if (!sock) {
        FILE *f = fopen("/proc/net/unix", "r"); char line[512];
        while (f && fgets(line, sizeof line, f)) { char *p = strstr(line, "@webview_devtools_remote_"); if (!p) p = strstr(line, "@chrome_devtools_remote");
            if (p) { sscanf(p + 1, "%107s", found); sock = found; break; } }
        if (f) fclose(f);
        if (!sock) { fprintf(stderr, "No web engine with an inspection port is running.\n"); return 1; }
    }
    int s = dial(sock); size_t n;
    const char *q = "GET /json HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"; put(s, q, strlen(q));
    char *list = readall_http(s, &n); close(s);
    char *p = strstr(list, "/devtools/page/"); if (!p) { fprintf(stderr, "No page to talk to:\n%s\n", list); return 1; }
    char path[256]; int k = 0; while (p[k] && p[k] != '"' && k < 255) { path[k] = p[k]; k++; } path[k] = 0;
    s = dial(sock); char req[512];
    snprintf(req, sizeof req, "GET %s HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
             "Sec-WebSocket-Key: a29ib2tvYm9rb2Jva29ibw==\r\nSec-WebSocket-Version: 13\r\n\r\n", path);
    put(s, req, strlen(req));
    char hb[4096]; size_t hn = 0;                                       /* read the 101 answer up to its blank line, byte by byte */
    while (hn < sizeof hb - 1) { get(s, hb + hn, 1); hn++; hb[hn] = 0; if (hn >= 4 && !memcmp(hb + hn - 4, "\r\n\r\n", 4)) break; }
    if (!strstr(hb, " 101 ")) { fprintf(stderr, "Not accepted:\n%s\n", hb); return 1; }
    int id = 0;
    for (; i < argc; i++) {
        const char *method = argv[i], *params = "{}";
        if (i + 1 < argc && argv[i + 1][0] == '{') params = argv[++i];
        size_t m = strlen(method) + strlen(params) + 64; char *msg = malloc(m);
        snprintf(msg, m, "{\"id\":%d,\"method\":\"%s\",\"params\":%s}", ++id, method, params); send_text(s, msg); free(msg);
        char want[32]; snprintf(want, sizeof want, "{\"id\":%d,", id);   /* answers start with their id; events have none */
        for (;;) { char *r = frame(s, &n); int mine = !strncmp(r, want, strlen(want)); if (mine) puts(r), fflush(stdout); free(r); if (mine) break; }
    }
    if (keep) for (;;) { char *r = frame(s, &n); free(r); }                 /* stay, so added scripts stay */
    return 0;
}
