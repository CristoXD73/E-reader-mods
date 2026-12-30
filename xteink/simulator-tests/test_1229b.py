"""Tries the second update of 2026-12-29 in the second simulator. Runs in WSL:
    python3 test_1229b.py card|pages|link|nap      one part; the simulator is started and stopped here
"""
import hashlib, importlib.machinery, importlib.util, json, os, shutil, subprocess, sys, time, zipfile

CARD = "/root/x4-newsim/sdcard"
HERE = "/mnt/c/Users/YOU/Xteink-Simulator"
OUT = HERE + "/source/test-pictures"
IMAGES = HERE + "/new-software-opt"
SIM = ["python3", HERE + "/source/x4new"]
os.makedirs(OUT, exist_ok=True)
sys.dont_write_bytecode = True
os.environ["X4_HOST"] = "127.0.0.1"
X4 = "/mnt/c/Users/YOU/Desktop/E-reader-mods/xteink/bin/x4"
sys.path.insert(0, os.path.dirname(X4))
loader = importlib.machinery.SourceFileLoader("x4", X4)
x4 = importlib.util.module_from_spec(importlib.util.spec_from_loader("x4", loader))
loader.exec_module(x4)
x4.KEY = "/root/x4-newsim/link/link.key"
small = x4.x4small
bad = []


def check(what, good, more=""):
    print(("ok    " if good else "WRONG ") + what, more, flush=True)
    if not good:
        bad.append(what)


def sim(*args, env=None):
    done = subprocess.run([*SIM, *map(str, args)], capture_output=True, text=True, env=dict(os.environ, **(env or {})))
    return (done.stdout + done.stderr).strip()


def path(name):
    return CARD + name


def sha(data):
    return hashlib.sha256(data).hexdigest()


def card():
    """A shelf like the owner's: one book half read, one finished, one with a wrong author."""
    book = path("/books/Jumper.epub")
    with zipfile.ZipFile(book, "w") as z:
        z.writestr("mimetype", "application/epub+zip")
        z.writestr("META-INF/container.xml", '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="c.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
        z.writestr("c.opf", '<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="i"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>Jumper</dc:title><dc:creator>Stephen Jay Gould</dc:creator><dc:language>en</dc:language><dc:identifier id="i">t</dc:identifier></metadata><manifest><item id="a" href="a.xhtml" media-type="application/xhtml+xml"/></manifest><spine><itemref idref="a"/></spine></package>')
        z.writestr("a.xhtml", '<html xmlns="http://www.w3.org/1999/xhtml"><head><title>1</title></head><body>' + "<p>Only words to turn pages with, over and over again.</p>" * 400 + "</body></html>")
    names = [("A Short Stay in Hell", "Steven L. Peck"), ("Jumper", "Stephen Jay Gould"), ("1984", "George Orwell"),
             ("A Happy Ending", "Claude"), ("Between Two Fires", "Christopher Buehlman")]
    with open(path("/.crosspoint/recent.json"), "w") as f:
        json.dump({"books": [{"path": f"/books/{t}.epub", "title": t, "author": a, "coverBmpPath": ""} for t, a in names]}, f)
    now, lines = int(time.time()), []
    for days, title, seconds, begin, end in ((9, "Between Two Fires", 21000, 0, 5200), (6, "Between Two Fires", 17000, 5200, 10000),
                                             (3, "A Short Stay in Hell", 1500, 0, 1800), (1, "A Short Stay in Hell", 1700, 1800, 4000)):
        lines.append(json.dumps(dict(doc="0" * 32, start=now - days * 86400, secs=seconds, tz=0, **{"from": begin}, to=end,
                                     title=title, path=f"/books/{title}.epub", clk=1)))
    with open(path("/.crosspoint/reading_sessions.jsonl"), "w") as f:
        f.write("\n".join(lines) + "\n")
    if os.path.exists(path("/.crosspoint/authors.json")):
        os.remove(path("/.crosspoint/authors.json"))


def shelf():
    return [b["path"].split("/")[-1] for b in json.load(open(path("/.crosspoint/recent.json")))["books"]]


def picture(name):
    print(sim("screenshot", "--device", f"{OUT}/{name}.png"), flush=True)


def pages():
    card()
    sim("stop")
    print(sim("start"))
    time.sleep(4)
    # Opened and turned once, so that it has a place.
    r = x4.Reader()
    r.ask("open", what="/books/A Short Stay in Hell.epub")
    time.sleep(6)
    for _ in range(3):
        r.ask("key", key="next")
        time.sleep(1.2)
    r.ask("open", what="home")
    time.sleep(6)
    picture("2-shelf")
    sim("tap", 286, 65, 120)
    time.sleep(3)
    picture("3-finished")
    r.ask("open", what="home")
    time.sleep(2)
    sim("tap", 48, 65, 120)
    time.sleep(25)  # the authors are looked up one every ten seconds
    picture("1-desk")
    print(sim("status"))
    r.close()
    if os.path.exists(path("/.crosspoint/authors.json")):
        print(open(path("/.crosspoint/authors.json")).read())


def link():
    sim("start")
    time.sleep(2)
    shutil.copy(IMAGES + "/x4pro-step.bin", path("/running.bin"))
    old, new = open(IMAGES + "/x4pro-step.bin", "rb").read(), open(IMAGES + "/x4pro-covers.bin", "rb").read()
    r = x4.Reader()
    status = r.ask("status")
    check("status names the running version", status.get("image") == small.image_name(old))
    r.put_update(new, [IMAGES])
    check("update made out of the changes", sha(open(path("/update.bin"), "rb").read()) == sha(new))
    os.remove(path("/update.bin"))

    # Changes to another version than the one that runs, and a broken file: refused, and nothing is left behind.
    keep = os.urandom(5000)
    open(path("/keep.txt"), "wb").write(keep)
    for what, packed, patch in (("wrong version", small.patch(new, old), True), ("broken", small.deflate(b"a" * 90000)[:-9], False),
                                ("too long", small.deflate(b"a" * 200000), False), ("no packed file", os.urandom(3000), False)):
        try:
            r.connect().ask("put", path="/keep.txt", size=90000, sha256=sha(b"a" * 90000), packed=len(packed), patch=patch)
            for at in range(0, len(packed), x4.CHUNK):
                r.link.send(b"D", packed[at:at + x4.CHUNK])
            r.link.answer()
            check(f"{what} refused", False)
        except x4.X4Error as e:
            check(f"{what} refused", True, str(e))
        r.close()
        time.sleep(0.5)
    left = [n for n in os.listdir(CARD) if n.startswith("keep.txt")]
    check("the old file is untouched, nothing is left", open(path("/keep.txt"), "rb").read() == keep and left == ["keep.txt"], str(left))
    os.remove(path("/keep.txt"))
    os.remove(path("/running.bin"))

    r = x4.Reader()
    for name, data in (("plain, small", b"hello"), ("packed text", b"some words that repeat " * 40000), ("random", os.urandom(300000)), ("empty", b"")):
        r.put(data, "/try.txt")
        check(name + " arrives", open(path("/try.txt"), "rb").read() == data)
    r.ask("remove", path="/try.txt")

    # A book that is sent again keeps its page.
    import glob
    place = max(glob.glob(path("/.crosspoint/epub_*_393593_*/progress.bin")), key=os.path.getmtime)
    before = open(place, "rb").read()
    r.ask("open", what="home")
    time.sleep(2)
    r.put(open(path("/books/A Short Stay in Hell.epub"), "rb").read(), "/books/A Short Stay in Hell.epub")
    places = glob.glob(path("/.crosspoint/epub_*_393593_*/progress.bin"))
    check("a book sent again keeps its page", any(open(p, "rb").read() == before for p in places), before.hex())

    control = "/root/x4-sim/sdcard/books/The Art and Making of Control.xtc"
    with open(control, "rb") as f:
        data = f.read(40 << 20)  # enough to see it
    begun = time.time()
    r.put(data, "/try.xtcpart")
    check("40 MB of the picture book", r.hash("/try.xtcpart") == sha(data), f"{time.time() - begun:.0f} s")
    r.ask("remove", path="/try.xtcpart")
    r.close()


def nap():
    """The accident of 2026-12-29: a book is sent to the sleeping reader."""
    sim("stop")
    card()
    before = shelf()
    print(sim("start", env={"CROSSPOINT_SIM_NAPS": "1", "CROSSPOINT_SIM_TIMER_WAKE": "1"}))
    end, r = time.time() + 30, None
    while time.time() < end:
        try:
            r = x4.Reader()
            print(r.connect().ask("status"))
            break
        except x4.X4Error as e:
            r = None
            time.sleep(0.3)
    check("the sleeping reader answers", r is not None)
    if not r:
        return
    data = open(path("/books/Jumper.epub"), "rb").read()
    r.put(data, "/books/Sent asleep.epub")
    state = r.ask("status")["state"]
    r.close()
    after = shelf()
    check("it was asleep", state == "nap", state)
    check("the shelf is still whole", set(before) <= set(after) and "Sent asleep.epub" in after, str(after))
    os.remove(path("/books/Sent asleep.epub"))


for part in sys.argv[1:]:
    print("---", part, flush=True)
    globals()[part]()
sim("stop")
print("ALL GOOD" if not bad else "WRONG: " + "; ".join(bad))
