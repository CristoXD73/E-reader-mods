"""toascii.py : turn the walk into characters, then build the looping preview and the data for the Kobo.
Each 8x14 cell gets the printable character whose shape covers the lines there best."""
import sys, numpy as np; np.seterr(all="ignore")
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import gaussian_filter
sys.path.insert(0, "src"); import walker as w
CW, CH, COLS, ROWS = w.CW, w.CH, w.COLS, w.ROWS; W, H, GC, GR = 1072, 1448, 134, 103; FLOOR = 84        # ground row
def glyphs(CW=CW, CH=CH, size=13, base=27, bold=2):                                     # Droid Sans Mono, the Kobo-friendly way: a little bolder, sharp edges
    f = ImageFont.truetype("src/mono.ttf", size * 8); o = []
    for c in range(32, 127):
        im = Image.new("L", (CW * 8, CH * 8), 0); ImageDraw.Draw(im).text((CW * 4, CH * 8 - base), chr(c), font=f, fill=255, anchor="ms", stroke_width=bold, stroke_fill=255); o.append(np.asarray(im.resize((CW, CH), Image.BOX), np.float32) / 255)
    return np.array(o)
G = glyphs(); BLUR = 1.15; pad = lambda a: np.pad(a, ((0, 0), (4, 4), (4, 4)))
GB = np.stack([gaussian_filter(g, BLUR) for g in pad(G)])
LINES = " /\\|_-'`\",.()[]{}<>^~=+:;!*"; SOME = "ilLJTYVvXx7rZzoOcCnuU@#"              # strokes first; letters only where they fit clearly better
cost = np.array([0 if chr(c) in LINES else .4 if chr(c) in SOME else 1e9 for c in range(32, 127)])
def convert(a, prev=None, cost=cost):
    ROWS, COLS = a.shape[0] // CH, a.shape[1] // CW                                     # any box made of whole cells (him, or the whole screen)
    d = 1 - a; b = gaussian_filter(np.pad(d, 4), BLUR); out = np.zeros((ROWS, COLS), np.uint8)
    cells = np.stack([b[r * CH:r * CH + CH + 8, c * CW:c * CW + CW + 8] for r in range(ROWS) for c in range(COLS)]); core = d.reshape(ROWS, CH, COLS, CW).sum((1, 3)).ravel()
    win = np.zeros((CH + 8, CW + 8)); win[4:-4, 4:-4] = 1; win = gaussian_filter(win, 1.2); A = (cells * win).reshape(len(cells), -1).astype(np.float64); B = (GB * win).reshape(95, -1).astype(np.float64)
    err = (A * A).sum(1)[:, None] - 2 * A @ B.T + (B * B).sum(1)[None]; err = err + cost; err[:, 0] = np.where(core < 3.0, -9, err[:, 0] + 4.0 * (core > 7))
    if prev is not None: err[np.arange(len(err)), prev.ravel()] -= .10          # keep last frame's character when it is as good: less to redraw
    return err.argmin(1).reshape(ROWS, COLS).astype(np.uint8)
def paint(page, G=G): return (1 - G[page].transpose(0, 2, 1, 3).reshape(page.shape[0] * G.shape[1], page.shape[1] * G.shape[2]))
# Him in the photo's world: his body is shaded with black and white dots like the photo (same light: upper left), his characters are only ink,
# his shadow darkens the moss, and the moss in front of his feet is drawn over them.
BASE, TONE, SHADOW = .04, .58, .55                                                    # his body: a few dots even where lit (like the photo's highlights), up to BASE+TONE in shade; his shadow
def blue_noise(n=64, sigma=1.6, seed=5):
    """Threshold map 0..n*n/64-1 (here 0..63): dots from it look like the photo's error-diffused dots, not a grid (void and cluster)."""
    y, x = np.mgrid[0:n, 0:n]; d2 = np.minimum(x, n - x) ** 2 + np.minimum(y, n - y) ** 2; K = np.exp(-d2 / (2 * sigma ** 2))
    p = np.zeros((n, n), bool); E = np.zeros((n, n)); rank = np.zeros((n, n), int)
    for k in range(n * n):                                                            # each new dot goes in the biggest gap left
        v = np.where(p, np.inf, E); i = np.unravel_index(np.argmin(v), v.shape); p[i] = True; rank[i] = k; E += np.roll(np.roll(K, i[0], 0), i[1], 1)
    return (rank * 64 // (n * n)).astype(np.uint8)
_bn = []
def bn():
    if not _bn: _bn.append(blue_noise())
    return _bn[0]
def sprite(f, bl, face, smoke, prev=None, stand=False):
    """One pose. Returns his characters (for the next pose's converter), cells (bit 7: ground shadow here, bits 0-6: character, ink only),
    levels (0..31 per cell: how dark his body is there, or his shadow where bit 7), silhouette (1 = him, one bit per 2x2 dots), rim (1 = a thin band
    of light just outside him, so he stays clear of the busy photo, as if the sun caught his edge), and his front-most and back-most columns."""
    from scipy.ndimage import binary_dilation, distance_transform_edt
    art, solid, sd, have, gr = w.draw(f, bl, face=face, smoke=smoke, stand=stand); out = convert(art, prev)
    sil = solid < .5; cs = lambda a: a.reshape(ROWS, CH, COLS, CW).sum((1, 3)); n = cs(sil)
    lv = np.round(np.clip(BASE + cs(sd * sil) / np.maximum(n, 1) * TONE, 0, 1) * 31).astype(np.uint8)
    _, (iy, ix) = distance_transform_edt(n == 0, return_indices=True); lv = lv[iy, ix]               # outside him: the nearest of his, for smooth blending at the edge
    fr = ROWS - 1 - w.BELOW; k = np.round(gr.reshape(ROWS, CH, COLS, CW).mean((1, 3)) * SHADOW * 31).clip(0, 31).astype(np.uint8)
    sh = (k > 0) & (n < CH * CW / 2); sh[:fr - 1] = False; lv[~binary_dilation(n > 0, np.ones((3, 3), bool))] = 0; lv[sh] = k[sh]; cells = (out | (sh.astype(np.uint8) << 7)).astype(np.uint8)
    s2 = sil.reshape(ROWS * CH // 2, 2, COLS * CW // 2, 2).mean((1, 3)) >= .5
    rim = binary_dilation(s2, np.array([[0, 1, 0], [1, 1, 1], [0, 1, 0]], bool), iterations=RIM) & ~s2; rim[(ROWS - w.BELOW) * CH // 2 - 1:] = False
    c = solid.reshape(ROWS, CH, COLS, CW).mean((1, 3)) < .80; cols = np.where(c.any(0))[0]
    pk = lambda m: np.packbits(m, axis=1, bitorder="little"); return out, cells, lv, pk(s2), pk(rim), (cols.min(), cols.max())
RIM = 2                                                                               # rim width, in 2-dot steps
FG0, FGR, FGP = 1174, 14, 40                                                          # moss over his feet: from this screen row, getting thicker over FGR rows, up to FGP/64
def fg_p(y): return np.clip((y - FG0) * FGP // FGR, 0, FGP)
def place(page, bgb, cells, lv, sil, rim, x, y):
    """Draws a pose on a page (1 = white) exactly as splash.h does, its top left at screen dot (x, y). bgb: the photo, True = black."""
    R, C = cells.shape; h, wd = R * CH, C * CW; py, px = np.mgrid[0:h, 0:wd]
    inside = np.unpackbits(sil, axis=1, bitorder="little")[py >> 1, px >> 1].astype(bool); edge = np.unpackbits(rim, axis=1, bitorder="little")[py >> 1, px >> 1].astype(bool)
    gx, gy = px - 4, py - 7; cx0, cy0 = np.floor_divide(gx, 8), np.floor_divide(gy, 14); wx, wy = gx - cx0 * 8, gy - cy0 * 14
    L = lv.astype(np.int64); cl = lambda v, m: np.clip(v, 0, m - 1)
    S = (L[cl(cy0, R), cl(cx0, C)] * (8 - wx) * (14 - wy) + L[cl(cy0, R), cl(cx0 + 1, C)] * wx * (14 - wy) + L[cl(cy0 + 1, R), cl(cx0, C)] * (8 - wx) * wy + L[cl(cy0 + 1, R), cl(cx0 + 1, C)] * wx * wy)
    t = bn()[py & 63, px & 63].astype(np.int64); flag = np.repeat(np.repeat(cells >= 128, CH, 0), CW, 1); lvp = np.repeat(np.repeat(lv, CH, 0), CW, 1).astype(np.int64)
    ink = paint(cells & 127) <= 137 / 255
    a, b = max(0, x), min(page.shape[1], x + wd); sl = slice(a - x, b - x); q = page[y:y + h, a:b] <= 137 / 255          # q: True = black (same cut as the Kobo font)
    body = t * 112 < S * 2; q = np.where(inside[:, sl], body[:, sl], np.where(edge[:, sl], False, q | (flag & (t < 2 * lvp))[:, sl])); q |= ink[:, sl]
    yy = np.arange(y, y + h)[:, None]; q |= bgb[y:y + h, a:b] & (bn()[yy & 63, np.arange(a, b)[None] & 63] < fg_p(yy))
    page[y:y + h, a:b] = np.where(q, 0., 1.)
