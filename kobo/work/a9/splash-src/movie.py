"""movie.py : the whole loop. He walks left and the logo appears behind him, once his back has gone by; he stops at the edge and turns
around (the last of the logo appears where his back was), peeks back in, then walks right and the logo goes away behind him."""
import sys, numpy as np
from PIL import Image
sys.path.insert(0, "src"); import walker as w, toascii as A, logo as L, background as B
W, H, GC = A.W, A.H, A.GC; HALF = w.COLS // 2; N = w.N; LEFT, RIGHT, MS = -4, 176, 115
GAP = 2                                           # the logo changes this many columns behind his back
MIST = 18                                         # around the logo's characters only this many of 64 photo dots stay: a misty patch it sits on
T = []                                            # (walk frame, facing, his middle in characters, blink, standing)
T += [(n % N, 1., RIGHT - 2 * n, n in (38, 39, 62, 63), False) for n in range((RIGHT - LEFT) // 2)]
T += [(0, 1., LEFT, k in (4, 5), True) for k in range(7)]                          # stops, both feet down; the logo is there up to his back
T += [(0, c, LEFT, False, True) for c in (.72, .30, -.30, -.72)]                     # turns around: the last of the logo appears where his back was
T += [(0, -1., LEFT, k in (6, 7, 10, 11), True) for k in range(14)]                 # peeks back in, blinks
T += [(n % N, -1., LEFT + 2 * n, n in (30, 31, 54, 55), False) for n in range(1, 86)] + [(0, 1., 400, False, False)] * 3   # walks off; the logo goes away behind him
_bg = []
def background():                                 # the forest photo in black and white dots, whole screen, True = black (made once per run)
    if not _bg: _bg.append(B.bitmap())
    return _bg[0]
def halo(logo):                                   # around every printed logo character the picture is cleared, so the logo stays readable
    from scipy.ndimage import binary_dilation
    return np.repeat(np.repeat(binary_dilation(logo > 0, np.ones((3, 3), bool)), L.CH, 0), L.CW, 1)
def logo_thr(logo):                               # a logo spot shows while the frame's edge < thr - 10 (+10 keeps it a byte); ragged, so it is not a hard line
    lx = (W - logo.shape[1] * L.CW) // 2; rag = np.random.default_rng(7).uniform(-1, 1, logo.shape) * 3.2
    thr = np.ceil((lx + (np.arange(logo.shape[1]) + .5) * L.CW) / A.CW + rag) + 10; assert thr.min() >= 0 and thr.max() < 256; return thr.astype(np.uint8)
def frames():
    """Every frame of the loop: pose key (None: only the photo), pose (cells, levels, silhouette, rim: see toascii.sprite), his middle, edge (the logo shows right of this column)."""
    cache, prev = {}, None
    for n, (f, face, mid, bl, st) in enumerate(T):
        if mid >= 300: yield None, None, mid, mid; continue
        key = (f, face, n % (2 * N), bl, st)
        if key not in cache: out, cells, lv, sil, rim, (c0, c1) = A.sprite(f, bl, face, n % (2 * N), prev, stand=st); prev = out; cache[key] = ((cells, lv, sil, rim), c1 + GAP if face > 0 else c0 - GAP)
        pose, e = cache[key]; yield key, pose, mid, mid - HALF + e
def build():
    logo = np.load("work/logo.npy"); lp = A.paint(logo, L.G); lh, lw = lp.shape; lx = (W - lw) // 2; ly = 3 + 50 * A.CH - lh // 2; thr = logo_thr(logo).astype(int) - 10
    bgb = background(); bgp = np.where(bgb, 0, 1).astype(np.float32); hl = halo(logo); out = []; keys = set()
    yy, xx = np.mgrid[ly:ly + lh, lx:lx + lw]; mist = np.where(bgb[ly:ly + lh, lx:lx + lw] & (A.bn()[yy & 63, xx & 63] < MIST), 0., 1.)
    for key, pose, mid, edge in frames():
        page = bgp.copy()
        if key is not None:
            keys.add(key); show = edge < thr                                                  # behind him = logo, ahead of him = blank paper
            sp_ = np.repeat(np.repeat(show, L.CH, 0), L.CW, 1); q = page[ly:ly + lh, lx:lx + lw]; hm = sp_ & hl; q[hm] = mist[hm]; q[sp_] = np.minimum(q[sp_], lp[sp_])
            A.place(page, bgb, *pose, (mid - HALF) * A.CW, 3 + (A.FLOOR + w.BELOW - w.ROWS + 1) * A.CH)
        out.append(Image.fromarray((page * 255).round().astype(np.uint8)))
    print(len(out), "frames,", len(keys), "different poses,", round(len(out) * MS / 1000, 1), "s"); return out
if __name__ == "__main__":
    ims = build(); pick = [20, 40, 55, 70, 85, 92, 98, 100, 104, 125, 160, 195]; sh = Image.new("L", (6 * 370, 2 * 500), 200)
    for k, n in enumerate(pick): sh.paste(ims[n].resize((362, 489), Image.LANCZOS), ((k % 6) * 370 + 4, (k // 6) * 500 + 5))
    sh.save("work/sheet.png"); ims[56].save("work/full.png"); ims[106].save("work/turned.png")
    small = [i.resize((536, 724), Image.LANCZOS).quantize(8) for i in ims]; small[0].save("walk-occult.gif", save_all=True, append_images=small[1:], duration=MS, loop=0, optimize=True)
