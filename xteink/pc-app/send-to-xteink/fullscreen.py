"""Makes pictures fill the Xteink X4 Pro's whole screen well: python fullscreen.py OUT PICTURE_OR_FOLDER ...

A picture that is wider or taller than the screen is first squeezed a little (4 %, nobody sees it). For the rest it looks where
less is lost: cutting plain edges, or making a plain background longer. So titles stay whole and there are no white bars. Then its tones are set for
the four greys. The originals are only read. Octopus pictures are left alone, and so is what is not a photo or a cover (screenshots)."""
import hashlib, pathlib, sys
import numpy as np
from PIL import Image, ImageFilter, ImageOps
import fit
W, H, SQUEEZE = fit.W, fit.H, .04


def detail(grey):
    """How much there is to see at every point."""
    a = np.asarray(grey, float); return np.abs(np.diff(a, axis=1, prepend=a[:, :1])) + np.abs(np.diff(a, axis=0, prepend=a[:1]))


def longer(a, top, bottom):
    """More background above and below: the edge mirrored, and softer the further it is."""
    for n, up in ((top, True), (bottom, False)):
        if not n: continue
        edge = a[:n] if up else a[-n:]; more = Image.fromarray(edge[::-1].astype(np.uint8)); soft = np.asarray(more.filter(ImageFilter.GaussianBlur(9)), float)
        plain = np.repeat((a[:6] if up else a[-6:]).mean(0)[None], n, 0); plain = np.asarray(Image.fromarray(plain.astype(np.uint8)).filter(ImageFilter.GaussianBlur(9)), float)
        far = np.linspace(0, 1, n)[:, None]; far = far[::-1] if up else far; new = soft * (1 - far) + plain * far
        a = np.vstack([new, a] if up else [a, new])
    return a


def fill(grey):
    """480 x 800, and in words what was done."""
    turned = grey.width / grey.height < W / H  # too tall: the same, lying on its side
    if turned: grey = grey.transpose(Image.Transpose.TRANSPOSE)
    x, y = round(grey.width * .006), round(grey.height * .004); grey = grey.crop((x, y, grey.width - x, grey.height - y))  # scans often have a line at the edge
    w, h = (H, W) if turned else (W, H)
    too = grey.width / grey.height / (w / h); squeeze = min(too, 1 + SQUEEZE); left = too / squeeze  # left: still so many times too wide
    im = grey.resize((round(w * left), h), Image.Resampling.LANCZOS); over = im.width - w; best = None
    d = detail(im); per = d.mean() + 1e-6; cols = np.maximum(d.mean(0), np.percentile(d, 97, axis=0) / 4)
    near = max(3, w // 45); cols = np.array([cols[max(0, i - near):i + near + 1].max() for i in range(len(cols))])  # words keep a margin
    for cut in range(0, over + 1, max(1, over // 12)) if over else [0]:
        # How much of it is cut, on the side where less is lost; the rest becomes longer background.
        a = min(range(0, cut + 1), key=lambda k: cols[:k].sum() + cols[im.width - (cut - k):].sum() + abs(2 * k - cut) * per * .6); keep = im.width - cut
        high = round(h * w / keep); more = h - high; d2 = d[:, a:a + keep]
        n = max(1, more); ends = (d2[:n].mean(), d2[-n:].mean()); lost = cols[:a].sum() + cols[im.width - (cut - a):].sum()
        cost = lost / per / over + (more / over) * (min(ends) + sum(ends) / 2) / per * 1.4 if over else 0
        if best is None or cost < best[0]: best = cost, a, keep, high, more, ends
    _, a, keep, high, more, ends = best
    out = np.asarray(im.crop((a, 0, a + keep, h)).resize((w, high), Image.Resampling.LANCZOS), float)
    if more:
        share = .5 if max(ends) < 1.6 * min(ends) + .5 else float(ends[0] > ends[1]) * -1 + 1
        top = round(more * share); out = longer(out, top, more - top)
    out = Image.fromarray(out.clip(0, 255).astype(np.uint8))
    if turned: out = out.transpose(Image.Transpose.TRANSPOSE)
    assert out.size == (W, H), out.size
    return out, f"squeezed {100 * (squeeze - 1):.0f} %, cut {100 * (im.width - keep) / im.width:.0f} %, background longer by {100 * more / h:.0f} %"


def tones(im):
    """For four greys: full black and white, more light in a dark picture, and edges that stay clear."""
    im = ImageOps.autocontrast(im, cutoff=(.5, .5)); a = np.asarray(im, float) / 255; middle = float(np.median(a))
    if .02 < middle < .3: a = a ** max(.62, np.log(.3) / np.log(middle))
    im = Image.fromarray((a * 255).astype(np.uint8)).filter(ImageFilter.UnsharpMask(28, 25, 0)); return im.filter(ImageFilter.UnsharpMask(1.2, 80, 2))


def main(out, *sources):
    out = pathlib.Path(out); out.mkdir(parents=True, exist_ok=True); seen, looks = set(), []
    files = [p for s in map(pathlib.Path, sources) for p in ([s] if s.is_file() else sorted(s.rglob("*"))) if p.suffix.lower() in fit.PICTURES]
    for p in files:
        name = f"{p.parent.name} {p.stem}" if p.stem.isdigit() or p.stem == "cover" else p.stem
        if "octopus" in str(p).lower() or p.name == "sleep.bmp" or p.name.startswith("Photo 28 Dec"): print("left alone:", p.name); continue
        try: real = fit.opened(p.read_bytes())
        except fit.CannotFit as e: print("skipped:", p.name, e); continue
        grey = fit.flat(real); mark = hashlib.md5(np.asarray(grey.resize((12, 18))) // 24).hexdigest()
        if mark in seen: print("the same picture again:", name); continue
        seen.add(mark); full, how = fill(grey); lv = fit.levels(tones(full)); (out / f"{fit.file_name(name, 60)}.bmp").write_bytes(fit.bmp(lv)); looks.append((grey, fit.seen(lv))); print(f"{name}: {how}")
    if looks:
        s = Image.new("L", (10 + 5 * 510, -(-len(looks) // 5) * 420), 90)
        for i, (a, b) in enumerate(looks):
            x, y = 10 + i % 5 * 510, 10 + i // 5 * 420; a = ImageOps.contain(a, (240, 400)); s.paste(a, (x, y)); s.paste(b.resize((240, 400), Image.Resampling.LANCZOS), (x + 248, y))
        s.save(out / "before and after.png")
    print(len(looks), "pictures in", out)


if __name__ == "__main__": main(*sys.argv[1:])
