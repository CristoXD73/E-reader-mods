"""background.py : the forest photo behind everything, whole screen, as black and white dots. The fast e-paper mode the animation uses has
no grey, so the photo is dithered (Floyd-Steinberg) at the screen's own 300 dpi: from reading distance it looks like a grey photo.
Its top edge sits TOP dots down; above that the blurry treetops are mirrored (that part is mostly behind the loading bar)."""
import sys, numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
sys.path.insert(0, "src"); import toascii as A
TOP, LEFT = 200, 100                                   # where the photo starts; photo dots (after scaling) cut off on the left
def grey(path="src/forest.webp", top=TOP, left=LEFT, gamma=.82, contrast=1.12, sharp=.7):
    """The photo as grey 0 (black) .. 1 (white), screen size: scaled to the screen's height, moved down by `top`."""
    im = Image.open(path).convert("L"); sc = A.H / im.size[1]; w1 = int(round(im.size[0] * sc))
    g = np.asarray(im.resize((w1, A.H), Image.LANCZOS), np.float32)[:, left:left + A.W] / 255
    ph = g[:A.H - top]; g = np.vstack([gaussian_filter(ph[:top][::-1], 18), ph])     # above the photo: its treetops mirrored, very soft
    k = np.clip(1 - abs(np.arange(A.H) - top) / 40, 0, 1)[:, None]; g = g * (1 - k) + gaussian_filter(g, 10) * k   # no visible seam
    g = g + sharp * (g - gaussian_filter(g, 1.5))                                      # a little crisper: dots blur fine detail
    g = np.clip(.5 + (g - .5) * contrast, 0, 1) ** gamma                               # e-paper dots look darker than they are
    return g
def bitmap(**k):
    """True = black dot."""
    g = grey(**k); return np.asarray(Image.fromarray((g * 255).round().astype(np.uint8)).convert("1")) == 0
if __name__ == "__main__":
    b = bitmap(); Image.fromarray(((~b) * 255).astype(np.uint8)).save("work/bg.png"); print(b.shape, round(b.mean(), 3), "of the dots are black")
