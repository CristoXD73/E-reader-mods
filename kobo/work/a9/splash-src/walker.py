"""walker.py : the flower-head character from the pencil sketch, redrawn as curves (same coordinates as the photo) and made to walk.
draw(f) returns one frame of line art, dark lines on white, sized to the character grid, plus where he is solid and how dark each
part of him is (soft light from the upper left: rounded parts, the far side darker, parts in front casting a shadow on parts behind)
and his shadow on the ground. He walks left, the way he faces."""
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import distance_transform_edt, gaussian_filter
CW, CH = 8, 14                       # one character on the Kobo screen, in pixels
BELOW = 2                            # rows under the ground line that belong to him: his shadow on the ground
COLS, ROWS = 100, 68 + BELOW          # the box he lives in, in characters; row ROWS-1-BELOW is the ground line
S = 1.92                             # sketch pixels -> Kobo pixels
SS = 3                               # drawn larger, then shrunk, for smooth lines
N = 10                               # frames in one walk cycle (two steps, five frames each); he moves 2 characters per frame
STEP = 2 * CW / S                    # ground covered per frame, in sketch pixels
V = N * STEP                         # ground covered in one cycle
GROUND = 638.0
SOLE = GROUND - 1                    # the bottom of his feet
MID = 458.0                          # his middle: the box is centred on it, so turning around keeps him in place
OX, OY = MID - COLS * CW / 2 / S, GROUND - ((ROWS - BELOW) * CH - 8) / S     # sketch point at the box's top left
LEGUP = 14                           # body raised this much above the sketch: a little more leg to walk with
HIPY, THIGH, SHIN = 606, 22.5, 22.5         # hip in sketch coordinates (body() lifts it with the rest of him)
LIGHT = np.array([-.55, -.62, .56]); LIGHT /= np.linalg.norm(LIGHT)                  # from the upper left, a little in front
# one step: contact (heel down), down (takes the weight), passing (other foot goes by), up (pushes off the toes); keys over the step, 0..1
BOB = ([0, .2, .45, .75, 1], [1.5, 4.0, -1.0, -5.0, 1.5])                            # body height, + is lower
STANCE_A = ([0, .08, .28, .4, .5], [18, 0, 0, -16, -34])                              # foot on the ground (leg phase 0..1/2): toes up, flat, heel up
SWING = ([0, .2, .4, .6, .8, 1], [0, .08, .35, .68, .93, 1], [0, 9, 12, 10, 5, 0], [-34, -30, -14, 0, 12, 18])   # foot in the air: how far forward, lift, angle
STAND = 2.0                          # body height when he stops

def curve(p, closed=False, n=12):    # smooth line through the points
    p = np.asarray(p, float); q = np.vstack([p[-1], p, p[0], p[1]]) if closed else np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]])
    t = np.linspace(0, 1, n, endpoint=False)[:, None]; o = []
    for i in range(1, len(q) - 2):
        a, b, c, d = q[i - 1:i + 3]; o.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3))
    if not closed: o.append(p[-1:])
    return np.vstack(o)
def oval(c, rx, ry, deg=0, n=40):
    t = np.linspace(0, 2 * np.pi, n, endpoint=False); a = np.radians(deg); x, y = rx * np.cos(t), ry * np.sin(t)
    return np.stack([c[0] + x * np.cos(a) - y * np.sin(a), c[1] + x * np.sin(a) + y * np.cos(a)], 1)
def turn(p, c, deg): a = np.radians(deg); d = np.asarray(p, float) - c; return np.stack([d[:, 0] * np.cos(a) - d[:, 1] * np.sin(a), d[:, 0] * np.sin(a) + d[:, 1] * np.cos(a)], 1) + c
def rot(v, deg): return turn(np.asarray([v], float), np.zeros(2), deg)[0]

def bob_at(f): return float(np.interp((f % (N / 2)) / (N / 2), *BOB))
def foot_at(s, hx):
    """Leg phase s (0 = heel touches down, .5 = toes leave the ground) -> ankle, foot angle (+ = toes up). On the ground the foot does not slide:
    it moves back exactly as fast as he walks, rolling over the heel, then flat, then over the toes."""
    s %= 1.0; x0 = hx + 10 - V * .25                                                    # flat foot right under the hip in the middle of its time down
    def planted(s):
        a = float(np.interp(s, *STANCE_A)); heel = np.array([x0 + V * s, SOLE])
        return (heel + rot([-10, -3], a), a) if a >= 0 else (heel + [-27, 0] + rot([17, -3], a), a)
    if s < .5: return planted(s)
    u = (s - .5) * 2; a0, _ = planted(.5); a1, _ = planted(0.)
    k = float(np.interp(u, SWING[0], SWING[1])); lift = float(np.interp(u, SWING[0], SWING[2])); ang = float(np.interp(u, SWING[0], SWING[3]))
    return a0 + (a1 - a0) * k - [0, lift], ang
def knee_at(h, a):                   # two straight bones; the knee bends forward (the way he walks)
    d = a - h; L = np.hypot(*d); L = min(L, THIGH + SHIN - 1e-3); u = d / max(np.hypot(*d), 1e-6)
    p = (THIGH ** 2 - SHIN ** 2 + L ** 2) / (2 * L); q = np.sqrt(max(THIGH ** 2 - p ** 2, 0)); n = np.array([-u[1], u[0]])
    k1, k2 = h + u * p + n * q, h + u * p - n * q; return k1 if k1[0] < k2[0] else k2

class Both:                          # draws the line art, the same shapes filled in (where he hides what is behind him), and remembers each part for the shading
    def __init__(s, a, b): s.a, s.b, s.on, s.parts = ImageDraw.Draw(a), ImageDraw.Draw(b), True, []
    def line(s, q, fill=0, **k): s.a.line(q, fill=fill, **k); s.on and s.b.line(q, fill=0, **k)
    def ellipse(s, q, fill=0): s.a.ellipse(q, fill=fill); s.on and s.b.ellipse(q, fill=0)
    def polygon(s, q, fill=0, kind="round"):
        s.a.polygon(q, fill=fill); s.on and s.b.polygon(q, fill=0)
        if fill == 255 and kind: s.parts.append((q, kind))
def shading(parts, w, h):
    """Darkness 0..1 of every dot of him (1x). Each part is puffed up into a rounded shape and lit; parts drawn later sit in front
    and drop a shadow on what is behind them, down and away from the light."""
    sd = np.zeros((h, w), np.float32); have = np.zeros((h, w), bool); off = (5, 6)               # shadow offset, right and down
    for q, kind in parts:
        im = Image.new("L", (w, h), 0); d = ImageDraw.Draw(im); p = [(x / SS, y / SS) for x, y in q]; d.polygon(p, fill=255); d.line(p + p[:1], fill=255, width=3)
        m = np.asarray(im) > 127
        if not m.any(): continue
        ys, xs = np.where(m); y0, y1, x0, x1 = max(ys.min() - 12, 0), min(ys.max() + 13, h), max(xs.min() - 12, 0), min(xs.max() + 13, w); mc = m[y0:y1, x0:x1]
        cast = np.zeros_like(m); cast[off[1]:, off[0]:] = m[:-off[1], :-off[0]]; cast &= have & ~m; sd[cast] = np.minimum(1, sd[cast] + .32)
        if kind == "flat": s = np.zeros(mc.shape, np.float32)
        else:
            dt = distance_transform_edt(np.pad(mc, 1))[1:-1, 1:-1]; R = min(dt.max(), 70.0); dd = np.minimum(dt, R); ht = gaussian_filter(np.sqrt(np.maximum(0, 2 * R * dd - dd * dd)), 1.2)
            gy, gx = np.gradient(ht); n = np.stack([-gx, -gy, np.ones_like(ht)]); n /= np.linalg.norm(n, axis=0)
            lam = np.clip(np.tensordot(LIGHT, n, 1), 0, 1); s = np.clip((1 - lam - .42) / .5, 0, 1)
            if kind == "far": s = .45 + .55 * s                                               # the far ear, arm and leg are in his own shade
        blk = sd[y0:y1, x0:x1]; blk[mc] = s[mc]; have[y0:y1, x0:x1] |= mc
    return sd, have

def draw(f, blink=False, width=2.3, face=1.0, smoke=None, stand=False):
    """face: 1 looks left, -1 looks right, between = part way through turning. smoke: its own clock. stand: stopped, both feet down flat.
    Returns lines, solid (Kobo size, 0 = dark), shade (0..1, 0 = lit), where he is, and his shadow on the ground (0..1)."""
    smoke = f if smoke is None else smoke
    im = Image.new("L", (COLS * CW * SS, ROWS * CH * SS), 255); im2 = im.copy(); g = Both(im, im2); tau = 2 * np.pi; w = 0. if stand else tau * f / N
    def px(p): return [((MID + (x - MID) * face - OX) * S * SS, (y - OY) * S * SS) for x, y in p]
    def line(p, k=1.0):
        q = px(p); r = width * k * S * SS / 2; g.line(q, fill=0, width=max(1, int(round(2 * r))), joint="curve")
        for x, y in (q[0], q[-1]): g.ellipse((x - r, y - r, x + r, y + r), fill=0)
    def shape(p, fill=255, k=1.0, kind="round"): g.polygon(px(p), fill=fill, kind=kind); line(np.vstack([p, p[:1]]), k)
    bob = (STAND if stand else bob_at(f)) - LEGUP; rock = 2.6 * np.sin(w)                                          # down as he takes each step, up as he pushes off; rocking side to side
    hip = np.array([457., 606.])
    def body(p): q = turn(np.asarray(p, float), hip, rock); q[:, 1] += bob; return q
    sway = 1.6 * np.sin(tau * smoke / (2 * N)) + 5.5 * np.sin(w - 1.1) + 1.5 * np.sin(2 * w - .6)                                 # the flower lags behind the body
    def stem(p):                                                                           # bends more the higher up it is
        p = np.asarray(p, float); k = np.clip((352 - p[:, 1]) / 126, 0, 1.35) ** 1.5; a = np.radians(sway) * k; d = p - np.array([424., 352.])
        return body(np.stack([424 + d[:, 0] * np.cos(a) - d[:, 1] * np.sin(a), 352 + d[:, 0] * np.sin(a) + d[:, 1] * np.cos(a)], 1))
    def leg(x, ph, kind):                                                                  # hip, knee and ankle, a rounded tube around them, then the foot
        top = body([[x, HIPY]])[0]; an, ang = foot_at(ph, x)
        if stand: an, ang = np.array([x + 10 - V * .25 + V * (ph % 1), SOLE]) + [-10, -3], 0.         # where this foot came down, now flat
        kn = knee_at(top, an)
        c = curve([top + [0, -6], top, kn, an], n=8)[8:]; t = np.gradient(c, axis=0); t /= np.linalg.norm(t, axis=1)[:, None]; nr = np.stack([-t[:, 1], t[:, 0]], 1)
        r = np.interp(np.linspace(0, 1, len(c)), [0, .5, 1], [6.6, 6.0, 5.2])[:, None]; lo, hi = c + nr * r, c - nr * r
        g.polygon(px(np.vstack([lo, hi[::-1]])), fill=255, kind=kind); line(lo, .95); line(hi, .95)
        shape(turn(curve([an + [-17, 3], an + [-9, -3.5], an + [4, -3], an + [10, 3]]), an, ang), kind=kind)
    ph = f / N
    # smoke: rises from the tip, drifts back as he walks; drawn first so it passes behind him
    arm = 3.2 * np.sin(w + .6)
    def hand(p): q = turn(np.asarray(p, float), np.array([432., 500.]), arm * 1.3); return body(q)
    tip = hand([[314, 519]])[0]; u = np.linspace(0, 1, 60); tw = tau * smoke / (2 * N); grow = u ** .8
    sx = tip[0] - 8 * u + grow * (17 * np.sin(tau * (1.55 * u) - 2 * tw + 2.9) - 17 * np.sin(2.9) * (1 - u)) - 2; sy = tip[1] - 4 - 168 * u
    on = np.sin(tau * (2.2 * u - 2 * smoke / (2 * N))) > -.80; seg = []; g.on = False
    for i in range(60):
        if (on[i] or u[i] < .45): seg.append((sx[i], sy[i]))
        elif len(seg) > 2: line(seg, .85); seg = []
        else: seg = []
    if len(seg) > 2: line(seg, .85)
    g.on = True; flop = 5 * np.sin(w - .8)
    shape(turn(body(curve([(399, 402), (386, 386), (376, 364), (377, 345), (389, 357), (402, 378)], True)), body([[398, 396]])[0], -flop), kind="far")           # far ear
    leg(481, ph + .5, "far"); leg(441, ph, "round")
    # far arm, holding the smoke
    a = hand(curve([(440, 478), (432, 494), (417, 503), (397, 501), (381, 487)])); b = hand(curve([(374, 497), (386, 510), (406, 518), (431, 515)])); g.polygon(px(np.vstack([a, b])), fill=255, kind="far"); line(a); line(b)
    c = hand([(319, 511), (373, 473), (383, 487), (329, 526)]); shape(c, kind="far"); line(hand(curve([(319, 511), (317, 519), (323, 526), (329, 526)]))); line(hand([(359, 483), (368, 497)]), .9); line(hand(curve([(381, 487), (376, 489), (374, 497)])))
    bd = body(curve([(440, 468), (439, 482), (428, 510), (415, 548), (411, 580), (419, 602), (440, 614), (466, 614), (490, 603), (499, 572), (498, 530), (493, 500), (502, 474), (507, 440), (470, 440)], True)); shape(bd)
    sw = 0. if stand else 13 * np.cos(w - .5); na = lambda p: body(turn(np.asarray(p, float), np.array([474., 500.]), -sw))                                         # near arm swings against the near leg, a little late
    q = na(curve([(462, 508), (463, 540), (458, 574), (463, 586), (470, 589), (475, 578), (477, 545), (486, 505)])); g.polygon(px(q), fill=255); line(q); line(na([(465, 577), (464, 588)]), .8); line(na([(470, 578), (470, 589)]), .8)
    # head and stem in one outline
    hl = curve([(350, 231), (374, 264), (393, 303), (402, 340), (398, 367), (396, 396), (402, 426), (417, 452), (440, 471)]); hr = curve([(505, 452), (511, 410), (497, 372), (470, 353), (437, 345), (424, 314), (409, 284), (384, 250), (357, 226)])
    lo, hi = stem(hl), stem(hr); g.polygon(px(np.vstack([lo, body([(470, 470)]), hi])), fill=255); line(lo); line(hi[14:] if len(hi) > 14 else hi)
    if blink: line(body(curve([(428, 406), (440, 411), (454, 409), (466, 402)])), 1.1)
    else: shape(body(oval((447, 404), 20, 13, -9)), kind="flat"); g.polygon(px(body(oval((448, 403), 8.2, 8.6))), fill=0)
    shape(turn(body(curve([(497, 383), (520, 362), (548, 350), (542, 380), (526, 406), (506, 430), (488, 438), (480, 426), (485, 403)], True)), body([[486, 410]])[0], flop))   # near ear
    fc = np.array([[349., 226.]]); top = stem(fc)[0]; spin = sway * 1.6 + rock                                                                          # flower
    fl = lambda p: turn(np.asarray(p, float) - fc + top, top, spin)
    for c, rx, ry, d in (((371, 189), 17, 15, 20), ((304, 217), 14, 18, 20), ((386, 236), 13, 12, 0), ((347, 252), 17, 13, 0)): shape(fl(oval(c, rx, ry, d)), kind="far")
    for c, rx, ry, d in (((382, 211), 19, 26, 28), ((320, 245), 27, 19, -8), ((337, 203), 21, 27, -8)): shape(fl(oval(c, rx, ry, d)))
    shape(fl(oval((349, 226), 6.5, 6.5)))
    w1, h1 = COLS * CW, ROWS * CH; sd, have = shading(g.parts, w1, h1)
    # his shadow on the ground: a soft oval under him, pushed away from the light, smaller while he is up in the air
    cx = (MID + (457 - MID) * face - OX) * S + 34; cy = (ROWS - BELOW) * CH - 6; lift = -bob - LEGUP           # centred where his feet touch the ground
    yy, xx = np.mgrid[0:h1, 0:w1]; a = 128 - 2.2 * lift; gr = np.clip(1.15 - ((xx - cx) / a) ** 2 - ((yy - cy) / 16.0) ** 2, 0, 1)
    out = [np.asarray(v.resize((w1, h1), Image.LANCZOS), np.float32) / 255 for v in (im, im2)]
    return out[0], out[1], sd, have, gr.astype(np.float32)
