"""fall.py : the exit. The flower-head character (walker.py) trips, throws up his arms, falls flat on his face, and his cigarette lands next to him.
Same curves and coordinates as walker.py (sketch pixels), but the box is as wide as the screen. Every frame is one row of T."""
import numpy as np
from PIL import Image, ImageDraw
from walker import curve, oval, turn, Both, CW, CH, GROUND
S = 1.6                                                     # a bit smaller than the loading screen (1.92): lying down he is as long as the screen is wide
COLS, ROWS, SS = 134, 60, 3
OX, OY = 432. - 985 / S, GROUND - (ROWS * CH - 8) / S          # standing, his middle is 820 pixels from the left edge: room to fall to the left
PIV = np.array([432., GROUND])                                # the toe he goes over
def ease(a, b, u): u = min(1, max(0, u)); return a + (b - a) * u * u * (3 - 2 * u)

# lean: degrees he has tipped over. lift: raised off the floor. arm: cigarette arm up, arm2: the other arm, flop: ears, sway: flower (+ back, - forward),
# kick: (left foot, right foot) thrown up behind him. walk: step phase, dx: where he is. eye: o open, O shock, x out. cig: None = in his hand, else (x, y, turn). fx: extras
def K(lean=0, lift=0, arm=0, arm2=0, flop=0, sway=0, kick=(0, 0), walk=None, dx=0, eye="o", cig=None, fx=(), smoke=0, squash=1.0):
    return dict(lean=lean, lift=lift, arm=arm, arm2=arm2, flop=flop, sway=sway, kick=kick, walk=walk, dx=dx, eye=eye, cig=cig, fx=fx, smoke=smoke, squash=squash)
def draw(k, width=2.3):
    im = Image.new("L", (COLS * CW * SS, ROWS * CH * SS), 255); im2 = im.copy(); g = Both(im, im2); tau = 2 * np.pi
    th = np.radians(-k["lean"])
    def raw(p): return [((x - OX) * S * SS, (y - OY) * S * SS) for x, y in p]
    def tip(p):                                              # the whole figure goes over his toe; squash: pressed flat against the floor
        p = np.asarray(p, float); d = p - PIV; q = np.stack([d[:, 0] * np.cos(th) - d[:, 1] * np.sin(th), d[:, 0] * np.sin(th) + d[:, 1] * np.cos(th)], 1) + PIV
        q[:, 1] = GROUND + (q[:, 1] - GROUND) * k["squash"] - k["lift"]; q[:, 0] += k["dx"]; return q
    px = lambda p: raw(tip(p))
    def stroke(q, n=1.0):
        r = width * n * S * SS / 2; g.line(q, fill=0, width=max(1, int(round(2 * r))), joint="curve")
        for x, y in (q[0], q[-1]): g.ellipse((x - r, y - r, x + r, y + r), fill=0)
    def line(p, n=1.0): stroke(px(p), n)
    def shape(p, fill=255, n=1.0): g.polygon(px(p), fill=fill); line(np.vstack([p, p[:1]]), n)
    w = tau * (k["walk"] or 0) / 8; on = k["walk"] is not None
    bob, rock = (-4.5 * abs(np.sin(w)), 2.6 * np.sin(w)) if on else (0, 0); hip = np.array([457., 606.])
    def body(p): q = turn(np.asarray(p, float), hip, rock); q[:, 1] += bob; return q
    sway = k["sway"] + (5.5 * np.sin(w - 1.1) if on else 0)
    def stem(p):
        p = np.asarray(p, float); u = np.clip((352 - p[:, 1]) / 126, 0, 1.35) ** 1.5; a = np.radians(sway) * u; d = p - np.array([424., 352.])
        return body(np.stack([424 + d[:, 0] * np.cos(a) - d[:, 1] * np.sin(a), 352 + d[:, 0] * np.sin(a) + d[:, 1] * np.cos(a)], 1))
    def foot(ph):
        ph %= 1.0; half = 16 / S * 2
        if ph < .5: return np.array([-half + 4 * half * ph, 0.])
        u = (ph - .5) * 2; return np.array([half - 2 * half * (u - np.sin(tau * u) / tau * .6), -17 * np.sin(np.pi * u)])
    def leg(x, ph, kick):
        d = foot(ph) if on else np.zeros(2); top = body([[x, 604.]])[0]; an = np.array([x + d[0], GROUND - 4 + d[1]])
        if kick: an = turn([an], top, -kick)[0]                                             # swings up behind him
        knee = (top + an) / 2 + np.array([-5 * (d[1] < -1) - 1.5 - .12 * abs(kick), 0])
        for s in (-1, 1): line(curve([top + [6.5 * s, 0], knee + [6.2 * s, 0], an + [5.2 * s, -1]]), .95)
        shape(turn(curve([an + [-17, 3], an + [-9, -3.5], an + [4, -3], an + [10, 3]]), an, -kick))
    def cigarette(c, deg):                                                                    # centre, turn
        q = turn(np.array([(-33, -8.5), (33, -8.5), (33, 8.5), (-33, 8.5)]) + c, c, deg); g.polygon(raw(q), fill=255); stroke(raw(np.vstack([q, q[:1]])), .95)
        f = turn(np.array([(15, -8.5), (15, 8.5)]) + c, c, deg); stroke(raw(f), .9); e = turn(np.array([(-33, 0)]) + c, c, deg); return e[0]
    def smoke(t, n, h, ph):                                                                     # rises from the glowing end
        u = np.linspace(0, 1, 50); x = t[0] + (u ** .8) * 15 * np.sin(tau * (1.5 * u) - ph); y = t[1] - 6 - h * u; g.on = False; seg = []
        for i in range(50):
            if np.sin(tau * (2.2 * u[i]) - ph) > -.75 or u[i] < .35: seg.append((x[i], y[i]))
            elif len(seg) > 2: stroke(raw(seg), n); seg = []
            else: seg = []
        if len(seg) > 2: stroke(raw(seg), n)
        g.on = True
    held = k["cig"] is None
    def hand(p): return body(turn(np.asarray(p, float), np.array([440., 488.]), k["arm"] + (4 * np.sin(w + .6) if on else 0)))
    if held: smoke(tip(hand([[314, 519]]))[0], .85, 150 * (1 - min(1, k["lean"] / 30)) + 12, k["smoke"])
    for f in k["fx"]:                                                                           # rays and dust go behind him
        if f[0] == "lines":                                                                     # rays of the bonk
            (_, x, y, r0, r1, a0, a1, n) = f
            for a in np.radians(np.linspace(a0, a1, n)): stroke(raw([(x + r0 * np.cos(a), y - r0 * np.sin(a)), (x + r1 * np.cos(a), y - r1 * np.sin(a))]), 1.1)
        if f[0] == "dust":
            for x, y, r in f[1]: stroke(raw(curve([(x - r, y), (x - r * .8, y - r * .7), (x, y - r), (x + r * .8, y - r * .7), (x + r, y)])), .9)
    shape(turn(body(curve([(399, 402), (386, 386), (376, 364), (377, 345), (389, 357), (402, 378)], True)), body([[398, 396]])[0], -k["flop"]))
    ph = (k["walk"] or 0) / 8; leg(481, ph + .5, k["kick"][1]); leg(441, ph, k["kick"][0])
    a = hand(curve([(440, 478), (432, 494), (417, 503), (397, 501), (381, 487)])); b = hand(curve([(374, 497), (386, 510), (406, 518), (431, 515)])); g.polygon(px(np.vstack([a, b])), fill=255); line(a); line(b)
    if held: c = hand([(319, 511), (373, 473), (383, 487), (329, 526)]); shape(c); line(hand([(359, 483), (368, 497)]), .9); line(hand(curve([(381, 487), (376, 489), (374, 497)])))
    else:                                                                                       # an empty, open hand
        for p in ([(381, 487), (368, 478), (360, 480)], [(379, 490), (360, 488), (352, 492)], [(376, 495), (362, 500), (358, 507)]): line(hand(curve(p)), .95)
    shape(body(curve([(440, 468), (439, 482), (428, 510), (415, 548), (411, 580), (419, 602), (440, 614), (466, 614), (490, 603), (499, 572), (498, 530), (493, 500), (502, 474), (507, 440), (470, 440)], True)))
    na = lambda p: body(turn(np.asarray(p, float), np.array([474., 500.]), k["arm2"] - (13 * np.sin(w) if on else 0)))
    q = na(curve([(462, 508), (463, 540), (458, 574), (463, 586), (470, 589), (475, 578), (477, 545), (486, 505)])); g.polygon(px(q), fill=255); line(q); line(na([(465, 577), (464, 588)]), .8); line(na([(470, 578), (470, 589)]), .8)
    hl = curve([(350, 231), (374, 264), (393, 303), (402, 340), (398, 367), (396, 396), (402, 426), (417, 452), (440, 471)]); hr = curve([(505, 452), (511, 410), (497, 372), (470, 353), (437, 345), (424, 314), (409, 284), (384, 250), (357, 226)])
    lo, hi = stem(hl), stem(hr); g.polygon(px(np.vstack([lo, body([(470, 470)]), hi])), fill=255); line(lo); line(hi[14:])
    if k["eye"] == "x":
        for s in (-1, 1): line(body([(429, 404 - 18 * s), (465, 404 + 18 * s)]), 1.3)
    else:
        big = k["eye"] == "O"; shape(body(oval((447, 404), 22 if big else 20, 19 if big else 13, -9))); g.polygon(px(body(oval((446 if big else 448, 403), 5 if big else 8.2, 5.4 if big else 8.6))), fill=0)
    shape(turn(body(curve([(497, 383), (520, 362), (548, 350), (542, 380), (526, 406), (506, 430), (488, 438), (480, 426), (485, 403)], True)), body([[486, 410]])[0], k["flop"]))
    fc = np.array([[349., 226.]]); top = stem(fc)[0]; spin = sway * 1.2 + rock; fl = lambda p: turn(np.asarray(p, float) - fc + top, top, spin)
    for c, rx, ry, d in (((371, 189), 17, 15, 20), ((304, 217), 14, 18, 20), ((386, 236), 13, 12, 0), ((347, 252), 17, 13, 0)): shape(fl(oval(c, rx, ry, d)))
    for c, rx, ry, d in (((382, 211), 19, 26, 28), ((320, 245), 27, 19, -8), ((337, 203), 21, 27, -8)): shape(fl(oval(c, rx, ry, d)))
    shape(fl(oval((349, 226), 6.5, 6.5)))
    if not held:
        e = cigarette(np.array(k["cig"][:2]), k["cig"][2])
        if "puff" in k["fx"]: smoke(e, .85, 110, k["smoke"])
    for f in k["fx"]:
        if f[0] == "star":
            for x, y, r, t in f[1]: a = np.radians(np.arange(11) * 36 - 90 + t); rr = np.where(np.arange(11) % 2 == 0, r, r * .42); p = np.stack([x + rr * np.cos(a), y + rr * np.sin(a)], 1); g.polygon(raw(p), fill=255); stroke(raw(p), .9)
    return [np.asarray(v.resize((COLS * CW, ROWS * CH), Image.LANCZOS), np.float32) / 255 for v in (im, im2)]
