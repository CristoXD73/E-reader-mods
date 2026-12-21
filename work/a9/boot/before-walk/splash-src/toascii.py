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
def convert(a, prev=None):
    d = 1 - a; b = gaussian_filter(np.pad(d, 4), BLUR); out = np.zeros((ROWS, COLS), np.uint8)
    cells = np.stack([b[r * CH:r * CH + CH + 8, c * CW:c * CW + CW + 8] for r in range(ROWS) for c in range(COLS)]); core = d.reshape(ROWS, CH, COLS, CW).sum((1, 3)).ravel()
    win = np.zeros((CH + 8, CW + 8)); win[4:-4, 4:-4] = 1; win = gaussian_filter(win, 1.2); A = (cells * win).reshape(len(cells), -1).astype(np.float64); B = (GB * win).reshape(95, -1).astype(np.float64)
    err = (A * A).sum(1)[:, None] - 2 * A @ B.T + (B * B).sum(1)[None]; err = err + cost; err[:, 0] = np.where(core < 3.0, -9, err[:, 0] + 4.0 * (core > 7))
    if prev is not None: err[np.arange(len(err)), prev.ravel()] -= .10          # keep last frame's character when it is as good: less to redraw
    return err.argmin(1).reshape(ROWS, COLS).astype(np.uint8)
def paint(page, G=G): return (1 - G[page].transpose(0, 2, 1, 3).reshape(page.shape[0] * G.shape[1], page.shape[1] * G.shape[2]))
