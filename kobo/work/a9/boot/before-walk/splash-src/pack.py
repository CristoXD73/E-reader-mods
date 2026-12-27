"""pack.py : write kobo/splash_data.h. Everything is still text: which character goes where. Letter shapes are 1 bit per dot."""
import sys, numpy as np
sys.path.insert(0, "src"); import walker as w, toascii as A, logo as L, movie as M
from scipy.ndimage import binary_dilation
def rle(b):                                       # (count, value) pairs: mostly empty paper, so this is tiny
    b = np.asarray(b, np.uint8).ravel(); o = bytearray(); i = 0
    while i < len(b):
        j = i
        while j < len(b) and b[j] == b[i] and j - i < 255: j += 1
        o += bytes((j - i, b[i])); i = j
    return bytes(o)
def carr(name, b): return f"static const unsigned char {name}[{len(b)}]={{" + ",".join(map(str, b)) + "};\n"
def bits(G): return b"".join(bytes(int(sum(1 << k for k in range(G.shape[2]) if r[k] > .46)) for r in g) for g in G)
poses, data, offs, key, frames, prev = {}, b"", [], None, [], None
for n, (f, face, mid, bl) in enumerate(M.T):
    if mid >= 300: frames.append((255, 0)); continue
    k = (f, face, n % 16, bl)
    if k not in poses:
        art, solid = w.draw(f, bl, face=face, smoke=n % 16); prev = A.convert(art, prev); c = solid.reshape(w.ROWS, A.CH, w.COLS, A.CW).mean((1, 3)) < .80
        hide = binary_dilation(c, np.array([[0, 1, 0], [1, 1, 1], [0, 1, 0]], bool)) | binary_dilation(prev > 0, np.ones((1, 3), bool)); hide[-1] &= prev[-1] > 0
        poses[k] = len(offs); offs.append(len(data)); data += rle(prev | (hide.astype(np.uint8) << 7))      # bit 7: he covers what is behind this spot
    frames.append((poses[k], mid))
logo = np.load("work/logo.npy"); lp_x = (A.W - logo.shape[1] * L.CW) // 2; rag = np.random.default_rng(7).uniform(-1, 1, logo.shape) * 3.2
thr = np.ceil((lp_x + (np.arange(logo.shape[1]) + .5) * L.CW) / A.CW + rag) + 10; assert thr.min() >= 0 and thr.max() < 256      # this spot shows while his middle is left of it
h = "/* made by src/pack.py: the walking character and the logo, as text */\n"
h += f"enum {{ SP_C={w.COLS}, SP_R={w.ROWS}, SP_CW={A.CW}, SP_CH={A.CH}, LG_C={logo.shape[1]}, LG_R={logo.shape[0]}, LG_CW={L.CW}, LG_CH={L.CH}, FL_ROW={A.FLOOR}, SP_POSES={len(offs)}, SP_FRAMES={len(frames)} }};\n"
h += carr("sp_font", bits(A.G)) + carr("lg_font", bits(L.G)) + carr("sp_data", data) + f"static const unsigned sp_off[{len(offs)}]={{" + ",".join(map(str, offs)) + "};\n"
h += carr("lg_data", rle(logo)) + carr("lg_thr", thr.astype(np.uint8).tobytes()) + carr("fl_data", rle(M.floor()))
h += f"static const struct {{ unsigned char pose; short mid; }} sp_seq[{len(frames)}]={{" + ",".join(f"{{{a},{b}}}" for a, b in frames) + "};\n"
open("kobo/splash_data.h", "w").write(h); print(len(offs), "poses in", len(data), "bytes; logo", len(rle(logo)) + logo.size, "bytes; fonts", 95 * 24, "bytes;", len(frames), "frames")
