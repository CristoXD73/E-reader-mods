"""pack.py : write kobo/splash_data.h. Everything is still text: which character goes where. Letter shapes are 1 bit per dot."""
import sys, numpy as np
sys.path.insert(0, "src"); import walker as w, toascii as A, logo as L, movie as M
def rle(b):                                       # (count, value) pairs: mostly empty paper, so this is tiny
    b = np.asarray(b, np.uint8).ravel(); o = bytearray(); i = 0
    while i < len(b):
        j = i
        while j < len(b) and b[j] == b[i] and j - i < 255: j += 1
        o += bytes((j - i, b[i])); i = j
    return bytes(o)
def carr(name, b): return f"static const unsigned char {name}[{len(b)}]={{" + ",".join(map(str, b)) + "};\n"
def bits(G): return b"".join(bytes(int(sum(1 << k for k in range(G.shape[2]) if r[k] > .46)) for r in g) for g in G)
poses, data, offs, frames = {}, b"", [], []
for key, pose, mid, edge in M.frames():
    if key is None: frames.append((255, 0, 0)); continue
    if key not in poses:                                                                    # cells, levels, silhouette, rim: see toascii.sprite
        poses[key] = len(offs); o = []
        for part in pose: o.append(len(data)); data += rle(part)
        offs.append(o)
    frames.append((poses[key], mid, edge))
logo = np.load("work/logo.npy"); thr = M.logo_thr(logo)
h = "/* made by src/pack.py: the walking character and the logo, as text */\n"
h += f"enum {{ SP_C={w.COLS}, SP_R={w.ROWS}, SP_BELOW={w.BELOW}, SP_CW={A.CW}, SP_CH={A.CH}, LG_C={logo.shape[1]}, LG_R={logo.shape[0]}, LG_CW={L.CW}, LG_CH={L.CH}, FL_ROW={A.FLOOR}, SIL_R={w.ROWS * A.CH // 2}, SIL_B={w.COLS * A.CW // 16}, FG0={A.FG0}, FGR={A.FGR}, FGP={A.FGP}, MIST={M.MIST}, SP_POSES={len(offs)}, SP_FRAMES={len(frames)} }};\n"
h += carr("sp_font", bits(A.G)) + carr("lg_font", bits(L.G)) + carr("sp_data", data) + f"static const unsigned sp_off[{len(offs)}][4]={{" + ",".join("{%d,%d,%d,%d}" % tuple(o) for o in offs) + "};\n" + carr("sp_bn", A.bn().tobytes())
bg = M.background(); assert bg.shape == (A.H, A.W); h += carr("lg_data", rle(logo)) + carr("lg_thr", thr.tobytes()) + carr("bg_bits", np.packbits(bg, axis=1, bitorder="little").tobytes())   # the photo: rows of W/8 bytes, bit i = dot 8c+i, 1 = black
h += f"static const struct {{ unsigned char pose; short mid, edge; }} sp_seq[{len(frames)}]={{" + ",".join(f"{{{a},{b},{c}}}" for a, b, c in frames) + "};\n"   # edge: the logo shows right of this column
open("kobo/splash_data.h", "w").write(h); print(len(offs), "poses in", len(data), "bytes; logo", len(rle(logo)) + logo.size, "bytes; fonts", 95 * 24, "bytes;", len(frames), "frames")
