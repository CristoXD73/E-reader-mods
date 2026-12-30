"""A hand on the reader: is it there, what does its screen show, touch it, press its keys, and read what it knows about reading.
One connection at a time. It lets go after a few quiet seconds, so that files and the tools on this PC get their turn."""
import html, io, json, pathlib, re, sys, threading, time
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
import x4wifi as w
from PIL import Image
x4 = w.x4; X4Error = x4.X4Error
lock = threading.RLock(); reader = None; used = 0
KEYS = ("back", "confirm", "next", "prev", "home")


def ask(does, ring=False):
    global reader, used
    with lock:
        w.RING_FOR = 75 if ring else 0
        for again in (True, False):
            try:
                reader = reader or x4.Reader(0); return does(reader)
            except (X4Error, OSError) as e:
                close()
                if not again or "does not answer" in str(e) or "The reader says" in str(e): raise
            finally: used = time.time(); later = threading.Timer(12, quiet); later.daemon = True; later.start()


def quiet():
    if time.time() - used > 11 and lock.acquire(blocking=False):
        try: close()
        finally: lock.release()


def close():
    global reader
    with lock:
        if reader: reader.close()
        reader = None


def state(ring=False):
    s = ask(lambda r: r.ask("status"), ring); return {"there": True, "asleep": s["state"] == "nap", "battery": s["battery"], "screen": s.get("screen", ""), "version": s.get("version", "")}


def screen():
    def does(r):
        if r.ask("status")["state"] == "nap": r.wake(3)
        wide, high, grey = x4.upright(*r.screen()); out = io.BytesIO(); Image.frombytes("L", (wide, high), grey).save(out, "PNG"); return out.getvalue()
    return ask(does)


def press(a):
    if "key" in a:
        if a["key"] not in KEYS: raise ValueError
        ask(lambda r: r.ask("key", key=a["key"]))
    else: x, y = min(1, max(0, float(a["x"]))), min(1, max(0, float(a["y"]))); ask(lambda r: r.ask("tap", x=x, y=y))


# --- What it knows about reading ------------------------------------------------------------------------------------------

def rows(raw):
    for l in raw.decode("utf-8", "replace").splitlines():
        try: yield json.loads(l)
        except ValueError: continue


def words(raw):
    out = {}
    for r in rows(raw):
        word = r.get("headword") or r.get("word")
        if word: out.pop(word, None); out[word] = {"word": word, "means": re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", str(r.get("definition", ""))))).strip()[:600], "book": str(r.get("title", ""))}
    return list(out.values())[::-1]


def highlights(raw):
    """My Clippings.txt, the way Kindle writes it: title, place, empty line, words, a row of =."""
    out = []
    for part in re.split(r"={8,}\r?\n?", raw.decode("utf-8-sig", "replace")):
        lines = [l.strip() for l in part.strip().splitlines()]
        if len(lines) > 2 and (said := " ".join(filter(None, lines[2:]))): out.append({"text": said[:900], "book": lines[0].lstrip("\ufeff")})
    return out[::-1]


def sessions(raw):
    """Seconds a day, and the books. Manga do not count."""
    days, books = {}, {}
    for r in rows(raw):
        try: at, secs, path = int(r["start"]) + int(r.get("tz", 0)) * 60, int(r["secs"]), str(r.get("path", ""))
        except (KeyError, TypeError, ValueError): continue
        if path.lower().startswith("/manga/") or path.lower().endswith((".cbz", ".cbr")): continue
        day = time.strftime("%Y-%m-%d", time.gmtime(at)); days[day] = days.get(day, 0) + secs; b = books.setdefault(r.get("title") or path, {"title": r.get("title") or path, "secs": 0, "to": 0}); b["secs"] += secs; b["to"] = max(b["to"], int(r.get("to", 0)) // 100)
    return {"days": days, "books": sorted(books.values(), key=lambda b: -b["secs"])[:50]}


def mine():
    def does(r):
        def file(path):
            try: return r.get(path)
            except X4Error as e:
                if "The reader says" in str(e): return b""  # there is none yet
                raise
        return {"words": words(file("/vocabulary.jsonl")), "highlights": highlights(file("/My Clippings.txt")), "reading": sessions(file("/.crosspoint/reading_sessions.jsonl")), "at": time.time()}
    return ask(does, True)
