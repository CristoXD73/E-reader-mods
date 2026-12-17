"""logo.py : the Occult Tattoo logo in characters. White lettering becomes solid black; the knotwork keeps its stipple but stays lighter."""
import sys, numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, binary_dilation, grey_dilation
sys.path.insert(0, "src"); import toascii as A
CW, CH = 6, 10                       # finer characters than his
G = A.glyphs(CW, CH, 10, 20, 3)
def cells(cols=176, weight=(.34, .80)):
    a = np.asarray(Image.open("src/logo.jpg").convert("L"), np.float32); bg = np.median(a[:40]); text = np.clip((a - bg - 25) / (235 - bg - 25), 0, 1); near = binary_dilation(text > .4, iterations=7); text = gaussian_filter(grey_dilation(text, size=(4, 4)), .6)
    knot = np.clip((bg - 12 - a) / 22, 0, 1) * weight[0]; knot = np.maximum(knot, np.clip((100 - a) / 55, 0, 1) * weight[1]); knot[near] = 0; d = np.maximum(text, knot)
    ys, xs = np.where(d > .3); d, text = [v[ys.min() - 4:ys.max() + 5, xs.min() - 4:xs.max() + 5] for v in (d, text)]
    w = cols * CW; h = int(round(d.shape[0] * w / d.shape[1])); rows = -(-h // CH); out = []
    for v in (d, text): im = np.zeros((rows * CH, w), np.float32); o = (rows * CH - h) // 2; im[o:o + h] = np.asarray(Image.fromarray((v * 255).astype(np.uint8)).resize((w, h), Image.LANCZOS), np.float32) / 255; out.append(im)
    d, text = out; pad = np.pad(d, 4); b = gaussian_filter(pad, 1.0); GB = np.stack([gaussian_filter(np.pad(g, 4), 1.0) for g in G])
    top = np.sort(G.mean((1, 2)))[-4:].mean(); c = np.stack([b[r * CH:r * CH + CH + 8, k * CW:k * CW + CW + 8] for r in range(rows) for k in range(cols)]).astype(float)
    tone = d.reshape(rows, CH, cols, CW).mean((1, 3)).ravel(); win = np.zeros((CH + 8, CW + 8)); win[4:-4, 4:-4] = 1; win = gaussian_filter(win, 1.2)
    P = (c * win * .92).reshape(len(c), -1); Q = (GB * win).reshape(95, -1).astype(float); err = (P * P).sum(1)[:, None] - 2 * P @ Q.T + (Q * Q).sum(1)[None]
    err += 260 * (tone[:, None] * top - G.mean((1, 2))[None]) ** 2; err[:, [ord(x) - 32 for x in "gjpqy"]] = 1e9; err[:, 0] = np.where(tone < .07, -1, err[:, 0] + 2)
    return err.argmin(1).reshape(rows, cols).astype(np.uint8)
if __name__ == "__main__":
    s = cells(); np.save("work/logo.npy", s); Image.fromarray((A.paint(s, G) * 255).astype(np.uint8)).save("work/logo.png"); print(s.shape)
