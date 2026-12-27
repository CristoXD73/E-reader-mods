"""pack.py : the fall as text characters, like the loading screen: ../boot/bye_data.h (what changes from frame to frame) and bye.gif (how it looks)."""
import re, numpy as np; np.seterr(all="ignore")
from PIL import Image
from scipy.ndimage import gaussian_filter, binary_dilation
import fall as F, seq
CW, CH, COLS, ROWS = F.CW, F.CH, F.COLS, F.ROWS; W, H = 1072, 1448; FLOOR = 84
src = open("../boot/splash_data.h").read(); num = lambda n: np.array(list(map(int, re.search(r"\b" + n + r"\[\d+\]=\{([^}]*)\}", src).group(1).split(","))), np.uint8)
G = np.unpackbits(num("sp_font").reshape(95, CH, 1), axis=2, bitorder="little").astype(np.float32)          # the same letters as the loading screen
def unrle(b): return np.concatenate([np.full(b[i], b[i + 1], np.uint8) for i in range(0, len(b), 2)])
floor = unrle(num("fl_data")).reshape(3, COLS); BLUR = 1.15
GB = np.stack([gaussian_filter(g, BLUR) for g in np.pad(G, ((0, 0), (4, 4), (4, 4)))])
LINES = " /\\|_-'`\",.()[]{}<>^~=+:;!*"; SOME = "ilLJTYVvXx7rZzoOcCnuU@#"; cost = np.array([0 if chr(c) in LINES else .4 if chr(c) in SOME else 1e9 for c in range(32, 127)])
def convert(a, prev=None):
    d = 1 - a; b = gaussian_filter(np.pad(d, 4), BLUR); cells = np.stack([b[r * CH:r * CH + CH + 8, c * CW:c * CW + CW + 8] for r in range(ROWS) for c in range(COLS)]); core = d.reshape(ROWS, CH, COLS, CW).sum((1, 3)).ravel()
    win = np.zeros((CH + 8, CW + 8)); win[4:-4, 4:-4] = 1; win = gaussian_filter(win, 1.2); A = (cells * win).reshape(len(cells), -1).astype(np.float64); B = (GB * win).reshape(95, -1).astype(np.float64)
    err = (A * A).sum(1)[:, None] - 2 * A @ B.T + (B * B).sum(1)[None] + cost; err[:, 0] = np.where(core < 3.0, -9, err[:, 0] + 4.0 * (core > 7))
    if prev is not None: err[np.arange(len(err)), prev.ravel()] -= .10
    return err.argmin(1).reshape(ROWS, COLS).astype(np.uint8)
pages = []; prev = None
for k in seq.T:
    art, solid = F.draw(k); prev = convert(art, prev); pg = np.vstack([prev, floor[1:]]); last = pg[ROWS - 1]; hide = (solid.reshape(ROWS, CH, COLS, CW).mean((1, 3)) < .80)[-1]
    pg[ROWS - 1] = np.where((last == 0) & ~hide, floor[0], last); pages.append(pg)
paint = lambda pg: 1 - G[pg].transpose(0, 2, 1, 3).reshape(pg.shape[0] * CH, pg.shape[1] * CW)
ims = []
for pg in pages: im = np.ones((H, W), np.float32); y = 3 + (FLOOR - ROWS + 1) * CH; im[y:y + pg.shape[0] * CH] = paint(pg); ims.append(Image.fromarray((im * 255).astype(np.uint8)))
def rle(b):
    b = np.asarray(b, np.uint8).ravel(); o = bytearray(); i = 0
    while i < len(b):
        j = i
        while j < len(b) and b[j] == b[i] and j - i < 255: j += 1
        o += bytes((j - i, b[i])); i = j
    return bytes(o)
data = b""; off = []
for pg in pages: off.append(len(data)); data += rle(pg)
h = "/* made by work/a9/bye/pack.py: he falls on his face. Every frame is a page of characters (how many, which), in the letters of splash_data.h */\n"
h += f"enum {{ BY_C={COLS}, BY_R={ROWS + 2}, BY_CW={CW}, BY_CH={CH}, BY_Y={3 + (FLOOR - ROWS + 1) * CH}, BY_FRAMES={len(pages)} }};\n"
arr = lambda t, n, b: f"static const unsigned {t}{n}[{len(b)}]={{" + ",".join(map(str, b)) + "};\n"
h += arr("char ", "by_font", num("sp_font").tobytes()) + arr("char ", "by_data", data) + arr("", "by_off", off); open("../boot/bye_data.h", "w").write(h); print(len(pages), "frames,", len(data), "bytes")
s = [i.resize((536, 724), Image.LANCZOS).quantize(8) for i in ims]; s[0].save("bye.gif", save_all=True, append_images=s[1:], duration=[400] + [110] * (len(s) - 2) + [1200], loop=0)
pick = [0, 4, 6, 8, 10, 12, 16, 20]; sh = Image.new("L", (4 * 420, 2 * 566), 170)
for i, n in enumerate(pick): sh.paste(ims[n].resize((414, 559), Image.LANCZOS), ((i % 4) * 420 + 3, (i // 4) * 566 + 3))
sh.save("t3.png")
