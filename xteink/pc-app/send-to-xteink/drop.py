"""Send to Xteink, the app. Listens on this PC only: http://127.0.0.1:8767
drop.py [port] [demo]   demo: a pretend reader; nothing is really sent

Files come in, are made to fit (fit.py), wait for a tap, and go to the reader (courier.py). Manga come from websites
that the user adds (sites.py). Everything that waits is kept in the folder box, so nothing is lost when the PC restarts."""
import concurrent.futures, hashlib, http.server, importlib, io, json, mimetypes, pathlib, re, secrets, shutil, subprocess, sys, threading, time, urllib.parse


class Later:
    """A module that is loaded at its first use: the picture libraries take about a second, and the page does not need them."""
    def __init__(self, name): self._name = name
    def __getattr__(self, what): return getattr(importlib.import_module(self._name), what)


fit, sites, Image, shop, hand, webbooks, library = Later("fit"), Later("sites"), Later("PIL.Image"), Later("shop"), Later("hand"), Later("webbooks"), Later("library")
import card
here = pathlib.Path(__file__).resolve().parent; APP = here / "app"; DEMO = "demo" in sys.argv; BOX = here / ("box-demo" if DEMO else "box"); SHELF = BOX / "manga.json"
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8767; LARGEST = 400 << 20
for a, b in ((".mjs", "text/javascript"), (".webmanifest", "application/manifest+json"), (".js", "text/javascript"), (".css", "text/css"), (".ttf", "font/ttf")): mimetypes.add_type(b, a)
lock = threading.RLock(); items = {}; reader = {"step": "", "battery": None, "why": ""}; run = {"process": None, "stop": False}
fitters, getter = concurrent.futures.ThreadPoolExecutor(2), concurrent.futures.ThreadPoolExecutor(1)
SHOWN = ("id", "title", "name", "kind", "state", "note", "why", "how", "ways", "size", "made", "done", "of", "sleep", "path", "look", "tint", "url", "keep", "there")
CLOTH = ((.09, 150), (.13, 78), (.08, 12), (.09, 245), (.07, 185), (.1, 300))  # for what has no colour of its own; always the same one for the same name


def folder(id): return BOX / id
def keep(item):
    with lock:
        if item["id"] in items: folder(item["id"]).mkdir(parents=True, exist_ok=True); new = folder(item["id"]) / "item.new"; new.write_text(json.dumps(item), encoding="utf-8"); new.replace(folder(item["id"]) / "item.json")


def rest(item): return "kept" if item.get("keep") else "ready"  # a download stays here, also after it was sent


def begin():
    BOX.mkdir(exist_ok=True)
    for f in sorted(BOX.glob("*/item.json"), key=lambda f: f.stat().st_ctime):
        try: item = json.loads(f.read_text(encoding="utf-8"))
        except ValueError: continue
        items[item["id"]] = item
        if item["state"] in ("sending", "checking", "queued"): item["state"] = rest(item)  # the user taps Send again
        elif item["state"] == "fitting": fitters.submit(make, item)
        elif item["state"] == "getting": getter.submit(collect, item)


def new(name, kind, state, **more):
    item = {"id": secrets.token_hex(6), "name": name, "title": fit.stem(name), "kind": kind, "state": state, "note": "", "why": "", "how": "", "ways": [], "size": 0, "made": 0, "done": 0, "of": 0, "sleep": False, "path": "", "look": 0, "added": time.time(), **more}
    with lock: items[item["id"]] = item
    folder(item["id"]).mkdir(parents=True); return item


def finish(item, made):
    at = folder(item["id"])
    with lock:
        if item["id"] not in items: return
        (at / "fitted").write_bytes(made.data); made.look.save(at / "look.png", optimize=True)
        item.update(state=rest(item), title=made.title, note=made.note, how=made.how, ways=list(made.ways), made=len(made.data), path=made.path, look=item["look"] + 1, why="", tint=made.tint or CLOTH[sum(item["title"].split(",")[0].encode()) % len(CLOTH)])
    keep(item)
    if item.pop("auto", False): send([item["id"]])


def fail(item, e):
    item.update(state="failed", why=str(e) if isinstance(e, fit.CannotFit) else "Something in this file could not be read."); keep(item)
    if not isinstance(e, fit.CannotFit): print("FAILED", item["kind"], type(e).__name__, str(e)[:200], file=sys.stderr or io.StringIO())


def make(item):
    try: data = (folder(item["id"]) / "original").read_bytes(); finish(item, fit.frame(item["name"], data) if item["kind"] == "frame" else fit.fit(item["name"], data, item["how"]))
    except Exception as e: fail(item, e)


def collect(item):
    """A chapter from a website; a book or a font from its shop."""
    try:
        def done(n, of):
            if item["id"] not in items: raise InterruptedError
            item.update(done=n, of=of)
        if item.get("read"): return read(item, done)
        if item["kind"] != "manga":
            url = item["url"] if item["kind"] == "font" or item.get("direct") else shop.epub_of(item["url"])
            if not url: raise fit.CannotFit("There is no EPUB of this book.")
            data, at = sites.get(url, most=200 << 20); webbooks.person(at); item["size"] = len(data)
            if data.lstrip()[:1] == b"<": raise fit.CannotFit("The website sent a page instead of the book. It may want you to sign in there.")
            return finish(item, fit.fit(item["name"], data)) if item["id"] in items else None
        pages = sites.chapter(item["url"], done); finish(item, fit.comic_of(item["title"], pages, item["path"]))
    except InterruptedError: pass
    except Exception as e: fail(item, e)


def read(item, done):
    """A book that a website shows chapter by chapter, or as one page."""
    r = item["read"]; page = shop.look(item["url"])
    if page.get("chapters"):
        all_ = webbooks.chapters_of(page, shop.look, lambda: done(0, 0)); at = [c["url"] for c in all_]
        first = at.index(r["first"]) if r["first"] in at else 0; last = at.index(r["last"]) if r["last"] in at else len(at) - 1; first, last = sorted((first, last)); all_ = all_[first:last + 1]
    else: all_ = [{"url": item["url"], "name": r["title"]}]
    parts, early = webbooks.book(all_, done, item["url"]); n = [sites.chapter_of({"url": c["url"], "text": c["name"]}) for c in (all_[0], all_[len(parts) - 1])]
    name = r["title"] + ("" if n[0] is None or not page.get("chapters") else f", {n[0]:g}" if len(parts) == 1 else f", {n[0]:g}-{n[1]:g}")
    made = fit.fit(fit.file_name(name) + ".epub", fit.epub(name, r["by"], parts)); made.note = early or made.note; finish(item, made)


# --- To the reader -------------------------------------------------------------------------------------------------------

def send(ids=None):
    """Everything that is ready goes, or only these. One trip at a time; what comes later goes with the next."""
    with lock:
        for i in items.values():
            if i["id"] in ids and i["state"] in ("ready", "kept") if ids is not None else i["state"] == "ready": i.update(state="queued", done=0, of=i["made"], why="")
        if reader["step"] in ("waiting", "found") or not (any(i["state"] == "queued" for i in items.values()) or untold() or bare()): return
        reader.update(step="waiting", why=""); run["stop"] = False
    if not DEMO: hand.close()
    threading.Thread(target=pretend if DEMO else travel, daemon=True).start()


def heard(s):
    with lock:
        if s.get("id") == "sites":
            if s["step"] == "sent": now = shelf(); now["told"] = s["told"]; save(now)
            return
        if s.get("id") == "booksites":
            if s["step"] == "sent": now = shelf(); now["told_books"] = s["told_books"]; save(now)
            return
        if str(s.get("id")).startswith("cover "):
            if s["step"] == "sent":
                now = shelf()
                for m in now["manga"]: m["covered"] = m.get("covered") or m["url"] == s["id"][6:]
                save(now)
            return
        item = items.get(s.get("id")); step = s["step"]
        if step in ("waiting", "found"): reader.update(step=step, battery=s.get("battery", reader["battery"]))
        elif step == "lost": reader.update(why=s["why"])
        elif item and step == "sending": item.update(state="sending", done=s["done"], of=s["size"])
        elif item and step in ("checking", "again"): item.update(state="checking" if step == "checking" else "queued")
        elif item and step == "sent":
            if item.get("keep"): item.update(state="kept", there=True); return keep(item)
            item.update(state="sent", path=s["path"], done=item["made"], sent=time.time(), note="It was already there" if s.get("same") else item["note"]); keep(item)
            for f in ("original", "fitted"): (folder(item["id"]) / f).unlink(missing_ok=True)
        elif item and step == "failed": item.update(state=rest(item), why=s["why"]); keep(item)


def travel():
    tried = set()
    while True:
        for m in bare():
            if m["url"] not in tried: draw(m)
        with lock: jobs = [{"id": i["id"], "file": str(folder(i["id"]) / "fitted"), "path": i["path"], "sleep": i["sleep"]} for i in items.values() if i["state"] == "queued"]; words, books = links(), booklinks()
        if untold_books(): (BOX / "booksites.txt").write_text(books, encoding="utf-8", newline="\n"); jobs.insert(0, {"id": "booksites", "file": str(BOX / "booksites.txt"), "path": "/.crosspoint/booksites-pc.txt", "over": True})
        if untold_manga(): (BOX / "sites.txt").write_text(words, encoding="utf-8", newline="\n"); jobs.insert(0, {"id": "sites", "file": str(BOX / "sites.txt"), "path": "/Manga/.data/sites-pc.txt", "over": True})
        for m in bare():
            if m["url"] not in tried and cloth(m).exists(): jobs.append({"id": "cover " + m["url"], "file": str(cloth(m)), "path": place(m) + "/cover.jpg", "over": True, "remove": f"/Manga/.data/{mark(place(m))}.cover"})
            tried.add(m["url"])
        if not jobs or run["stop"]: break
        p = run["process"] = subprocess.Popen([sys.executable.replace("pythonw.exe", "python.exe"), "-u", str(here / "courier.py")], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, creationflags=subprocess.CREATE_NO_WINDOW)
        p.stdin.write(json.dumps(jobs) + "\n"); p.stdin.flush()
        for line in p.stdout:
            if line.startswith("STEP "): heard({**json.loads(line[5:]), "told": words, "told_books": books})
        if p.wait(): break
    end()


def end():
    with lock:
        for i in items.values():
            if i["state"] in ("queued", "sending", "checking"): i.update(state=rest(i), done=0)
        reader["step"] = ""; run["process"] = None
        if untold() and not run["stop"]: again = threading.Timer(90, send, [[]]); again.daemon = True; again.start()  # the websites go on trying by themselves


def pretend():
    def wait(s):
        until = time.time() + s
        while time.time() < until and not run["stop"]: time.sleep(.05)
        return not run["stop"]
    if wait(4): heard({"step": "found", "battery": 94}); wait(.6); heard({"step": "sent", "id": "sites", "told": links()}); heard({"step": "sent", "id": "booksites", "told_books": booklinks()}); [heard({"step": "sent", "id": "cover " + m["url"]}) for m in bare()]
    while not run["stop"] and (i := next((i for i in items.values() if i["state"] == "queued"), None)):
        for k in range(1, 26):
            if not wait(.13): break
            heard({"step": "sending", "id": i["id"], "done": i["made"] * k // 25, "size": i["made"]})
        else: heard({"step": "checking", "id": i["id"]}); wait(.5); heard({"step": "sent", "id": i["id"], "path": i["path"]})
    end()


def halt():
    run["stop"] = True; p = run["process"]
    if p and p.poll() is None:
        try: p.stdin.write("stop\n"); p.stdin.flush()
        except OSError: pass


# --- Manga -------------------------------------------------------------------------------------------------------------------

def shelf():
    try: return json.loads(SHELF.read_text(encoding="utf-8"))
    except (OSError, ValueError): return {"sites": [], "manga": []}
def save(s): new = SHELF.with_suffix(".new"); new.write_text(json.dumps(s), encoding="utf-8"); new.replace(SHELF)


def links():
    """What the Xteink needs to open the websites itself: one a line, address, tab, name; a manga for its library has another tab and "manga"."""
    s = shelf(); return "".join(x["url"] + "\t" + re.sub(r"\s+", " ", x.get("name") or x.get("title", "")) + ("" if "name" in x else "\tmanga") + "\n" for x in s["sites"] + s["manga"])
def place(m): return "/Manga/" + fit.file_name(m["title"])
def cloth(m): return BOX / "covers" / (hashlib.sha256(m["url"].encode()).hexdigest()[:16] + ".jpg")
def bare():
    """Manga with chapters on the Xteink, or on the way, whose cover is not there yet."""
    sent = {i["path"].rsplit("/", 1)[0] for i in items.values() if i["kind"] == "manga" and (i["state"] in ("sent", "queued", "sending", "checking") or i.get("there"))}
    return [m for m in shelf()["manga"] if m.get("got") and not m.get("covered") and place(m) in sent]


def draw(m):
    """The cover from the website, or the Xteink takes the first page for it."""
    if cloth(m).exists(): return
    try:
        im = Image.open(io.BytesIO(sites.get(sites.look(m["url"])["cover"], m["url"], 12 << 20)[0])).convert("RGB"); im.thumbnail((600, 900)); cloth(m).parent.mkdir(exist_ok=True); im.save(cloth(m), "JPEG", quality=88)
    except Exception as e: print("NO COVER", type(e).__name__, str(e)[:120], file=sys.stderr or io.StringIO())


def mark(path):
    """The name the Xteink gives to what it keeps about a manga."""
    h = 14695981039346656037
    for b in path.encode(): h = (h ^ b) * 1099511628211 % (1 << 64)
    return f"{h:016x}"
def booklinks():
    """The websites with books that the user added, for Book sites on the Xteink."""
    return "".join(x["url"] + "\t" + re.sub(r"\s+", " ", x["name"]) + "\n" for x in shelf().get("shops", []))
def untold_manga(): return links() != shelf().get("told", "")
def untold_books(): return booklinks() != shelf().get("told_books", "")
def untold(): return untold_manga() or untold_books()


def address(s):
    s = (s or "").strip(); s = s if re.match(r"https?://", s, re.I) else "https://" + s
    if not re.match(r"https?://[^/\s]+\.[^/\s]+", s, re.I): raise fit.CannotFit("Type the address of a website, like example.com.")
    return s


def visit(url, what=""):
    page = sites.search(url, what) if what else sites.look(url)
    with lock: got = {u for m in shelf()["manga"] for u in m["got"]}
    for c in page["chapters"]: c["got"] = c["url"] in got
    return page


def add_site(url):
    """A page that lists manga is kept as a website, the page of one manga as a manga."""
    page = visit(address(url)); own = {"url": page["url"], "title": fit.file_name(page["title"]), "cover": page["cover"], "got": []} if page["chapters"] else {"url": page["url"], "name": page["site"].removeprefix("www.")}
    with lock:
        s = shelf(); kept = s["manga" if page["chapters"] else "sites"]
        if not any(x["url"] == own["url"] for x in kept): kept.append(own); save(s)
    send([]); return page


def order(a):
    """Chapters to download: to be kept here, or to go on to the reader as soon as they are here."""
    stay = a.get("to") != "reader"
    title = fit.file_name(str(a["title"])); chapters = a["chapters"][:200]
    for c in chapters:
        if not re.match(r"https?://", c["url"]): raise fit.CannotFit("That is not a chapter.")
    with lock:
        s = shelf(); m = next((m for m in s["manga"] if m["url"] == a["url"]), None)
        if not m: m = {"url": a["url"], "title": title, "cover": str(a.get("cover", "")), "got": []}; s["manga"].append(m)
        m["got"] = list(dict.fromkeys(m["got"] + [c["url"] for c in chapters])); save(s)
    for c in chapters:
        part = fit.file_name(str(c["name"])); item = new(part, "manga", "getting", title=f"{title}, {part}", url=c["url"], path=f"/Manga/{title}/{part}.cbz", keep=stay, auto=not stay); keep(item); getter.submit(collect, item)


# --- The reader itself, live ------------------------------------------------------------------------------------------------

def busy(): return any(i["state"] in ("queued", "sending", "checking") for i in items.values())
def live(does):
    """One thing with the reader. While files are on their way it is left alone."""
    if busy(): raise fit.CannotFit("Files are on their way to your Xteink. Try again when they are there.")
    try: return does()
    except (OSError, hand.X4Error) as e: raise fit.CannotFit("Your Xteink does not answer." if "does not answer" in str(e) else str(e).replace("The reader says: ", "The Xteink said: ")[:160])
def state(ring):
    if DEMO: time.sleep(1.5 if ring else .2); return {"there": ring, "asleep": False, "battery": 88 if ring else None, "screen": "Home"}
    if busy(): return {"there": True, "busy": True, "battery": reader["battery"]}
    try: return live(lambda: hand.state(ring))
    except fit.CannotFit as e: return {"there": False, "why": str(e)}
def screen():
    if DEMO: out = io.BytesIO(); fit.words("Demo").save(out, "PNG"); return out.getvalue()
    png = live(hand.screen); (BOX / "screen.png").write_bytes(png); return png
def mine(fresh):
    """Words, highlights and reading days. Kept here, so that they are there when the reader is not."""
    kept = BOX / "mine.json"
    if fresh and not DEMO: new = live(hand.mine); kept.write_text(json.dumps(new), encoding="utf-8")
    try: return json.loads(kept.read_text(encoding="utf-8"))
    except (OSError, ValueError): return {"words": [], "highlights": [], "reading": {"days": {}, "books": []}, "at": 0}
def shops():
    s = shelf().get("shops", []); return [{"name": "Project Gutenberg", "url": shop.FIRST, "first": True}, {"name": "Library card", "url": "/library.html", "first": True, "page": "libbyapp.com"}] + s  # a page opens by itself; it is not for Book sites on the Xteink
def fetch(name, kind, url, **more): item = new(name, kind, "getting", url=url, **more); keep(item); getter.submit(collect, item)

my_card = card.Card(BOX / "card.bin")


class App(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def known(self):
        host = (self.headers.get("Host") or "").split(":")[0]; return host in ("127.0.0.1", "localhost") or host.endswith(".ts.net")  # .ts.net: the private connection to the phone
    def at_home(self): return (self.headers.get("Host") or "").split(":")[0] in ("127.0.0.1", "localhost")  # the library card stays on this PC
    def do_GET(self):
        if not self.known(): return self.reply(403)
        path, _, query = self.path.partition("?"); q = dict(urllib.parse.parse_qsl(query))
        try:
            if path == "/items": return self.everything()
            if path == "/look" and q.get("id") in items: return self.reply(200, (folder(q["id"]) / "look.png").read_bytes(), "image/png", "private, max-age=86400")
            if path == "/shelf": return self.json(shelf())
            if path == "/state": return self.json(state(False))
            if path == "/screen": return self.reply(200, screen(), "image/png")
            if path == "/lastscreen": return self.reply(200, (BOX / "screen.png").read_bytes(), "image/png")
            if path == "/mine": return self.json(mine(False))
            if path == "/shops": return self.json({"shops": shops()})
            if path == "/library": return self.json(library.state())
            if path == "/card": return self.json(my_card.state()) if self.at_home() else self.reply(403)
            if path == "/fonts": return self.json({"fonts": [{"name": n, "about": f[3], "styles": len(f[2])} for n, f in shop.FONTS.items()]})
            if path == "/face" and q.get("name") in shop.FONTS:
                file, url = shop.font_files(q["name"])[0]; at = BOX / "faces" / file
                if not at.exists(): raw = sites.get(url, most=4 << 20)[0]; at.parent.mkdir(exist_ok=True); at.write_bytes(raw)
                return self.reply(200, at.read_bytes(), "font/ttf", "private, max-age=604800")
            if path == "/made" and items.get(q.get("id"), {}).get("state") in ("ready", "kept"):
                i = items[q["id"]]; return self.reply(200, (folder(i["id"]) / "fitted").read_bytes(), "application/octet-stream", disposition="attachment; filename*=UTF-8''" + urllib.parse.quote(pathlib.PurePosixPath(i["path"]).name))
            if path == "/file" and items.get(q.get("id"), {}).get("keep"):
                return self.reply(200, (folder(q["id"]) / "fitted").read_bytes(), "application/vnd.comicbook+zip", disposition="attachment; filename*=UTF-8''" + urllib.parse.quote(fit.file_name(items[q["id"]]["title"]) + ".cbz"))
            if path == "/cover":
                im = Image.open(io.BytesIO(sites.get(q["url"], q.get("from", ""), 12 << 20, 0)[0])); im = im.convert("RGB"); im.thumbnail((260, 400)); out = io.BytesIO(); im.save(out, "JPEG", quality=80)
                return self.reply(200, out.getvalue(), "image/jpeg", "private, max-age=86400")
            file = (APP / (path.lstrip("/") or "index.html")).resolve()
            if file.is_file() and APP in file.parents: return self.reply(200, file.read_bytes(), mimetypes.guess_type(file.name)[0] or "text/plain", "no-cache")
            self.reply(404)
        except Exception: self.reply(404)
    def do_POST(self):
        self.close_connection = True; size = int(self.headers.get("Content-Length") or 0); path, _, query = self.path.partition("?"); q = dict(urllib.parse.parse_qsl(query))
        if not self.known() or self.headers.get("X-Xteink") != "1": return self.reply(403)  # another website cannot send that header
        try:
            if path == "/add": return self.add(q.get("name", "file"), size, q.get("auto") == "1", q.get("sleep") == "1", q.get("clear") == "1")
            if path == "/libraryfile": return self.json(library.take(self.rfile.read(min(size, 1 << 20))))
            a = json.loads(self.rfile.read(min(size, 1 << 20)) or b"{}"); item = items.get(a.get("id"))
            if path in ("/cardsave", "/cardgive", "/cardforget"):
                if not self.at_home(): return self.reply(403)
                if path == "/cardgive": return self.json(my_card.give(a.get("what")))
                if path == "/cardforget": return self.json(my_card.forget())
                try: return self.json(my_card.save(a.get("number", ""), a.get("pin", "")))
                except ValueError: raise fit.CannotFit("Type the number that is on your card.")
            if path == "/libraryagain": return self.json(library.again())
            if path == "/libraryclear": return self.json(library.clear())
            if path == "/send": send(a.get("ids"))
            elif path == "/stop": halt()
            elif path == "/drop" and item and item["state"] not in ("sending", "checking", "queued"):
                with lock: items.pop(item["id"])
                shutil.rmtree(folder(item["id"]), ignore_errors=True)
            elif path == "/tidy":
                with lock: old = [i for i in items.values() if i["state"] == "sent"]; [items.pop(i["id"]) for i in old]
                for i in old: shutil.rmtree(folder(i["id"]), ignore_errors=True)
            elif path == "/how" and item and item["state"] == "ready" and a["how"] in item["ways"]: item.update(how=a["how"], state="fitting"); fitters.submit(make, item)
            elif path == "/sleep" and item and item["kind"] in ("picture", "frame"):
                with lock:
                    for i in items.values():
                        if i["state"] != "sent": i["sleep"] = i is item and bool(a["on"])
            elif path == "/again" and item and item["state"] == "failed":
                far = bool(item.get("url")); item.update(state="getting" if far else "fitting", why=""); getter.submit(collect, item) if far else fitters.submit(make, item)
            elif path == "/site": return self.json(add_site(a["url"]))
            elif path == "/visit": return self.json(visit(address(a["url"]), str(a.get("what", ""))[:100]))
            elif path == "/forget":
                with lock: s = shelf(); s["sites"] = [x for x in s["sites"] if x["url"] != a["url"]]; s["manga"] = [x for x in s["manga"] if x["url"] != a["url"]]; save(s)
                send([]); return self.json(s)
            elif path == "/order": order(a)
            elif path == "/ring": return self.json(state(True))
            elif path == "/press": live(lambda: hand.press(a)); return self.json({})
            elif path == "/mine": return self.json(mine(True))
            elif path == "/shop": return self.json(shop.look(address(a["url"]), str(a.get("what", ""))[:100]))
            elif path == "/shopadd":
                page = shop.look(address(a["url"]))
                with lock:
                    s = shelf(); own = s.setdefault("shops", [])
                    if not any(x["url"] == page["url"] for x in own): own.append({"name": sites.host(page["url"]) if page.get("web") else page["title"][:60], "url": page["url"]}); save(s)
                send([]); return self.json({"shops": shops()})
            elif path == "/shopdrop":
                with lock: s = shelf(); s["shops"] = [x for x in s.get("shops", []) if x["url"] != a["url"]]; save(s)
                send([]); return self.json({"shops": shops()})
            elif path == "/bookget": address(a["url"]); fetch(fit.file_name(str(a["title"])) + ".epub", "book", a["url"], title=str(a["title"])[:200], direct=bool(a.get("direct")), auto=bool(a.get("send")))
            elif path == "/booktext":
                url = address(a["url"]); title = fit.file_name(str(a["title"])); fetch(title + ".epub", "book", url, title=title, auto=bool(a.get("send")), read={"title": title, "by": str(a.get("by", ""))[:100], "first": str(a.get("first", "")), "last": str(a.get("last", ""))})
            elif path == "/fontget":
                for file, url in shop.font_files(a["name"]): fetch(file, "font", url, auto=True)
            else: return self.reply(404)
            self.everything()
        except fit.CannotFit as e: self.json({"why": str(e)}, 422)
        except (KeyError, TypeError, ValueError): self.reply(400)
    def add(self, name, size, auto=False, sleep=False, clear=False):
        name = pathlib.PureWindowsPath(name.replace("/", "\\")).name[:200] or "file"
        if not 0 < size <= LARGEST: return self.json({"why": "This file is too large." if size else "This file is empty."}, 422)
        try: kind = fit.kind(name)
        except fit.CannotFit as e: return self.json({"why": str(e)}, 422)
        if kind == "picture" and clear: kind = "frame"
        item = new(name, kind, "coming", size=size); left = size
        with open(folder(item["id"]) / "original", "wb") as f:
            while left and (part := self.rfile.read(min(left, 1 << 20))): f.write(part); left -= len(part)
        if left:
            with lock: items.pop(item["id"], None)
            shutil.rmtree(folder(item["id"]), ignore_errors=True); return
        if kind in ("picture", "frame") and sleep:
            with lock:
                for i in items.values():
                    if i["state"] != "sent": i["sleep"] = i is item
        item.update(state="fitting", auto=auto); keep(item); fitters.submit(make, item); self.everything()
    def everything(self):
        with lock: mine = any(i["state"] in ("queued", "sending", "checking") for i in items.values()); self.json({"items": [{k: i.get(k) for k in SHOWN} for i in items.values()], "reader": reader if mine else {**reader, "step": ""}, "told": not untold_manga(), "toldbooks": not untold_books()})
    def json(self, value, code=200): self.reply(code, json.dumps(value).encode(), "application/json")
    def reply(self, code, body=b"", kind="text/plain", keep="no-store", disposition="inline"):
        self.send_response(code)
        for a, b in {"Content-Type": kind + ("; charset=utf-8" if kind.startswith("text/") else ""), "Content-Length": len(body), "Cache-Control": keep, "Content-Disposition": disposition, "Referrer-Policy": "no-referrer", "X-Frame-Options": "DENY", "X-Content-Type-Options": "nosniff",
                     "Content-Security-Policy": "default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; font-src 'self'; connect-src 'self'; manifest-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'"}.items(): self.send_header(a, str(b))
        self.end_headers(); self.wfile.write(body)


class Server(http.server.ThreadingHTTPServer):
    allow_reuse_address = False; daemon_threads = True; request_queue_size = 64
    def handle_error(self, *a): pass


if __name__ == "__main__":
    server = Server(("127.0.0.1", PORT), App); begin(); send([]); threading.Thread(target=lambda: (fit.fit, sites.look), daemon=True).start(); DEMO or threading.Thread(target=lambda: library.watch(pathlib.Path.home() / "Downloads", BOX / "library-seen.json"), daemon=True).start(); server.serve_forever()  # a second one stops at the port, before it touches the box
