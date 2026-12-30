"""Tries Book sites in the second simulator with a made-up website. Runs in WSL after newsim.sh:
    python3 test_booksites.py     pictures go to source/test-pictures/book-*.png"""
import importlib.util, os, re, shutil, subprocess, sys, time, xml.dom.minidom, zipfile
HERE = "/mnt/c/Users/YOU/Xteink-Simulator/source"
spec = importlib.util.spec_from_file_location("t", HERE + "/test_1229b.py"); ARGS, sys.argv = sys.argv[1:], sys.argv[:1]; t = importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
sys.path.insert(0, HERE); import http.server, threading, book_site
CARD, PAGES = t.CARD, "/mnt/c/Users/YOU/AppData/Local/Temp/claude/s/783766132620/scratchpad/pages/new"
server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), book_site.Site); threading.Thread(target=server.serve_forever, daemon=True).start()
SITE = f"http://127.0.0.1:{server.server_port}"
log = lambda: subprocess.run(["python3", HERE + "/x4new", "log", "4000"], capture_output=True, text=True, errors="replace").stdout


def books(): return sorted(os.listdir(CARD + "/Books")) if os.path.isdir(CARD + "/Books") else []
def until(what, seconds=25):
    end = time.time() + seconds
    while time.time() < end:
        if what(): return True
        time.sleep(.2)
    return False
def tap(x, y, wait=1.6): t.sim("tap", x, y, 120); time.sleep(wait)
def seen(name): t.picture("book-" + name)
def back(wait=1.4): t.x4.Reader().ask("key", key="back"); time.sleep(wait)


screen = lambda: ([l for l in log().split("\n") if "SCREEN:" in l] or [""])[-1]


def inside(name):
    z = zipfile.ZipFile(f"{CARD}/Books/{name}"); assert z.testzip() is None and z.infolist()[0].filename == "mimetype"
    for n in z.namelist():
        if n.endswith(("xml", "xhtml", "opf", "ncx")): xml.dom.minidom.parseString(z.read(n))
    return z
t.card(); t.sim("stop"); before = books()
shutil.rmtree(CARD + "/.crosspoint/apps", ignore_errors=True); shutil.copytree(PAGES, CARD + "/.crosspoint/apps", ignore=shutil.ignore_patterns("*.png"))
with open(CARD + "/.crosspoint/apps/chosen.txt", "w") as f: f.write("3")
with open(CARD + "/.crosspoint/booksites-pc.txt", "w") as f: f.write(f"{SITE}/\tMade-up Novels\n{SITE}/files\tFree files\n{SITE}/story\tA story\n{SITE}/opds\tCatalogue\n{SITE}/empty\tNothing there\n")
for n in ("/.crosspoint/booksites.txt",):
    if os.path.exists(CARD + n): os.remove(CARD + n)
print(t.sim("start")); time.sleep(4)
PART = (ARGS or ["book"])[0]
if PART == "book":
    r = t.x4.Reader(); r.ask("open", what="apps"); time.sleep(3); seen("1-apps")
    tap(186, 370, 3); seen("2-sites")
    t.check("the icon opens Book sites", "Entering activity: BookSites" in log())


    tap(200, 155, 3); print(screen()); seen("3-front")
    t.check("the website lists its books", "The Garden of Rain | Salt and Iron | The Lamp Lighter | A Road Going North | More books" in screen())
    tap(200, 457, 3); t.check("more books are added", "Under the Grey Sea" in screen(), screen()[-160:])
    tap(200, 209, 3); print(screen()); seen("4-book")
    t.check("a book shows its chapters in order", "Get the whole book" in screen() and "Chapter 7: Day 7 | Chapter 8: Day 8" in screen())
    tap(200, 280, 2.5); print(screen()); seen("5-from")
    back()
    tap(200, 220, 3.5); seen("6-getting"); print(screen())
    t.check("the whole book is made", until(lambda: "It is in your library" in screen(), 40), screen()); time.sleep(1); seen("7-done")


    print(books())
    z = inside("The Garden of Rain, 1-12.epub"); one = z.read("c0.xhtml").decode()
    t.check("it is a sound EPUB of 12 chapters", len([n for n in z.namelist() if n.startswith("c")]) == 12 and "<dc:creator>Ada Rook<" in z.read("book.opf").decode())
    t.check("with the chapter's words only", one.count("<p>") == 14 and "<h2>Chapter 1: Day 1</h2>" in one and "garden &amp; its walls were <i>dark</i>" in one and "cost \u00a35 &lt; \u201csix\u201d" in one and "First!" not in one and "Read our" not in one, one[-260:])
    tap(245, 410, 6); t.check("Read it now opens it", "Entering activity: EpubReader" in log(), screen()[:200]); time.sleep(5); seen("8-reading")
if PART == "files":
    r = t.x4.Reader(); r.ask("open", what="apps"); time.sleep(3); tap(186, 370, 2.5)
    Y = lambda i: 155 + 77 * i  # rows with a second line
    tap(200, Y(1), 3); print(screen()); seen("9-files")
    t.check("a page with files shows them", "the free file | Download EPUB | locked | For members, EPUB | page | Another page EPUB" in screen())
    F = lambda i: 220 + 77 * i; tap(200, F(0), 3)
    t.check("the file comes", until(lambda: "It is in your library" in screen()), screen()[-200:]); seen("10-file")
    t.check("and is the whole book", any(zipfile.ZipFile(f"{CARD}/Books/{n}").read("a.xhtml").count(b"came as a file") == 200 for n in books() if "a.xhtml" in zipfile.ZipFile(f"{CARD}/Books/{n}").namelist()), str(books()))
    back(); print(screen()); tap(200, F(0), 3); t.check("a second time it asks", "Get it again" in screen(), screen()[-200:]); back()
    tap(200, F(1), 4); t.check("a file for members only: a clear answer", "signed in there" in screen(), screen()[-200:]); seen("11-members"); back()
    tap(200, F(2), 5); print(screen()); t.check("a page in place of the file is opened", "EPUB, really" in screen() or "| Please wait" in screen(), screen()[-200:])
    back(); back(); print(screen()); t.check("Back leads out to the websites", "Book sites | Made-up Novels" in screen(), screen()[:160])
    tap(200, Y(2), 3); print(screen()); t.check("a story can be saved", "Save this page as a book" in screen())
    tap(200, 209, 4); ok = until(lambda: "It is in your library" in screen()); t.check("and becomes a book", ok and "A Short Story.epub" in books(), str(books())); back(); back()
    tap(200, Y(3), 5); print(screen()); t.check("a catalogue opens", "The Free File" in screen(), screen()[:200]); seen("12-catalogue"); back(2.5); t.check("and leads back", "Book sites | Made-up Novels" in screen(), screen()[:200])
    tap(200, Y(4), 3); t.check("a page without anything says so", "nothing on this page" in screen(), screen()); seen("13-nothing"); back()
if PART == "rest":
    r = t.x4.Reader(); r.ask("open", what="apps"); time.sleep(3); tap(186, 370, 2.5); tap(200, 155, 3)
    tap(200, 271, 3); print(screen()); tap(200, 220, 3); t.check("a book that ends at a sign-in is kept as far as it goes", until(lambda: "ends early" in screen()), screen()[-260:]); seen("14-early")
    z = inside("Salt and Iron, 1-2.epub"); t.check("with its two chapters", "c1.xhtml" in z.namelist() and "c2.xhtml" not in z.namelist()); back(); back()
    tap(200, 209, 3); tap(200, 280, 2); n = len(books()); back(); tap(200, 220, 1.2); back(); time.sleep(3); t.check("Back stops a download", len(books()) == n and "Get the whole book" in screen(), screen()[:120])
    tap(200, 280, 2); tap(245, 363, 4); t.check("one chapter alone", until(lambda: "The Garden of Rain, 7.epub" in books()), str(books())); back(); back()
    tap(200, 147, 3); print(screen()); seen("15-keyboard")
    for x, y in ((101, 632), (56, 632), (424, 632), (216, 570)): tap(x, y, .7)  # s a l t
    tap(400, 756, 4); print(screen()); t.check("the search of the website is used", "Salt and Iron, Book Two" in screen(), screen()[:200]); seen("16-found"); back(); print(screen()); t.check("Back leads to the page before", "The Garden of Rain" in screen(), screen()[:160])
if PART == "real":
    with open(CARD + "/.crosspoint/booksites.txt", "w") as f: f.write("https://www.gutenberg.org/ebooks/2701\tGutenberg\nhttps://en.wikisource.org/wiki/The_Time_Machine_(Heinemann_text)\tWikisource\n")
    with open(CARD + "/.crosspoint/booksites-pc.txt", "w") as f: f.write("")
    r = t.x4.Reader(); r.ask("open", what="apps"); time.sleep(3); tap(186, 370, 2.5); tap(200, 155, 6); print(screen()); seen("17-gutenberg")
    n = books(); tap(200, 220, 3); t.check("a real book comes from Gutenberg", until(lambda: "It is in your library" in screen(), 40), screen()[-200:]); print(set(books()) - set(n)); back(); back()
    tap(200, 232, 6); print(screen()[:300]); seen("18-wikisource"); tap(200, 235, 4); t.check("a real book is made of its chapters", until(lambda: "It is in your library" in screen(), 45), screen()[-300:]); print(books())
print("ALL GOOD" if not t.bad else f"WRONG: {t.bad}")
