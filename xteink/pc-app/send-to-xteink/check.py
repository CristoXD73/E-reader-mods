"""Tests for the app, all with made-up files and a made-up website. check.py"""
import http.server, io, json, pathlib, struct, sys, threading, zipfile
import numpy as np
from PIL import Image, ImageDraw
import fit, sites
bad = 0


def say(what, ok, more=""):
    global bad; bad += not ok; print("PASS" if ok else "FAIL", what, more, flush=True)


def refused(why, *a):
    try: fit.fit(*a)
    except fit.CannotFit as e: return why in str(e)
    return False


def photo(w, h, kind="JPEG", mode="RGB", **k):
    y, x = np.mgrid[0:h, 0:w]; a = np.stack([x * 255 / w, y * 255 / h, (x + y) % 256], 2).astype(np.uint8); im = Image.fromarray(a).convert(mode); out = io.BytesIO(); im.save(out, kind, **k); return out.getvalue()


def greys(im): return set(np.unique(np.asarray(im))) <= set(fit.GREYS)


# Pictures
m = fit.fit("My: photo?.jpg", photo(3000, 2000)); off, = struct.unpack_from("<I", m.data, 10)
say("a photo becomes a 480 x 800 picture of 96 KB", m.data[:2] == b"BM" and struct.unpack_from("<ii", m.data, 18) == (480, -800) and len(m.data) == 70 + 120 * 800 and off == 70, f"{len(m.data)} bytes")
v = np.frombuffer(m.data, np.uint8, offset=70).reshape(800, 120); un = np.stack([v >> s & 3 for s in (6, 4, 2, 0)], 2).reshape(800, 480)
say("its points are the ones in the preview", (np.array(fit.GREYS)[un] == np.asarray(m.look)).all() and greys(m.look)); say("its name suits the card", m.path == "/wallpapers/My photo.bmp", m.path)
say("a wide photo can be turned, a tall one not", m.ways == ("fill", "whole", "turn") and fit.fit("a.png", photo(500, 900, "PNG")).ways == ("fill", "whole"))
heic = io.BytesIO(); Image.open(io.BytesIO(photo(800, 600))).save(heic, "HEIF"); say("an iPhone photo (HEIC) opens", fit.fit("IMG_1.HEIC", heic.getvalue(), "turn").look.size == (480, 800))
flat = np.asarray(fit.fit("g.png", (lambda o: (Image.fromarray(np.tile(np.linspace(0, 255, 480, dtype=np.uint8), (800, 1))).save(o, "PNG"), o.getvalue())[1])(io.BytesIO())).look, float)
say("tones stay true", max(abs(flat[:, x:x + 48].mean() - (x + 24) / 480 * 255) for x in range(48, 432, 48)) < 16)

# Books
def epub(extra={}, pics=True):
    out = io.BytesIO(); z = zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED); z.writestr("mimetype", "application/epub+zip")
    z.writestr("META-INF/container.xml", '<container><rootfiles><rootfile media-type="x" full-path="OPS/b.opf"/></rootfiles></container>')
    z.writestr("OPS/b.opf", '<package><metadata><dc:title>Tom &amp; Ana: a tale</dc:title><dc:creator>A. Writer</dc:creator><meta name="cover" content="c"/></metadata><manifest><item id="c" href="img/cov.jpg" media-type="image/jpeg"/><item id="w" href="img/my%20map.webp" media-type="image/webp"/><item id="p" href="p.xhtml" media-type="application/xhtml+xml"/></manifest></package>')
    z.writestr("OPS/p.xhtml", '<html><body><p>Héllo</p><img src="img/my%20map.webp"/><img src="img/cov.jpg"/></body></html>')
    if pics: z.writestr("OPS/img/cov.jpg", photo(1600, 2400, quality=95, progressive=True)); z.writestr("OPS/img/my map.webp", photo(1200, 900, "WEBP"))
    for n, d in extra.items(): z.writestr(n, d)
    z.close(); return out.getvalue()
raw = epub(); m = fit.fit("x.epub", raw); z = zipfile.ZipFile(io.BytesIO(m.data)); c = Image.open(io.BytesIO(z.read("OPS/img/cov.jpg")))
say("a book gets lighter and keeps its name", len(m.data) < len(raw) / 3 and m.path == "/Books/Tom & Ana a tale.epub", f"{len(raw) // 1024} -> {len(m.data) // 1024} KB, {m.path}")
say("its pictures fit the screen, in greys, of the simple kind", max(c.size) == 800 and c.mode == "L" and not c.info.get("progressive"))
say("a WebP picture is changed everywhere it is named", "OPS/img/my map.webp.jpg" in z.namelist() and b'src="img/my%20map.webp.jpg"' in z.read("OPS/p.xhtml") and b'href="img/my%20map.webp.jpg" media-type="image/jpeg"' in z.read("OPS/b.opf"))
say("its words are untouched, the mark stands first", "Héllo".encode() in z.read("OPS/p.xhtml") and z.infolist()[0].filename == "mimetype" and z.infolist()[0].compress_type == 0 and z.testzip() is None); say("its cover is the preview", greys(m.look) and np.asarray(m.look).std() > 20)
say("a locked book is told apart", refused("locked", "x.epub", epub({"META-INF/rights.xml": "<r/>"})) and refused("locked", "x.epub", epub({"META-INF/encryption.xml": '<EncryptionMethod Algorithm="http://www.w3.org/2001/04/xmlenc#aes128-cbc"/>'})))
say("a locked font does not count as a locked book", fit.fit("x.epub", epub({"META-INF/encryption.xml": '<EncryptionMethod Algorithm="http://www.idpf.org/2008/embedding"/>'})).title.startswith("Tom"))
say("sound, Kindle, tickets, junk: a clear answer", refused("sound", "a.m4b", b"") and refused("Kindle", "a.azw3", b"") and refused("ticket", "a.acsm", b"") and refused("damaged", "a.epub", b"junk") and refused("cannot be read", "a.jpg", b"junk") and refused("damaged", "a.pdf", b"junk") and refused("cannot open", "a.exe", b""))
m = fit.fit("notes.txt", "Caf\u00e9\r\nline".encode("cp1252")); say("an old text file becomes a readable one", m.data == "Café\nline".encode() and m.path == "/Books/notes.txt")

# PDF
def paper(pages):
    ims = []
    for n in range(pages):
        im = Image.new("L", (1240, 1754), 255); d = ImageDraw.Draw(im)
        for y in range(200, 1550, 40): d.rectangle((170, y, 1070, y + 16), fill=0)
        ims.append(im)
    out = io.BytesIO(); ims[0].save(out, "PDF", save_all=True, append_images=ims[1:], resolution=150); return out.getvalue()
m = fit.fit("scan.pdf", paper(3)); magic, a_, b_, n = struct.unpack_from("<IBBH", m.data); table, data = struct.unpack_from("<QQ", m.data, 24); at, size, w, h = struct.unpack_from("<QIHH", m.data, table + 16)
say("a scan becomes real pages, sideways", m.path == "/Books/scan.xtc" and magic == 0x48435458 and (w, h) == (800, 480) and struct.unpack_from("<I", m.data, at)[0] == 0x00485458 and size == 96022, f"{n} screens")
last = struct.unpack_from("<QIHH", m.data, table + 16 * (n - 1)); say("its list of pages adds up", last[0] + last[1] == len(m.data) and m.ways == ("pages",))
lv = np.random.default_rng(1).integers(0, 4, (480, 800), dtype=np.uint8); x = fit.xtc("T", "A", [lv], [("One", 1)]); o = struct.unpack_from("<Q", x, struct.unpack_from("<Q", x, 24)[0])[0] + 22
p = np.unpackbits(np.frombuffer(x, np.uint8, 96000, o)).reshape(2, 800, 480); back = np.array([3, 1, 2, 0])[(p[0] << 1 | p[1])[::-1].T]; say("every point of a page is in its place", (back == lv).all())
t = ["BOOK TITLE\nChapter 1\nIt was a long line of words that goes all the way over to the oth-\ner side of the page, and here it goes on just as long as before, and\nthen it ends.\nA new one begins here and it is also of quite a good length, all\n%d" % 1] + ["BOOK TITLE\nthe way to the next page. More words %s follow in this line, which is long.\nThe end %s of page.\n%d" % (c, c, k) for k, c in enumerate("abcdefg", 2)]
j = fit.paragraphs(t); say("lines become paragraphs, over the page too", j[0][0] == "# Chapter 1" and "other side" in j[0][1] and j[0][-1].startswith("A new one") and "to the next page" in j[0][-1] and not any("BOOK TITLE" in x or x.isdigit() for p in j for x in p), str(j[0][1])[:70])
import pypdfium2 as pdfium
def written():
    pics = "\n".join(f"BT /F1 11 Tf 72 {740 - 15 * i} Td (Line {i} of this page has a good number of words in it, so that it is rather full.) Tj ET" for i in range(40)).encode()
    obj = [b"<</Type/Catalog/Pages 2 0 R>>", b"<</Type/Pages/Kids[3 0 R]/Count 1>>", b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Contents 4 0 R/Resources<</Font<</F1 5 0 R>>>>>>", b"<</Length %d>>stream\n" % len(pics) + pics + b"\nendstream", b"<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>"]
    out = b"%PDF-1.4\n"; at = []
    for i, o in enumerate(obj, 1): at.append(len(out)); out += b"%d 0 obj" % i + o + b"endobj\n"
    x = len(out); return out + b"xref\n0 6\n0000000000 65535 f \n" + b"".join(b"%010d 00000 n \n" % a for a in at) + b"trailer<</Size 6/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF" % x
m = fit.fit("My_paper.pdf", written()); say("a PDF with words becomes a book", m.how == "text" and m.path == "/Books/My paper.epub" and b"rather full" in zipfile.ZipFile(io.BytesIO(m.data)).read("c0.xhtml")); say("or real pages when you like", fit.fit("p.pdf", written(), "pages").path == "/Books/p.xtc")
again = fit.fit("again.epub", m.data); say("the book that comes out opens again", again.title == "My paper")

# Comics
def cbz(pages):
    out = io.BytesIO(); z = zipfile.ZipFile(out, "w")
    for n, d in pages.items(): z.writestr(n, d)
    z.close(); return out.getvalue()
m = fit.fit("One Two v01.cbz", cbz({"p10.png": photo(1600, 2300, "PNG"), "p2.jpg": photo(2000, 1400), "__MACOSX/p1.jpg": b"x", "strip.webp": photo(700, 6000, "WEBP"), "read.txt": b"x"})); z = zipfile.ZipFile(io.BytesIO(m.data)); s = [Image.open(io.BytesIO(z.read(n))) for n in z.namelist()]
say("a comic keeps its order, sized for the screen", s[0].width == 1400 and s[1].size[0] <= 800 and all(i.mode == "L" for i in s) and m.path == "/Manga/One Two v01.cbz", f"{len(s)} pages"); say("a long strip is cut into screens", len(s) == 2 + 5 and all(i.width == 480 for i in s[2:]) and sum(i.height for i in s[2:]) == 4114, str([i.size for i in s[2:]]))

# Websites: a made-up one on this PC
P = {"/": '<title>Fun Scans</title><form action="/find"><input type="search" name="s"></form>' + "".join(f'<a href="/manga/m{i}/"><img data-src="/c/{i}.jpg" src="data:x" alt="Manga {i}"></a><a href="/manga/m{i}/chapter-9/">Chapter 9</a>' for i in range(8)),
     "/manga/m1/": '<title>Read Manga One Online - Fun Scans</title><meta property="og:title" content="Manga One"><meta property="og:image" content="/c/1.jpg"><a href="/manga/m2/chapter-3/">Chapter 3</a>' + "".join(f'<li><a href="/manga/m1/chapter-{str(n).replace(".", "-")}/"> Chapter {n}  <span>2 days ago</span></a></li>' for n in (10, 9, 2.5, 2, 1)),
     "/manga/m1/chapter-1/": '<img src="/logo.png"><img src="/ads/1.jpg">' + "".join(f'<img data-src=" /up/1/{n}.jpg ">' for n in (1, 2, 3)), "/manga/m1/chapter-2/": '<img src="/logo.png"><script>var p=["\\/up\\/2\\/01.webp","\\/up\\/2\\/02.webp"];</script>', "/none/": "<p>Hi</p>"}
P["/find?s=one"] = P["/find?s=second+name"] = P["/"].replace("/manga/m0/", "/manga/found/"); P["/find?s=qzxvqzx"] = "<p>Nothing</p>"
# A second one, built as others are: the name beside the cover, chapters as c001, a web page for every page, a search without a form
P["/b/"] = '<title>B</title><form id="login"><input type="text" name="name"><input type="password" name="pass"></form><input id="searchInput" type="text"><a href="/b/hot/">Hot Manga</a>' + "".join(f'<a href="/b/manga/x{i}/"><img src="/c/x{i}.jpg"></a><a href="/b/manga/x{i}/">The New {i}</a>' for i in range(5)) + '<a class="next" href="/b/2.htm">next</a>'
P["/b/manga/x1/"] = "<title>X One</title>" + "".join(f'<a href="/b/manga/x1/c{n:03}/">X One {n}</a>' for n in (12, 2, 1)) + '<a href="/b/manga/x2/c001/">X Two 1</a>'
P["/b/manga/x1/c001/"] = '<select><option value="/b/manga/x1/c001/">Ch.001</option><option value="/b/manga/x1/c002/">Ch.002</option></select><img id="image" src="/up/b/1.jpg"><select>' + "".join(f'<option value="/b/manga/x1/c001/{str(n) + ".html" if n > 1 else ""}">{n:02}</option>' for n in (1, 2, 3)) + '<option value="/b/manga/x1/c001/featured.html">Featured</option></select>'
P["/b/manga/x1/c001/2.html"] = '<img src="/logo.png"><img id="image" src="/up/b/2.jpg">'; P["/b/manga/x1/c001/3.html"] = '<img id="image" src="/up/b/3.jpg">'
P["/search?q=thing"] = P["/search?q=qzxvqzx"] = P["/b/"]; P["/search?name=thing"] = P["/b/"].replace("/b/manga/x0/", "/b/manga/thing/").replace("The New 0", "Some Thing")
class Site(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        if self.path == "/shut/": self.send_response(403); self.end_headers(); return
        d = P[self.path].encode() if self.path in P else photo(900, 1300) if "/up/" in self.path else None
        if "/up/" in self.path and "/manga/" not in (self.headers.get("Referer") or ""): d = None
        self.send_response(200 if d else 404); self.end_headers(); self.wfile.write(d or b"")
server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site); threading.Thread(target=server.serve_forever, daemon=True).start(); base = f"http://127.0.0.1:{server.server_port}"
try: sites.look(base); ok = False
except fit.CannotFit as e: ok = "not on the internet" in str(e)
say("machines at home are out of reach", ok); real, sites.check = sites.check, lambda u: None; get = sites.get; sites.get = lambda *a, **k: get(*a, **{**k, "pause": 0})
a = sites.look(base + "/"); say("the front page of a website lists its manga", len(a["manga"]) == 8 and not a["chapters"] and a["search"] and a["manga"][0]["cover"].endswith("/c/0.jpg") and a["manga"][0]["title"] == "Manga 0")
a = sites.look(base + "/manga/m1/"); say("a manga lists its own chapters, first to last", a["title"] == "Manga One" and [c["name"] for c in a["chapters"]] == ["Chapter 1", "Chapter 2", "Chapter 2.5", "Chapter 9", "Chapter 10"] and all("/m1/" in c["url"] for c in a["chapters"]), str([c["name"] for c in a["chapters"]]))
say("the website's search is used", len(sites.search(base + "/", "one")["manga"]) == 8); say("the pages of a chapter come, without logo and adverts", len(sites.chapter(base + "/manga/m1/chapter-1/")) == 3); say("pages that only stand in a script too", len(sites.chapter(base + "/manga/m1/chapter-2/")) == 2)
def told(f, *a):
    try: f(*a); return ""
    except fit.CannotFit as e: return str(e)
say("a website that shuts out apps: a clear answer", "does not let apps in" in told(sites.look, base + "/shut/") and "no pages" in told(sites.pages_of, base + "/none/"))
say("a manga that is found under another name counts", len(sites.search(base + "/", "second name")["manga"]) == 8); sites._ways.clear()
a = sites.look(base + "/b/"); say("names beside the covers, lists, the next page", [m["title"] for m in a["manga"]] == [f"The New {i}" for i in range(5)] and [l["name"] for l in a["lists"]] == ["Hot Manga"] and a["next"].endswith("/b/2.htm"), str(a["lists"]))
a = sites.look(base + "/b/manga/x1/"); say("chapters that are only called c001", [c["name"] for c in a["chapters"]] == ["Chapter 1", "Chapter 2", "Chapter 12"], str([c["name"] for c in a["chapters"]]))
u, _, places = sites.pages_of(base + "/b/manga/x1/c001/"); say("a chapter with a web page for every page", places and len(u) == 3 and len(sites.chapter(base + "/b/manga/x1/c001/")) == 3)
a = sites.search(base + "/b/", "thing"); say("a search that the website hides, and never the sign-in field", a["manga"][0]["title"] == "Some Thing" and not any("name=" in w and "/b/" in w for w in sites.look(base + "/b/")["ways"]))
# Word, web pages, FictionBook, fonts
def docx(**more):
    out = io.BytesIO(); z = zipfile.ZipFile(out, "w"); par = lambda w, s="": f'<w:p><w:pPr>{s}</w:pPr><w:r><w:t xml:space="preserve">{w}</w:t></w:r></w:p>'; head = '<w:pStyle w:val="Heading1"/>'
    z.writestr("word/document.xml", "<w:document><w:body>" + par("One", head) + par("Tom &amp; Ana ") + par("Two", head) + par("The end") + "</w:body></w:document>"); z.writestr("docProps/core.xml", "<x><dc:title>My Trip</dc:title><dc:creator>A. Writer</dc:creator></x>"); z.close(); return out.getvalue()
def inside(m): z = zipfile.ZipFile(io.BytesIO(m.data)); return [z.read(n).decode() for n in z.namelist() if n.startswith("c")]
m = fit.fit("trip.docx", docx()); c = inside(m); say("a Word file becomes a book with chapters", m.path == "/Books/My Trip.epub" and len(c) == 2 and "<h2>One</h2><p>Tom &amp; Ana</p>" in c[0] and "The end" in c[1])
m = fit.fit("a.html", "<html><head><meta charset=utf-8><title>A Page</title><style>p{}</style></head><body><script>bad()</script><h1>Start</h1><p>H\u00e9llo <b>you</b></p><p>1 &lt; 2</p></body></html>".encode()); c = "".join(inside(m)); say("a web page becomes a book, without its scripts", m.path == "/Books/A Page.epub" and "<p>H\u00e9llo you</p>" in c and "1 &lt; 2" in c and "bad()" not in c)
m = fit.fit("a.fb2", '<?xml version="1.0" encoding="windows-1251"?><FictionBook><description><title-info><author><first-name>\u0410\u043d\u043d\u0430</first-name><last-name>K</last-name></author><book-title>\u041a\u043d\u0438\u0433\u0430</book-title></title-info></description><body><section><title><p>I</p></title><p>\u0422\u0435\u043a\u0441\u0442</p></section></body></FictionBook>'.encode("cp1251")); c = "".join(inside(m)); say("a FictionBook in its own alphabet", m.title == "\u041a\u043d\u0438\u0433\u0430" and "<p>\u0422\u0435\u043a\u0441\u0442</p>" in c and "<h2>I</h2>" in c, m.path)
again = fit.fit("again.epub", m.data); say("those books open again", again.title == "\u041a\u043d\u0438\u0433\u0430"); say("a Word file without words, a broken one: a clear answer", refused("no words", "e.html", b"<p> </p>") and refused("damaged", "a.docx", b"junk"))
own = next(pathlib.Path(fit.__file__).parent.glob("app/**/*.ttf")).read_bytes(); m = fit.fit("x.ttf", own); say("a font goes where the reader looks for it, unchanged", m.data == own and m.path.startswith("/fonts/") and m.path.count("/") == 3 and m.path.endswith(".ttf") and greys(m.look), m.path); say("a broken font: a clear answer", refused("damaged", "x.otf", b"junk"))

# See-through covers, and where they go
def hole(full=False): im = Image.new("RGBA", (960, 1600), (0, 0, 0, 255)); im.paste((90, 90, 90, 255 if full else 0), (200, 200, 760, 1400)); o = io.BytesIO(); im.save(o, "PNG"); return o.getvalue()
m = fit.frame("My cover.png", hole()); im = Image.open(io.BytesIO(m.data)); a = np.asarray(im); say("a cover keeps its see-through parts, in the greys the reader wants", im.mode == "RGBA" and im.size == (480, 800) and a[400, 240, 3] == 0 and tuple(a[20, 20]) == (0, 0, 0, 255) and set(np.unique(a[..., :3])) <= {0, 85, 170, 255} and m.path == "/.sleep-overlay/My cover.png" and greys(m.look))
def solid():
    try: fit.frame("a.png", hole(True))
    except fit.CannotFit as e: return "no see-through" in str(e)
say("one without see-through parts: a clear answer", solid())
import courier, tempfile
class Card:
    def __init__(self): self.got = []
    def list(self, folder): return []
    def ask(self, what, **k): self.got.append((what, k))
def goes(path):
    card = Card(); real_put, courier.put = courier.put, lambda r, id, data, path: r.got.append(path); said, courier.say = courier.say, lambda *a, **k: None
    try:
        with tempfile.TemporaryDirectory() as d: f = pathlib.Path(d) / "x"; f.write_bytes(b"x"); courier.bring(card, {"id": "1", "file": str(f), "path": path, "sleep": True})
    finally: courier.put, courier.say = real_put, said
    return card.got
say("a sleeping screen goes to its place, a see-through one to another", goes("/wallpapers/a.bmp") == ["/wallpapers/a.bmp", "/sleep.bmp", ("set", {"values": {"sleepScreen": 2}})] and goes("/.sleep-overlay/a.png") == ["/.sleep-overlay/a.png", "/sleep-overlay.png", ("set", {"values": {"sleepScreen": 7}})])

# The book shop
import shop
A = "xmlns='http://www.w3.org/2005/Atom'"; ENTRY = lambda i, link: f"<entry><title>Book {i}</title><author><name>Writer {i}</name></author>{link}</entry>"; EPUB = "<link rel='http://opds-spec.org/acquisition/open-access' type='application/epub+zip' href='/files/{}.epub'/>"
P["/opds"] = f"<feed {A}><title>My Library</title><link rel='next' href='/opds?p=2'/><link rel='search' type='application/atom+xml' href='/opds/find?q={{searchTerms}}'/>" + ENTRY(1, EPUB.format(1) + "<link rel='http://opds-spec.org/image/thumbnail' href='/c/1.jpg'/>") + ENTRY(2, "<link type='application/atom+xml;profile=opds-catalog' href='/opds/shelf'/>") + ENTRY(3, "<link rel='http://opds-spec.org/acquisition/buy' type='application/epub+zip' href='/buy'/>") + "</feed>"
P["/opds/find?q=two%20words"] = f"<feed {A}><title>Found</title>{ENTRY(9, EPUB.format(9))}</feed>"
a = shop.look(base + "/opds"); say("a library lists its books and shelves, not what costs money", [b["title"] for b in a["books"]] == ["Book 1", "Book 2"] and a["books"][0]["epub"] == base + "/files/1.epub" and a["books"][0]["cover"] == base + "/c/1.jpg" and a["books"][0]["by"] == "Writer 1" and a["books"][1]["open"].endswith("/opds/shelf") and a["next"].endswith("/opds?p=2") and a["title"] == "My Library")
say("it can be searched", shop.look(base + "/opds", "two words")["books"][0]["title"] == "Book 9"); say("a page with nothing on it: a clear answer", "nothing on this page" in told(shop.look, base + "/none/"))
import pathlib as _p; sys.path.insert(0, str(_p.Path(fit.__file__).resolve().parent.parent / "source")); import book_site, webbooks
books = http.server.ThreadingHTTPServer(("127.0.0.1", 0), book_site.Site); threading.Thread(target=books.serve_forever, daemon=True).start(); bs = f"http://127.0.0.1:{books.server_port}"
a = shop.look(bs + "/"); t = [b["title"] for b in a["books"]]; say("an ordinary website lists its books", t[:4] == [n for _, n in book_site.NOVELS] and a["web"] and a["next"].endswith("page=2") and a["search"] and not a["chapters"], str(t))
say("its search is used", [b["title"] for b in shop.look(bs + "/", "salt")["books"]][:3] == ["Salt and Iron", "Salt and Iron, Book Two", "Salt and Iron, Book Three"]); say("a search without an answer says so", "Nothing was found" in told(shop.look, bs + "/", "zebra"))
a = shop.look(bs + "/novel/garden"); say("a book that is read online has its chapters and its writer", [c["name"] for c in a["chapters"]][:2] == ["Chapter 7: Day 7", "Chapter 8: Day 8"] and a["by"] == "Ada Rook" and a["title"] == "The Garden of Rain" and a["next"].endswith("page=2"), str(a["chapters"][:1]))
all_ = webbooks.chapters_of(a, shop.look); say("all pages of the list, from the first chapter on", [c["url"].rsplit("-", 1)[1] for c in all_] == [str(n) for n in range(1, 13)])
parts, early = webbooks.book(all_[:2]); w = parts[0][1]; say("only the words of a chapter come", w[0] == "# Chapter 1: Day 1" and len(w) == 15 and w[1].startswith("1.0 The rain") and "garden & its walls were dark" in w[1] and w[-2] == "It cost \u00a35 < \u201csix\u201d." and w[-1] == "End of 1." and not early, str([w[0], w[-2:]]))
m = fit.fit("g.epub", fit.epub("The Garden of Rain, 1-2", "Ada Rook", parts)); say("and become a book", m.path == "/Books/The Garden of Rain, 1-2.epub", m.path)
parts, early = webbooks.book(shop.look(bs + "/novel/salt")["chapters"]); say("where the website wants a sign-in the book ends, and says so", len(parts) == 2 and "sign in" in early, early)
a = shop.look(bs + "/files"); say("EPUB files on a page", [b["epub"].rsplit("/", 1)[1] for b in a["books"] if b["epub"]] == ["the_free_file.epub", "locked.epub", "page.epub"] and [b["title"] for b in a["books"]][:3] == ["the free file", "locked", "page"], str(a["books"][:3])); say("a page that is a story itself", shop.look(bs + "/story")["text"] and len(webbooks.words_of(sites.get(bs + "/story")[0].decode())) == 10)
say("a catalogue is still a catalogue", shop.look(bs + "/opds")["books"][0]["epub"].endswith("the_free_file.epub"))

# What the reader knows about reading
import hand
j = lambda *r: "\n".join(json.dumps(x) for x in r).encode()
w = hand.words(j({"headword": "wry", "definition": "<b>dry</b> &amp; clever", "title": "T"}, {"headword": "ebb"}, {"headword": "wry", "definition": "new"}) + b"\n{half"); say("words: newest first, each once, half lines left out", [x["word"] for x in w] == ["wry", "ebb"] and w[0]["means"] == "new")
h = hand.highlights("\ufeffT (A)\r\n- Highlight at 3\r\n\r\nFine words.\r\n==========\r\nT (A)\r\n- Bookmark\r\n\r\n\r\n==========\r\n".encode()); say("highlights, without the bookmarks", h == [{"text": "Fine words.", "book": "T (A)"}], str(h))
s = hand.sessions(j({"start": 1798329600, "tz": -300, "secs": 60, "title": "T", "path": "/Books/t.epub", "to": 5000}, {"start": 1798329600, "tz": 0, "secs": 30, "title": "T", "path": "/Books/t.epub", "to": 4000}, {"start": 1798329600, "secs": 999, "title": "M", "path": "/Manga/m/1.cbz"})); say("reading days in the reader's own time, manga never", s["days"] == {"2026-12-26": 60, "2026-12-27": 30} and s["books"] == [{"title": "T", "secs": 90, "to": 50}], str(s["days"]))
print("all good" if not bad else f"{bad} FAILED"); sys.exit(bool(bad))
