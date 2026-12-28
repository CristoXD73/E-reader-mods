"""movie.py : the whole loop. He walks left and the logo appears behind him; he turns around at the edge; walking back, he wipes it away."""
import sys, numpy as np
from PIL import Image
from scipy.ndimage import binary_dilation
sys.path.insert(0, "src"); import walker as w, toascii as A, logo as L
W, H, GC = A.W, A.H, A.GC; HALF = w.COLS // 2; LEFT, RIGHT, MS = -4, 172, 115
T = []                                            # (walk frame, facing, his middle in characters, blink)
T += [(n % 8, 1., RIGHT - 2 * n, n in (38, 39, 62, 63)) for n in range((RIGHT - LEFT) // 2)]
T += [(0, 1., LEFT, k in (4, 5)) for k in range(7)]                               # stops; the logo is complete
T += [(0, c, LEFT, False) for c in (.72, .30, -.30, -.72)]                          # turns around
T += [(0, -1., LEFT, k in (6, 7, 10, 11)) for k in range(14)]                      # peeks back in, blinks
T += [(n % 8, -1., LEFT + 2 * n, n in (30, 31, 54, 55)) for n in range(1, 81)] + [(0, 1., 400, False)] * 3
def floor():
    r = np.random.default_rng(12); row = lambda s, p: np.array([ord(x) - 32 for x in r.choice(list(s), GC, p=p)], np.uint8)
    return np.vstack([np.full(GC, ord("_") - 32, np.uint8), row(" .,'`", [.80, .08, .05, .04, .03]), row(" .", [.955, .045])])
def build():
    logo = np.load("work/logo.npy"); lp = A.paint(logo, L.G); lh, lw = lp.shape; lx = (W - lw) // 2; ly = 3 + 50 * A.CH - lh // 2
    fl = A.paint(floor()); rag = np.random.default_rng(7).uniform(-1, 1, logo.shape) * 3.2; colx = (lx + (np.arange(logo.shape[1]) + .5) * L.CW) / A.CW
    cache = {}; prev = None; out = []; info = []
    for n, (f, face, mid, bl) in enumerate(T):
        page = np.ones((H, W), np.float32); fy = 3 + A.FLOOR * A.CH; page[fy:fy + fl.shape[0]] = fl
        show = (colx[None] + rag > mid) if mid < 300 else np.zeros_like(logo, bool)         # behind him = logo, ahead of him = blank paper
        if mid >= 300: show[:] = False
        v = np.where(np.repeat(np.repeat(show, L.CH, 0), L.CW, 1), lp, 1); page[ly:ly + lh, lx:lx + lw] = np.minimum(page[ly:ly + lh, lx:lx + lw], v)
        if mid < 300:
            key = (f, face, n % 16, bl)
            if key not in cache: art, solid = w.draw(f, bl, face=face, smoke=n % 16); prev = A.convert(art, prev); c = solid.reshape(w.ROWS, A.CH, w.COLS, A.CW).mean((1, 3)) < .80; cache[key] = (prev, binary_dilation(c, np.array([[0, 1, 0], [1, 1, 1], [0, 1, 0]], bool)) | binary_dilation(prev > 0, np.ones((1, 3), bool)))
            spr, hide = cache[key]; x = (mid - HALF) * A.CW; y = 3 + (A.FLOOR - w.ROWS + 1) * A.CH; sp = A.paint(spr); hp = np.repeat(np.repeat(hide, A.CH, 0), A.CW, 1); a, b = max(0, x), min(W, x + sp.shape[1])
            if a < b: q = page[y:y + sp.shape[0], a:b]; m = hp[:, a - x:b - x].copy(); m[-A.CH:] &= np.repeat(np.repeat(spr[-1:] > 0, A.CH, 0), A.CW, 1)[:, a - x:b - x]; q[m] = sp[:, a - x:b - x][m]
        out.append(Image.fromarray((page * 255).round().astype(np.uint8)))
    print(len(out), "frames,", len(cache), "different poses,", round(len(out) * MS / 1000, 1), "s"); return out
if __name__ == "__main__":
    ims = build(); pick = [20, 44, 60, 76, 92, 96, 97, 106, 118, 136, 156, 176]; sh = Image.new("L", (6 * 370, 2 * 500), 200)
    for k, n in enumerate(pick): sh.paste(ims[n].resize((362, 489), Image.LANCZOS), ((k % 6) * 370 + 4, (k // 6) * 500 + 5))
    sh.save("work/sheet.png"); ims[56].save("work/full.png"); ims[106].save("work/turned.png")
    small = [i.resize((536, 724), Image.LANCZOS).quantize(8) for i in ims]; small[0].save("walk-occult.gif", save_all=True, append_images=small[1:], duration=MS, loop=0, optimize=True)
