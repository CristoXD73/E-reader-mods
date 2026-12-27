/* touchconv.h: turns what a touch panel reports into upright Android touches. Understands both styles of Linux touch drivers:
 *   B (slots): ABS_MT_SLOT says which finger, TRACKING_ID -1 says it left. Fingers that did not change are not repeated.
 *   A (no slots): every finger is listed in every report, each one closed by SYN_MT_REPORT; a finger that is missing has left. Lifting the last
 *     finger is an empty report, BTN_TOUCH 0, or a contact with pressure / size 0, depending on the driver. The real Kobo (cyttsp5) does BTN_TOUCH 0 and can report
 *     width 0 for a finger that IS there: so while BTN_TOUCH is 1, pressure and size 0 mean nothing. (First try on the real Kobo, 14 Dec: no tap arrived.)
 *   Last resort for style A: BTN_TOUCH is 1 but no finger was listed: use the plain ABS_X / ABS_Y that Kobo's own reader uses.
 * Needs: W, H, struct ev (type, code, value), the codes of linux/input.h. tc_feed() returns how many events it put in out[] (at most 64). */
static struct { int on, id, x, y, was, wid, wx, wy, seen; } tc[10]; static int tc_slot, tc_slots, tc_a, tc_aid = -1, tc_ax = -1, tc_ay = -1, tc_lift, tc_touch = -1, tc_down, tc_next = 1, tc_single, tc_key = -1, tc_sx = -1, tc_sy = -1;
static int tc_clip(int v, int m) { return v < 0 ? 0 : v > m ? m : v; }
static void tc_contact(void) { /* style A: one finger is complete */
    if (tc_ax < 0 || tc_ay < 0) { tc_aid = -1; tc_lift = 0; return; } int f = -1;
    if (!tc_lift) { for (int i = 0; i < 10 && tc_aid >= 0; i++) if (tc[i].on && tc[i].id == tc_aid && !tc[i].seen) f = i; /* same finger as before */
        if (tc_aid < 0) for (int i = 0, best = 1 << 30; i < 10; i++) if (tc[i].on && !tc[i].seen) { int dx = tc[i].x - (W - 1 - tc_ay), dy = tc[i].y - tc_ax, q = dx * dx + dy * dy; if (q < best) { best = q; f = i; } }
        for (int i = 0; i < 10 && f < 0; i++) if (!tc[i].on) f = i;
        if (f >= 0) { tc[f].on = tc[f].seen = 1; tc[f].id = tc_aid; tc[f].x = W - 1 - tc_clip(tc_ay, W - 1); tc[f].y = tc_clip(tc_ax, H - 1); } }
    tc_ax = tc_ay = tc_aid = -1; tc_lift = 0; }
static int tc_feed(const struct ev *e, struct ev *out) { int k = 0;
#define TC_OUT(t, c, v) (out[k] = *e, out[k].type = (t), out[k].code = (c), out[k].value = (v), k++)
    if (e->type == EV_KEY && e->code == BTN_TOUCH) { tc_touch = e->value; tc_key = e->value != 0; return 0; }
    if (e->type == EV_ABS) switch (e->code) {
        case ABS_MT_SLOT: tc_slots = 1; tc_slot = e->value >= 0 && e->value < 10 ? e->value : 0; return 0;
        case ABS_MT_TRACKING_ID: if (tc_slots) { tc[tc_slot].on = e->value >= 0; if (e->value >= 0) tc[tc_slot].id = e->value; } else { tc_aid = e->value; tc_single = e->value < 0; } return 0;
        case ABS_MT_POSITION_X: if (tc_slots) tc[tc_slot].y = tc_clip(e->value, H - 1); else tc_ax = e->value; return 0;
        case ABS_MT_POSITION_Y: if (tc_slots) tc[tc_slot].x = W - 1 - tc_clip(e->value, W - 1); else tc_ay = e->value; return 0;
        case ABS_MT_PRESSURE: case ABS_MT_TOUCH_MAJOR: if (!tc_slots) tc_lift = e->value == 0 && tc_key != 1; return 0;
        case ABS_X: tc_sx = e->value; return 0;
        case ABS_Y: tc_sy = e->value; return 0;
        default: return 0; }
    if (e->type != EV_SYN) return 0;
    if (e->code == SYN_MT_REPORT) { tc_a = 1; tc_contact(); return 0; }
    if (e->code != SYN_REPORT) return 0;
    if (!tc_slots) { if (!tc_a && (tc_ax >= 0 || tc_ay >= 0 || tc_aid >= 0 || tc_single || tc_touch >= 0)) { /* a slot driver that only ever used finger 0: the kernel does not repeat "slot 0" */
            if (tc_single) tc[0].on = 0; else { if (tc_ax >= 0) tc[0].y = tc_clip(tc_ax, H - 1); if (tc_ay >= 0) tc[0].x = W - 1 - tc_clip(tc_ay, W - 1); if (tc_aid >= 0 || (tc_touch == 1 && (tc_ax >= 0 || tc_ay >= 0))) tc[0].on = 1; if (tc_aid >= 0) tc[0].id = tc_aid; }
            tc_ax = tc_ay = tc_aid = -1; tc_lift = tc_single = 0; }
        else if (tc_a) for (int i = 0; i < 10; i++) { if (!tc[i].seen) tc[i].on = 0; tc[i].seen = 0; } }
    if (tc_touch == 0) for (int i = 0; i < 10; i++) tc[i].on = 0;
    if (!tc_slots && tc_key == 1 && tc_sx >= 0 && tc_sy >= 0) { int n = 0; for (int i = 0; i < 10; i++) n += tc[i].on; if (!n || (n == 1 && tc[0].on && tc[0].id == -2)) { tc[0].on = 1; tc[0].id = -2; tc[0].x = W - 1 - tc_clip(tc_sy, W - 1); tc[0].y = tc_clip(tc_sx, H - 1); } }
    tc_touch = -1; int any = 0;
    for (int i = 0; i < 10; i++) { any |= tc[i].on; int fresh = tc[i].on && (!tc[i].was || (tc_slots && tc[i].id != tc[i].wid)), moved = tc[i].on && (tc[i].x != tc[i].wx || tc[i].y != tc[i].wy);
        if (!fresh && !moved && tc[i].on == tc[i].was) continue; TC_OUT(EV_ABS, ABS_MT_SLOT, i);
        if (!tc[i].on) TC_OUT(EV_ABS, ABS_MT_TRACKING_ID, -1); else { if (fresh) { TC_OUT(EV_ABS, ABS_MT_TRACKING_ID, tc_next); tc_next = tc_next % 60000 + 1; } TC_OUT(EV_ABS, ABS_MT_POSITION_X, tc[i].x); TC_OUT(EV_ABS, ABS_MT_POSITION_Y, tc[i].y); }
        tc[i].was = tc[i].on; tc[i].wid = tc[i].id; tc[i].wx = tc[i].x; tc[i].wy = tc[i].y; }
    if (any != tc_down) { tc_down = any; TC_OUT(EV_KEY, BTN_TOUCH, any); }
    if (k) TC_OUT(EV_SYN, SYN_REPORT, 0); return k; }
