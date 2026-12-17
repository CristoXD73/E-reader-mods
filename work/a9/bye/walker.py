"""walker.py : the flower-head character from the pencil sketch, redrawn as curves (same coordinates as the photo) and made to walk.
draw(f) returns one frame of line art, dark lines on white, sized to the character grid. He walks left, the way he faces."""
import numpy as np
from PIL import Image, ImageDraw
CW, CH = 8, 14                       # one character on the Kobo screen, in pixels
COLS, ROWS = 100, 68                  # the box he lives in, in characters
S = 1.92                             # sketch pixels -> Kobo pixels
SS = 3                               # drawn larger, then shrunk, for smooth lines
N = 8                                # frames in one walk cycle (two steps); he moves 2 characters per frame
STEP = 2 * CW / S                    # ground covered per frame, in sketch pixels
GROUND = 638.0
MID = 458.0                          # his middle: the box is centred on it, so turning around keeps him in place
OX, OY = MID - COLS * CW / 2 / S, GROUND - (ROWS * CH - 8) / S     # sketch point at the box's top left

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

class Both:                          # draws the line art, and the same shapes filled in: where he hides what is behind him
    def __init__(s, a, b): s.a, s.b, s.on = ImageDraw.Draw(a), ImageDraw.Draw(b), True
    def line(s, q, fill=0, **k): s.a.line(q, fill=fill, **k); s.on and s.b.line(q, fill=0, **k)
    def ellipse(s, q, fill=0): s.a.ellipse(q, fill=fill); s.on and s.b.ellipse(q, fill=0)
    def polygon(s, q, fill=0): s.a.polygon(q, fill=fill); s.on and s.b.polygon(q, fill=0)
def draw(f, blink=False, width=2.3, face=1.0, smoke=None):
    """face: 1 looks left, -1 looks right, between = part way through turning. smoke: its own clock. Returns lines, solid."""
    smoke = f if smoke is None else smoke
    im = Image.new("L", (COLS * CW * SS, ROWS * CH * SS), 255); im2 = im.copy(); g = Both(im, im2); tau = 2 * np.pi; w = tau * f / N
    def px(p): return [((MID + (x - MID) * face - OX) * S * SS, (y - OY) * S * SS) for x, y in p]
    def line(p, k=1.0):
        q = px(p); r = width * k * S * SS / 2; g.line(q, fill=0, width=max(1, int(round(2 * r))), joint="curve")
        for x, y in (q[0], q[-1]): g.ellipse((x - r, y - r, x + r, y + r), fill=0)
    def shape(p, fill=255, k=1.0): g.polygon(px(p), fill=fill); line(np.vstack([p, p[:1]]), k)
    bob = -4.5 * abs(np.sin(w)) ; rock = 2.6 * np.sin(w)                                    # up as each leg passes, rocking side to side
    hip = np.array([457., 606.])
    def body(p): q = turn(np.asarray(p, float), hip, rock); q[:, 1] += bob; return q
    sway = 1.6 * np.sin(tau * smoke / 16) + 5.5 * np.sin(w - 1.1) + 1.5 * np.sin(2 * w - .6)                                 # the flower lags behind the body
    def stem(p):                                                                           # bends more the higher up it is
        p = np.asarray(p, float); k = np.clip((352 - p[:, 1]) / 126, 0, 1.35) ** 1.5; a = np.radians(sway) * k; d = p - np.array([424., 352.])
        return body(np.stack([424 + d[:, 0] * np.cos(a) - d[:, 1] * np.sin(a), 352 + d[:, 0] * np.sin(a) + d[:, 1] * np.cos(a)], 1))
    def foot(ph):                                                                          # on the ground half the time, sliding back exactly as fast as he moves
        ph %= 1.0; half = STEP * N / 4
        if ph < .5: return np.array([-half + 4 * half * ph, 0.])
        u = (ph - .5) * 2; return np.array([half - 2 * half * (u - np.sin(tau * u) / tau * .6), -17 * np.sin(np.pi * u)])
    def leg(x, ph, near):
        d = foot(ph); top = body([[x, 604.]])[0]; an = np.array([x + d[0], GROUND - 4 + d[1]]); knee = (top + an) / 2 + np.array([-5 * (d[1] < -1) - 1.5, 0]); tip = -9 * max(0, -d[1] / 17)
        for s in (-1, 1): line(curve([top + [6.5 * s, 0], knee + [6.2 * s, 0], an + [5.2 * s, -1]]), .95)
        a = turn(curve([an + [-17, 3], an + [-9, -3.5], an + [4, -3], an + [10, 3]]), an, tip * 1.6); shape(a, k=1.0)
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
    shape(turn(body(curve([(399, 402), (386, 386), (376, 364), (377, 345), (389, 357), (402, 378)], True)), body([[398, 396]])[0], -flop))           # far ear
    leg(481, ph + .5, False); leg(441, ph, True)
    # far arm, holding the smoke
    a = hand(curve([(440, 478), (432, 494), (417, 503), (397, 501), (381, 487)])); b = hand(curve([(374, 497), (386, 510), (406, 518), (431, 515)])); g.polygon(px(np.vstack([a, b])), fill=255); line(a); line(b)
    c = hand([(319, 511), (373, 473), (383, 487), (329, 526)]); shape(c); line(hand(curve([(319, 511), (317, 519), (323, 526), (329, 526)]))); line(hand([(359, 483), (368, 497)]), .9); line(hand(curve([(381, 487), (376, 489), (374, 497)])))
    bd = body(curve([(440, 468), (439, 482), (428, 510), (415, 548), (411, 580), (419, 602), (440, 614), (466, 614), (490, 603), (499, 572), (498, 530), (493, 500), (502, 474), (507, 440), (470, 440)], True)); shape(bd)
    sw = 13 * np.sin(w); na = lambda p: body(turn(np.asarray(p, float), np.array([474., 500.]), -sw))                                              # near arm swings
    q = na(curve([(462, 508), (463, 540), (458, 574), (463, 586), (470, 589), (475, 578), (477, 545), (486, 505)])); g.polygon(px(q), fill=255); line(q); line(na([(465, 577), (464, 588)]), .8); line(na([(470, 578), (470, 589)]), .8)
    # head and stem in one outline
    hl = curve([(350, 231), (374, 264), (393, 303), (402, 340), (398, 367), (396, 396), (402, 426), (417, 452), (440, 471)]); hr = curve([(505, 452), (511, 410), (497, 372), (470, 353), (437, 345), (424, 314), (409, 284), (384, 250), (357, 226)])
    lo, hi = stem(hl), stem(hr); g.polygon(px(np.vstack([lo, body([(470, 470)]), hi])), fill=255); line(lo); line(hi[14:] if len(hi) > 14 else hi)
    if blink: line(body(curve([(428, 406), (440, 411), (454, 409), (466, 402)])), 1.1)
    else: shape(body(oval((447, 404), 20, 13, -9))); g.polygon(px(body(oval((448, 403), 8.2, 8.6))), fill=0)
    shape(turn(body(curve([(497, 383), (520, 362), (548, 350), (542, 380), (526, 406), (506, 430), (488, 438), (480, 426), (485, 403)], True)), body([[486, 410]])[0], flop))   # near ear
    fc = np.array([[349., 226.]]); top = stem(fc)[0]; spin = sway * 1.6 + rock                                                                          # flower
    fl = lambda p: turn(np.asarray(p, float) - fc + top, top, spin)
    for c, rx, ry, d in (((371, 189), 17, 15, 20), ((304, 217), 14, 18, 20), ((386, 236), 13, 12, 0), ((347, 252), 17, 13, 0)): shape(fl(oval(c, rx, ry, d)))
    for c, rx, ry, d in (((382, 211), 19, 26, 28), ((320, 245), 27, 19, -8), ((337, 203), 21, 27, -8)): shape(fl(oval(c, rx, ry, d)))
    e = fl(curve([(352, 233), (366, 250)])); shape(fl(oval((349, 226), 6.5, 6.5))); 
    return [np.asarray(v.resize((COLS * CW, ROWS * CH), Image.LANCZOS), np.float32) / 255 for v in (im, im2)]

