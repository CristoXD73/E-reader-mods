"""Makes books, comics, PDFs and pictures the way the Xteink X4 Pro likes them: 480 x 800, four greys, small files.

Every function takes a file and gives a Made: the bytes for the reader, where they belong, and a picture of what the
reader will show. Nothing here opens a program or runs anything found in a file; archives are read in memory."""
import dataclasses, datetime, html, io, pathlib, re, struct, subprocess, tempfile, urllib.parse, zipfile
import numpy as np
from PIL import Image, ImageFilter, ImageOps
import pillow_heif
pillow_heif.register_heif_opener()
Image.MAX_IMAGE_PIXELS = 120_000_000

W, H = 480, 800
GREYS = (0, 43, 125, 255)  # what the four greys of this screen really look like (GreyPress.h in the reader's program)
MOST = 1 << 30             # no file from an archive, and no archive, may unpack to more than this
PICTURES = (".jpg", ".jpeg", ".png", ".webp", ".gif", ".bmp", ".heic", ".heif", ".avif", ".tif", ".tiff")
FONT, PAPERS = (".ttf", ".otf"), (".docx", ".html", ".htm", ".xhtml", ".fb2")
SOUND = (".mp3", ".m4b", ".m4a", ".aac", ".ogg", ".opus", ".flac", ".wav", ".aa", ".aax", ".aaxc")


class CannotFit(Exception):
    """Told to the user as it is."""


@dataclasses.dataclass
class Made:
    data: bytes
    path: str           # on the reader
    look: Image.Image   # 480 x 800, only the four greys
    title: str
    note: str = ""
    how: str = ""       # the choice that was used
    ways: tuple = ()    # the choices there are
    tint: tuple = ()    # its main colour, for the app: how strong, which hue (OKLCH); nothing when it is grey


def kind(name):
    end = pathlib.PurePath(name).suffix.lower()
    if end in PICTURES: return "picture"
    if end == ".epub": return "book"
    if end == ".pdf": return "pdf"
    if end in (".txt", ".md"): return "text"
    if end in PAPERS: return "paper"
    if end in FONT: return "font"
    if end in (".cbz", ".cbr", ".cb7", ".zip"): return "comic"
    if end in SOUND: raise CannotFit("Your Xteink has no speaker and cannot reach headphones, so it cannot play sound.")
    if end == ".acsm": raise CannotFit("This is a ticket for a library book. Give it to Library card in the Book Store.")
    if end in (".azw", ".azw3", ".mobi", ".kfx", ".prc"): raise CannotFit("Kindle books do not open on the Xteink. Send the EPUB instead.")
    raise CannotFit("The Xteink cannot open this kind of file. EPUB, PDF, Word, TXT, HTML, FB2, CBZ, fonts and pictures work.")


def fit(name, data, how=""):
    return {"picture": picture, "book": book, "pdf": pdf, "text": text, "comic": comic, "paper": paper, "font": font}[kind(name)](name, data, how)


def file_name(title, most=80):
    """A name that the card takes."""
    out = re.sub(r'[<>:"/\\|?*\x00-\x1f\x7f]+', " ", title).replace("..", ".")
    out = re.sub(r"\s+", " ", out).strip(" .")[:most].strip(" .")
    return out or "Untitled"


def stem(name): return re.sub(r"[_\s]+", " ", pathlib.PurePath(name).stem).strip() or "Untitled"


# --- Greys -----------------------------------------------------------------------------------------------------------

_palette = Image.new("P", (1, 1)); _palette.putpalette([g for grey in GREYS for g in (grey,) * 3])


def flat(im):
    """Upright, grey, see-through parts white."""
    im = ImageOps.exif_transpose(im)
    if im.mode in ("RGBA", "LA", "PA") or "transparency" in im.info:
        im = im.convert("RGBA"); white = Image.new("RGBA", im.size, "white"); white.alpha_composite(im); im = white
    if im.mode.startswith("I"): im = im.point(lambda v: v / 256) if im.mode != "I" else im
    return im.convert("RGB").convert("L")


def levels(grey, dither=True):
    """0 black, 1 dark, 2 light, 3 white for every point, mixed so that the eye sees the tones in between."""
    q = grey.convert("RGB").quantize(palette=_palette, dither=Image.Dither.FLOYDSTEINBERG if dither else Image.Dither.NONE)
    return np.minimum(np.asarray(q, dtype=np.uint8), 3)


def seen(lv): return Image.fromarray(np.array(GREYS, dtype=np.uint8)[lv])


def tint(im):
    """The colour that people would remember it by."""
    try: rgb = np.asarray(im.convert("RGB").resize((48, 64)), float).reshape(-1, 3) / 255
    except Exception: return ()
    rgb = np.where(rgb > .04045, ((rgb + .055) / 1.055) ** 2.4, rgb / 12.92)
    lms = np.cbrt(rgb @ np.array([[.4122214708, .2119034982, .0883024619], [.5363325363, .6806995451, .2817188376], [.0514459929, .1073969566, .6299787005]]))
    a, b = (lms @ np.array([[1.9779984951, .0259040371], [-2.428592205, .7827717662], [.4505937099, -.808675766]])).T
    c = np.hypot(a, b); hue = np.degrees(np.arctan2(b, a)) % 360; strong = np.where(c > .04, c, 0)
    if (strong > 0).mean() < .06: return ()
    bins = np.bincount((hue // 10).astype(int) % 36, strong, 36); best = np.argmax(bins + np.roll(bins, 1) + np.roll(bins, -1)) * 10 + 5
    near = strong * (np.abs((hue - best + 180) % 360 - 180) < 25); turn = np.radians(hue)
    return round(float(np.clip((c * near).sum() / near.sum(), .06, .13)), 3), round(float(np.degrees(np.arctan2((np.sin(turn) * near).sum(), (np.cos(turn) * near).sum())) % 360))


def sheet(grey, size=(W, H), paper=255):
    """The whole picture in the middle of a screen."""
    im = ImageOps.contain(grey, size, Image.Resampling.LANCZOS); out = Image.new("L", size, paper)
    out.paste(im, ((size[0] - im.width) // 2, (size[1] - im.height) // 2)); return out


def jpeg(grey, quality=82):
    out = io.BytesIO(); grey.save(out, "JPEG", quality=quality, optimize=True, progressive=False); return out.getvalue()


def opened(data):
    try:
        im = Image.open(io.BytesIO(data)); im.load(); return im
    except Image.DecompressionBombError: raise CannotFit("This picture is too large.")
    except Exception: raise CannotFit("This picture is damaged, or of a kind that cannot be read.")


# --- Pictures: wallpapers --------------------------------------------------------------------------------------------

def picture(name, data, how=""):
    real = opened(data); grey = flat(real); wide = grey.width > grey.height * 1.15
    how = how or "fill"
    if how == "turn": grey = grey.rotate(90, expand=True)
    grey = ImageOps.autocontrast(grey, cutoff=(.5, .5))
    if how == "whole":
        edge = np.asarray(grey.resize((32, 32))); edge = np.concatenate([edge[0], edge[-1], edge[:, 0], edge[:, -1]])
        im = sheet(grey, paper=0 if edge.mean() < 110 else 255)
    else: im = ImageOps.fit(grey, (W, H), Image.Resampling.LANCZOS)
    lv = levels(im.filter(ImageFilter.UnsharpMask(1.2, 70, 2)))
    return Made(bmp(lv), f"/wallpapers/{file_name(stem(name))}.bmp", seen(lv), stem(name), "", how, ("fill", "whole", "turn") if wide else ("fill", "whole"), tint(real))


def frame(name, data):
    """A picture with see-through parts, for over the page that was open. The reader wants evenly spaced greys here."""
    im = opened(data).convert("RGBA"); im = ImageOps.contain(im, (W, H), Image.Resampling.LANCZOS); whole = Image.new("RGBA", (W, H)); whole.paste(im, ((W - im.width) // 2, (H - im.height) // 2))
    clear = np.asarray(whole)[..., 3] < 128
    if clear.all() or not clear.any(): raise CannotFit("This picture has no see-through parts.")
    lv = levels(flat(whole)); out = np.dstack([lv * 85] * 3 + [np.where(clear, 0, 255)]).astype(np.uint8); png = io.BytesIO(); Image.fromarray(out, "RGBA").save(png, "PNG", optimize=True)
    return Made(png.getvalue(), f"/.sleep-overlay/{file_name(stem(name))}.png", seen(np.where(clear, 3, lv)), stem(name), "")


def bmp(lv):
    """Two bits a point, from the top: the reader copies it to the screen without any work (as in BmpViewerActivity)."""
    h, w = lv.shape; a = np.zeros((h, (w + 15) // 16 * 16), np.uint8); a[:, :w] = lv
    rows = (a[:, 0::4] << 6 | a[:, 1::4] << 4 | a[:, 2::4] << 2 | a[:, 3::4]).tobytes()
    colours = b"".join(bytes((g, g, g, 0)) for g in (0, 85, 170, 255))
    return b"BM" + struct.pack("<IHHI", 70 + len(rows), 0, 0, 70) + struct.pack("<IiiHHIIiiII", 40, w, -h, 1, 2, 0, len(rows), 2835, 2835, 4, 4) + colours + rows


# --- Books -----------------------------------------------------------------------------------------------------------

def unzip(data):
    try: z = zipfile.ZipFile(io.BytesIO(data))
    except zipfile.BadZipFile: raise CannotFit("This file is damaged: it cannot be opened.")
    if sum(i.file_size for i in z.infolist()) > MOST: raise CannotFit("This file is too large.")
    if any(i.flag_bits & 1 for i in z.infolist()): raise CannotFit("This file has a password on it.")
    return z


def tag(text, name):
    m = re.search(rf"<(?:\w+:)?{name}\b[^>]*>(.*?)</(?:\w+:)?{name}>", text, re.S | re.I)
    return re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", "", m[1]))).strip() if m else ""


def attribute(element, name):
    m = re.search(rf"""\b{name}\s*=\s*["']([^"']*)["']""", element, re.I); return html.unescape(m[1]) if m else ""


def book(name, data, how=""):
    z = unzip(data); names = {i.filename: i for i in z.infolist() if not i.is_dir()}; low = {n.lower(): n for n in names}
    lock = z.read(low["meta-inf/encryption.xml"]).decode("utf-8", "replace") if "meta-inf/encryption.xml" in low else ""
    ways = {a for a in re.findall(r"""EncryptionMethod[^>]*Algorithm\s*=\s*["']([^"']+)""", lock)}
    if "meta-inf/rights.xml" in low or "meta-inf/sinf.xml" in low or ways - {"http://www.idpf.org/2008/embedding", "http://ns.adobe.com/pdf/enc#RC"}:
        raise CannotFit("The shop locked this book to its own app, so the Xteink cannot open it.")
    box = z.read(low["meta-inf/container.xml"]).decode("utf-8", "replace") if "meta-inf/container.xml" in low else ""
    opf = attribute(box[box.find("<rootfile "):], "full-path") if "<rootfile " in box else ""
    if opf not in names: opf = next((n for n in names if n.lower().endswith(".opf")), None)
    if not opf: raise CannotFit("This is not a whole EPUB book.")
    about = z.read(opf).decode("utf-8-sig", "replace"); title = tag(about, "title") or stem(name)

    files, renamed, shrunk = {}, {}, 0
    for n, info in names.items():
        raw = z.read(info); files[n] = raw
        if not n.lower().endswith(PICTURES): continue
        try: new, end = lighter(raw, n)
        except Exception: continue  # the reader leaves out a picture that it cannot read; so do we
        if new is None: continue
        shrunk += 1
        if end:
            files.pop(n); to = n + end; renamed[pathlib.PurePosixPath(n).name] = pathlib.PurePosixPath(to).name; files[to] = new
        else: files[n] = new
    if renamed:
        for n in list(files):
            if n.lower().endswith((".opf", ".xhtml", ".html", ".htm", ".xml", ".ncx", ".css", ".svg")): files[n] = follow(files[n], renamed, n == opf)
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as to:
        to.writestr(zipfile.ZipInfo("mimetype"), b"application/epub+zip")
        for n, raw in files.items():
            if n == "mimetype": continue
            to.writestr(zipfile.ZipInfo(n, (2026, 1, 1, 0, 0, 0)), raw, zipfile.ZIP_STORED if n.lower().endswith((".jpg", ".jpeg", ".png", ".gif")) else zipfile.ZIP_DEFLATED)
    made = out.getvalue()
    if len(made) >= len(data) and not renamed: made = data
    front, colour = cover(names, z, opf, about)
    return Made(made, f"/Books/{file_name(title)}.epub", front or words(title, tag(about, "creator")), title, f"{shrunk} pictures made lighter" if shrunk > 1 else "", tint=colour)


def lighter(raw, name):
    """The picture in greys, no larger than the screen. (None, "") when it is good as it is; an ending when its kind changes."""
    im = Image.open(io.BytesIO(raw)); real = im.format; end = pathlib.PurePath(name).suffix.lower()
    if real == "GIF": return None, ""
    big = max(im.size) > H; awkward = im.info.get("progressive") or im.mode in ("CMYK", "I", "I;16", "F")
    keep = {"JPEG": (".jpg", ".jpeg"), "PNG": (".png",)}.get(real, ())
    if end in keep and not big and not awkward and im.mode in ("L", "1", "P"): return None, ""
    grey = flat(im); grey.thumbnail((H, H), Image.Resampling.LANCZOS)
    if end == ".png" and real == "PNG":
        out = io.BytesIO(); grey.save(out, "PNG", optimize=True); new = out.getvalue()
    else: new = jpeg(grey)
    if end not in (".jpg", ".jpeg", ".png") or end == ".png" and real != "PNG": return new, ".jpg"
    return (new, "") if len(new) < len(raw) or big or awkward or real not in ("JPEG", "PNG") else (None, "")


def follow(raw, renamed, opf):
    s = raw.decode("utf-8", "surrogateescape")
    for old, new in renamed.items():
        for a, b in {(old, new), (urllib.parse.quote(old), urllib.parse.quote(new)), (html.escape(old), html.escape(new))}:
            s = re.sub(rf"(?<=[/\"'(\s=]){re.escape(a)}(?=[\"')\s#?])", lambda _: b, s)
            if opf: s = re.sub(rf"<(?:\w+:)?item\b[^>]*{re.escape(b)}[^>]*>", lambda m: re.sub(r"""media-type\s*=\s*["'][^"']*["']""", 'media-type="image/jpeg"', m[0]), s)
    return s.encode("utf-8", "surrogateescape")


def cover(names, z, opf, about):
    items = re.findall(r"<(?:\w+:)?item\b[^>]*>", about); pics = [i for i in items if attribute(i, "media-type").startswith("image/")]
    said = next((attribute(m, "content") for m in re.findall(r"<(?:\w+:)?meta\b[^>]*>", about) if attribute(m, "name") == "cover"), None)
    for test in (lambda i: "cover-image" in attribute(i, "properties"), lambda i: said and attribute(i, "id") == said,
                 lambda i: "cover" in (attribute(i, "id") + attribute(i, "href")).lower()):
        for i in filter(test, pics):
            at = str(pathlib.PurePosixPath(opf).parent / urllib.parse.unquote(attribute(i, "href"))).removeprefix("./")
            try: im = Image.open(io.BytesIO(z.read(names[at]))); return seen(levels(sheet(flat(im)))), tint(im)
            except Exception: continue
    return None, ()


def words(title, under=""):
    """A plain title page for what has no cover."""
    from PIL import ImageDraw, ImageFont
    im = Image.new("L", (W, H), 255); d = ImageDraw.Draw(im)
    def font(size, bold=False):
        try: return ImageFont.truetype("georgiab.ttf" if bold else "georgia.ttf", size)
        except OSError: return ImageFont.load_default(size)
    def lines(s, f):
        out = [""]
        for w in s.split():
            if out[-1] and d.textlength(out[-1] + " " + w, f) > W - 96: out.append(w)
            else: out[-1] = (out[-1] + " " + w).strip()
        return out[:7]
    big, small = font(46, True), font(25); y = 190
    d.rectangle((26, 26, W - 27, H - 27), outline=0, width=3)
    for l in lines(title, big): d.text((W / 2, y), l, 0, big, "ma"); y += 60
    y += 26
    for l in lines(under, small) if under else (): d.text((W / 2, y), l, 43, small, "ma"); y += 36
    return seen(levels(im, False))


def text(name, data, how=""):
    for code in ("utf-8-sig", "utf-16" if data[:2] in (b"\xff\xfe", b"\xfe\xff") else "cp1252", "latin-1"):
        try: s = data.decode(code); break
        except UnicodeDecodeError: continue
    end = pathlib.PurePath(name).suffix.lower(); s = s.replace("\r\n", "\n").replace("\r", "\n")
    return Made(s.encode(), f"/Books/{file_name(stem(name))}{end}", words(stem(name)), stem(name))


def epub(title, author, chapters):
    """[(name, [paragraph, ...]), ...] as a book. A paragraph that starts with # is a headline."""
    e = html.escape; made = str(abs(hash((title, author, len(chapters))))); out = io.BytesIO()
    page = lambda head, body: f'<?xml version="1.0" encoding="utf-8"?>\n<html xmlns="http://www.w3.org/1999/xhtml"><head><title>{e(head)}</title></head><body>{body}</body></html>'
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr(zipfile.ZipInfo("mimetype"), b"application/epub+zip")
        z.writestr("META-INF/container.xml", '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="book.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
        n = range(len(chapters))
        z.writestr("book.opf", f'<?xml version="1.0" encoding="utf-8"?><package xmlns="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="id"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>{e(title)}</dc:title><dc:creator>{e(author)}</dc:creator><dc:language>en</dc:language><dc:identifier id="id">xteink-{made}</dc:identifier></metadata><manifest><item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>'
                   + "".join(f'<item id="c{i}" href="c{i}.xhtml" media-type="application/xhtml+xml"/>' for i in n) + '</manifest><spine toc="ncx">' + "".join(f'<itemref idref="c{i}"/>' for i in n) + "</spine></package>")
        z.writestr("toc.ncx", f'<?xml version="1.0" encoding="utf-8"?><ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1"><head><meta name="dtb:uid" content="xteink-{made}"/></head><docTitle><text>{e(title)}</text></docTitle><navMap>'
                   + "".join(f'<navPoint id="n{i}" playOrder="{i + 1}"><navLabel><text>{e(c[0])}</text></navLabel><content src="c{i}.xhtml"/></navPoint>' for i, c in enumerate(chapters)) + "</navMap></ncx>")
        for i, (head, body) in enumerate(chapters):
            z.writestr(f"c{i}.xhtml", page(head, "".join(f"<h2>{e(p[1:].strip())}</h2>" if p.startswith("#") else f"<p>{e(p)}</p>" for p in body)))
    return out.getvalue()


# --- Word, web pages and FictionBook become books ----------------------------------------------------------------------

def paper(name, data, how=""):
    end = pathlib.PurePath(name).suffix.lower(); title, author = stem(name), ""
    if end == ".docx":
        z = unzip(data); names = set(z.namelist())
        if "word/document.xml" not in names: raise CannotFit("This Word file is damaged: it cannot be opened.")
        core = z.read("docProps/core.xml").decode("utf-8", "replace") if "docProps/core.xml" in names else ""; title, author = tag(core, "title") or title, tag(core, "creator"); body = []
        for p in re.findall(r"<w:p[ >].*?</w:p>", z.read("word/document.xml").decode("utf-8", "replace"), re.S):
            said = html.unescape("".join(m[1] if m[1] else " " for m in re.finditer(r"<w:t(?: [^>]*)?>([^<]*)</w:t>|<w:(?:tab|br|cr)\b[^>]*/>", p))).strip()
            if said: body.append(("# " if re.search(r'<w:pStyle w:val="(?:Heading|Title|Titre|berschrift)', p, re.I) else "") + said)
    else:
        found = re.search(rb"""(?:encoding|charset)\s*=\s*["']?([\w-]+)""", data[:2048])
        try: s = data.decode(found[1].decode() if found else "utf-8-sig", "replace")
        except LookupError: s = data.decode("utf-8", "replace")
        if end == ".fb2":
            about = re.search(r"<title-info>.*?</title-info>", s, re.S); about = about[0] if about else ""; title = tag(about, "book-title") or title; author = f"{tag(about, 'first-name')} {tag(about, 'last-name')}".strip()
            s = "".join(re.findall(r"<body.*?</body>", s, re.S)); s = re.sub(r"<title>(.*?)</title>", lambda m: "<h2>" + re.sub(r"<[^>]+>", " ", m[1]) + "</h2>", s, flags=re.S)
        else: title = tag(s, "title") or title; s = re.sub(r"<(script|style|head|nav|noscript)\b.*?</\1>", "", s, flags=re.S | re.I)
        s = re.sub(r"<(h[1-3])\b[^>]*>(.*?)</\1>", lambda m: "\0# " + re.sub(r"<[^>]+>", "", m[2]).strip() + "\0", s, flags=re.S | re.I); s = re.sub(r"</?(?:p|div|li|br|tr|blockquote|section|article|v|empty-line|h[4-6])\b[^>]*>", "\0", s, flags=re.I)
        body = [x for x in (re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", "", p))).strip() for p in s.split("\0")) if x not in ("", "#")]
    if not body: raise CannotFit("There are no words in this file.")
    chapters = []
    for p in body:
        if p.startswith("# ") or not chapters: chapters.append((p.removeprefix("# ") if p.startswith("# ") else title, []))
        chapters[-1][1].append(p)
    return Made(epub(title, author, chapters), f"/Books/{file_name(title)}.epub", words(title, author), title, f"{len(chapters)} chapters" if len(chapters) > 1 else "Now a book")


# --- Fonts: the reader takes them as they are ------------------------------------------------------------------------------

def font(name, data, how=""):
    from PIL import ImageDraw, ImageFont
    if len(data) > 8 << 20: raise CannotFit("This font is larger than 8 MB. The Xteink has no room for that.")
    try: draw = lambda size: ImageFont.truetype(io.BytesIO(data), size); family, style = draw(20).getname()
    except Exception: raise CannotFit("This font is damaged, or not a real TTF or OTF.")
    clean = lambda s: re.sub(r"[^A-Za-z0-9_-]+", "", (s or "").title() if (s or "").islower() else s or ""); short, look = clean(family) or clean(stem(name)) or "Font", clean(style) or "Regular"
    im = Image.new("L", (W, H), 255); d = ImageDraw.Draw(im); big = 64
    while big > 26 and d.textlength(family or short, draw(big)) > W - 72: big -= 4
    d.text((36, 60), family or short, 0, draw(big)); d.text((36, 146), style or "", 43, draw(24)); d.line((36, 200, W - 36, 200), 0, 2); y = 226
    for size in (18, 24, 30, 38):
        line, f = "", draw(size)
        for word in "It was a bright cold day in April, and the clocks were striking thirteen. 0123456789".split():
            if line and d.textlength(line + " " + word, f) > W - 72:
                d.text((36, y), line, 0, f); y += round(size * 1.4); line = word
            else: line = (line + " " + word).strip()
        d.text((36, y), line, 0, f); y += round(size * 1.4) + 20
        if y > H - 120: break
    return Made(data, f"/fonts/{short}/{short}-{look}{pathlib.PurePath(name).suffix.lower()}", seen(levels(im, False)), f"{family or short} {style or ''}".strip(), "Choose it in Settings, Reader, Text Settings")


# --- PDF: its words set again as a book, or its real pages on the sideways screen ----------------------------------------

def pdf(name, data, how=""):
    import pypdfium2 as pdfium
    try: doc = pdfium.PdfDocument(data)
    except pdfium.PdfiumError as e: raise CannotFit("This PDF has a password on it." if "assword" in str(e) else "This PDF is damaged: it cannot be opened.")
    try:
        n = len(doc)
        if not n: raise CannotFit("There are no pages in this PDF.")
        title = (doc.get_metadata_dict().get("Title") or "").strip(); author = (doc.get_metadata_dict().get("Author") or "").strip()
        if len(title) < 3 or re.search(r"\.(docx?|pdf|indd|qxd|tex)$|^untitled|^microsoft word", title, re.I): title = stem(name)
        raw = [doc[i].get_textpage().get_text_range().replace("\r\n", "\n").replace("\r", "\n") for i in range(n)]
        plenty = sum(len(re.sub(r"\s", "", t)) for t in raw) / n
        ways = ("text", "pages") if plenty > 120 else ("pages",)
        how = how if how in ways else "text" if plenty > 600 else "pages"
        small = doc[0].render(scale=H / max(1, doc[0].get_height())).to_pil(); colour = tint(small); look = seen(levels(sheet(small.convert("L"))))
        if how == "text":
            chapters = by_chapter(paragraphs(raw), [(b.get_title(), d.get_index()) for b in doc.get_toc(max_depth=2) if (d := b.get_dest()) and d.get_index() is not None], title)
            return Made(epub(title, author, chapters), f"/Books/{file_name(title)}.epub", look, title, f"{n} pages, words that you can resize", how, ways, colour)
        if n > 1500: raise CannotFit("This PDF has more than 1,500 pages. Split it first.")
        screens, starts = [seen_screen(look)], {}
        for i in range(n): starts[i] = len(screens) + 1; screens += page_screens(doc[i])
        marks = [(b.get_title(), starts[d.get_index()]) for b in doc.get_toc(max_depth=1) if (d := b.get_dest()) and d.get_index() in starts]
        return Made(xtc(title, author, screens, marks), f"/Books/{file_name(title)}.xtc", look, title, f"{n} pages, read sideways", how, ways, colour)
    finally: doc.close()


def paragraphs(raw):
    """The lines of each page joined to paragraphs again; page numbers and running heads left out."""
    pages = [[l.strip() for l in t.split("\n") if l.strip()] for t in raw]; bare = lambda l: re.sub(r"\d+|\b[ivxlc]+\b", "", l.lower()).strip(" -–—.|")
    often = {}
    for p in pages:
        for l in {bare(x) for x in p[:2] + p[-2:]}: often[l] = often.get(l, 0) + 1
    drop = {l for l, c in often.items() if c > max(2, len(pages) * .15) or not l}
    pages = [[l for i, l in enumerate(p) if not ((i < 2 or i >= len(p) - 2) and bare(l) in drop and len(l) < 90)] for p in pages]
    long = sorted(len(l) for p in pages for l in p); full = long[int(len(long) * .8)] if long else 60
    out, open_ = [], False
    for p in pages:
        done = []
        for i, l in enumerate(p):
            l = l.replace("\ufffe", "\u00ad").replace("\x02", "\u00ad")
            head = len(l) < full * .7 and re.match(r"(chapter|chapitre|part|partie|prologue|epilogue|introduction)\b", l, re.I)
            if open_ and not head:
                before = (done or out[-1])
                if before[-1].endswith("\u00ad") or re.search(r"[a-zà-ÿ]-$", before[-1]) and re.match(r"[a-zà-ÿ]", l): before[-1] = before[-1][:-1] + l
                else: before[-1] += " " + l
            else: done.append(("# " if head else "") + l)
            open_ = not head and (len(l) > full * .72 and not (len(l) < full * .9 and re.search(r"[.!?:”\"»]$", l)) or l.endswith(("-", "\u00ad", ",")))
        out.append(done or [""] if not out else done)
        if not out[-1]: out[-1] = [""]
    return [[x.replace("\u00ad", "") for x in p if x] for p in out]


def by_chapter(pages, marks, title):
    marks = sorted({at: name for name, at in reversed(marks) if name and at < len(pages)}.items())
    if len(marks) < 2: marks = [(i, f"Page {i + 1}") for i in range(0, len(pages), 20)] if len(pages) > 20 else [(0, title)]
    if marks[0][0] > 0: marks.insert(0, (0, title))
    return [(m[1], [x for p in pages[m[0]:marks[k + 1][0] if k + 1 < len(marks) else None] for x in p] or [m[1]]) for k, m in enumerate(marks)]


def page_screens(page):
    """The real page as wide as the sideways screen, its empty edges cut off, in as many steps as it takes."""
    import pypdfium2.raw as c
    small = np.asarray(page.render(scale=1, grayscale=True).to_pil().convert("L")); ink = small < 235; h, w = small.shape
    if not ink.any(): return [np.full((W, H), 3, np.uint8)]
    ys, xs = np.where(ink.any(1))[0], np.where(ink.any(0))[0]
    x0, x1, y0, y1 = max(0, xs[0] - 6), min(w, xs[-1] + 7), max(0, ys[0] - 6), min(h, ys[-1] + 7)
    if x1 - x0 < w * .5: x0, x1 = int(w * .1), int(w * .9)  # a few words only: not blown up to fill the screen
    s = min(6, H / (x1 - x0)); big = page.render(scale=s, grayscale=True).to_pil().convert("L")
    im = big.crop((round(x0 * s), round(y0 * s), round(x0 * s) + H, round(y1 * s)))
    pictures = any(o.type == c.FPDF_PAGEOBJ_IMAGE for o in page.get_objects(max_depth=3))
    im = im.filter(ImageFilter.UnsharpMask(1, 90, 0)).point([0 if v < 40 else 255 if v > 225 else round(255 * ((v - 40) / 185) ** 1.15) for v in range(256)])
    lv = levels(im, pictures); high = lv.shape[0]
    if high <= W: out = np.full((W, H), 3, np.uint8); at = (W - high) // 2; out[at:at + high] = lv; return [out]
    n = -(-high // W); return [lv[(t := round(k * (high - W) / (n - 1))):t + W] for k in range(n)]


def seen_screen(look): return np.searchsorted(GREYS, np.asarray(look)).astype(np.uint8)


def xtc(title, author, screens, marks=()):
    """The reader's own kind of book for ready-made screens (book.swift in tools/picturebook)."""
    code = np.array([3, 1, 2, 0], np.uint8); pages = []
    for lv in screens:
        h, w = lv.shape; v = code[lv].T[::-1]
        bits = np.packbits(v >> 1 & 1, axis=1).tobytes() + np.packbits(v & 1, axis=1).tobytes()
        pages.append((w, h, struct.pack("<IHHBBIQ", 0x00485458, w, h, 0, 0, len(bits), 0) + bits))
    cut = lambda s, n: s.encode()[:n - 1].decode("utf-8", "ignore").encode().ljust(n, b"\0")
    table = 0xF8 + 96 * len(marks); at = data = table + 16 * len(pages)
    head = struct.pack("<IBBHBBBBIQQQQQ", 0x48435458, 1, 0, len(pages), 0, 1, 0, 1 if marks else 0, 1, 0x38, table, data, 0, 0xF8) + cut(title, 128) + cut(author, 64)
    for i, (name, first) in enumerate(marks): head += cut(name, 80) + struct.pack("<HH", first, marks[i + 1][1] - 1 if i + 1 < len(marks) else len(pages)) + bytes(12)
    for w, h, raw in pages: head += struct.pack("<QIHH", at, len(raw), w, h); at += len(raw)
    assert len(head) == data; return head + b"".join(p[2] for p in pages)


# --- Comics ----------------------------------------------------------------------------------------------------------

def natural(s): return [int(x) if x.isdigit() else x.lower() for x in re.split(r"(\d+)", s)]


def comic(name, data, how=""):
    if data[:2] == b"PK":
        z = unzip(data); names = [i.filename for i in z.infolist() if i.filename.lower().endswith(PICTURES) and not i.filename.startswith("__MACOSX") and "/." not in "/" + i.filename]
        pages = [z.read(n) for n in sorted(names, key=natural)]
    else: pages = from_rar(data)
    if not pages: raise CannotFit("There are no pictures in this file.")
    return comic_of(stem(name), pages)


def from_rar(data):
    """Windows' own tar reads RAR and 7z. It gives the pictures one by one; nothing is written where it says."""
    with tempfile.TemporaryDirectory() as folder:
        file = pathlib.Path(folder, "comic"); file.write_bytes(data); tar = [r"C:\Windows\System32\tar.exe"]; quiet = {"capture_output": True, "creationflags": subprocess.CREATE_NO_WINDOW}
        if subprocess.run(tar + ["-tf", str(file)], **quiet).returncode: raise CannotFit("This comic cannot be opened. Send it as CBZ.")
        out = pathlib.Path(folder, "out"); out.mkdir(); subprocess.run(tar + ["-xf", str(file), "-C", str(out)], timeout=300, **quiet)
        found = [p for p in out.rglob("*") if p.is_file() and not p.is_symlink() and p.suffix.lower() in PICTURES]
        return [p.read_bytes() for p in sorted(found, key=lambda p: natural(str(p.relative_to(out))))]


def comic_of(title, pages, path=None, done=lambda n: None):
    out, look, colour, n, strip = io.BytesIO(), None, (), 0, False
    with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:
        for k, raw in enumerate(pages):
            done(k)
            try: real = opened(raw); grey = flat(real)
            except CannotFit: continue
            if look is None or strip and grey.height > grey.width * .8: look = None; colour = tint(real); strip = grey.height < grey.width * .5  # a title strip is no cover
            for part in comic_page(grey):
                if look is None: look = seen(levels(sheet(part)))
                n += 1; z.writestr(zipfile.ZipInfo(f"{n:04}.jpg"), jpeg(part, 80))
    if not n: raise CannotFit("None of the pages could be read.")
    return Made(out.getvalue(), path or f"/Manga/{file_name(title)}.cbz", look, title, f"{n} pages" if n > 1 else "1 page", tint=colour)


def comic_page(grey):
    if grey.height > grey.width * 2.6:  # a strip that is scrolled on a phone: cut into screens
        grey = grey.resize((W, max(1, round(grey.height * W / grey.width))), Image.Resampling.LANCZOS)
        cuts = list(range(0, grey.height, H))
        if len(cuts) > 1 and grey.height - cuts[-1] < 120: cuts.pop()
        return [grey.crop((0, a, W, b)) for a, b in zip(cuts, cuts[1:] + [grey.height])]
    wide = grey.width > grey.height; most = (1400, 1000) if wide else (H, 1300)  # sharp enough to look closer and to read sideways
    if grey.width > most[0] or grey.height > most[1]: grey.thumbnail(most, Image.Resampling.LANCZOS)
    return [grey]
