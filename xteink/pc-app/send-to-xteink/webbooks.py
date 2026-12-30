"""Books on ordinary websites: EPUB files that a page links to, and books that are read there chapter by chapter.

Like sites.py it knows no website by name, asks like a visitor, and leaves alone what is behind a sign-in."""
import html.parser, re, urllib.parse
import sites
from fit import CannotFit

EPUB = re.compile(r"^https?://[^/]+/(?!.*/send/|send/).*(?:\.epub|=epub)", re.I); SAYS = re.compile(r"(?<![a-z])epub(?![a-z])", re.I)
SKIP = {"script", "style", "noscript", "svg", "template", "iframe", "select", "button", "textarea", "head", "nav", "header", "footer", "aside"}
BOXES = {"div", "section", "article", "main", "td", "body", "center"} | SKIP
LINES = {"p", "br", "li", "tr", "ul", "ol", "pre", "dd", "dt", "table", "blockquote", "figcaption", "hr"}
ASIDE = re.compile(r"comment|sidebar|footer|share|related|breadcrumb", re.I); EMPTY = {"br", "hr", "img", "input", "meta", "link"}
FEWEST, MOST_LISTS = 200, 100


class Words(html.parser.HTMLParser):
    """The text of a page: the box with the most words in paragraphs, without menus and the like."""
    def __init__(self, text):
        super().__init__(convert_charrefs=True); self.boxes = [["", -1, False, 0]]; self.now = 0; self.parts = []; self.line = ""; self.linked = 0; self.in_link = False
        self.feed(text); self.close(); self.flush()
    def flush(self, head=False):
        s = re.sub(r"\s+", " ", self.line.replace("\u200b", "")).strip()
        if s and not self.boxes[self.now][2] and (head or self.linked * 10 <= len(s) * 6): self.parts.append((self.now, head, s))
        self.line = ""; self.linked = 0
    def handle_starttag(self, tag, attrs):
        if tag == "a": self.in_link = True
        elif re.fullmatch("h[1-6]", tag) or tag in LINES: self.flush()
        elif tag in BOXES:
            self.flush(); a = " ".join(v or "" for k, v in attrs if k in ("class", "id", "style"))
            off = self.boxes[self.now][2] or tag in SKIP or bool(re.search(r"display:\s*none", a)) or tag != "body" and bool(ASIDE.search(a)) and not re.search("content|wrap", a, re.I)
            self.boxes.append([tag, self.now, off, 0]); self.now = len(self.boxes) - 1
    def handle_endtag(self, tag):
        if tag == "a": self.in_link = False
        elif re.fullmatch("h[1-6]", tag): self.flush(True)
        elif tag in LINES: self.flush()
        elif tag in BOXES:
            self.flush(); to = self.now
            while to > 0 and self.boxes[to][0] != tag: to = self.boxes[to][1]
            if to > 0: self.now = self.boxes[to][1]
    def handle_data(self, d):
        self.line += d
        if self.in_link: self.linked += len(d.strip())
    def text(self):
        own = [0] * len(self.boxes)
        for b, head, s in self.parts: own[b] += 0 if head else len(s)
        score = own[:]
        for i, n in enumerate(own):
            up = self.boxes[i][1]
            if up >= 0: score[up] += n // 2
            if up >= 0 and self.boxes[up][1] >= 0: score[self.boxes[up][1]] += n // 4
        best = max(range(len(score)), key=score.__getitem__)
        def within(b):
            while b >= 0 and b != best: b = self.boxes[b][1]
            return b >= 0
        return [("# " if head else "") + (s if head else s.lstrip("#").strip() or s) for b, head, s in self.parts if within(b)]


def words_of(text): return Words(text).text()
def length(paragraphs): return sum(len(p) for p in paragraphs if not p.startswith("# "))


def person(at):
    """Where a website makes sure that a person is there, the person has to go."""
    if re.search("captcha|human-verif|/challenge|cdn-cgi", at): raise CannotFit(f"{sites.host(at)} wants to see that a person asks. Get this book with your browser, then drop the file into Send.")


def look(raw, at):
    """A page as the Book Store shows it: files and books in books, the chapters of a book that is read there in chapters."""
    person(at); text = raw.decode("utf-8", "replace"); page = sites.Page(at, text); found = sites.read(text, at); here = at.rstrip("/"); home = sites.host(at); seen = set()
    out = {"url": at, "web": True, "title": found["title"] or home, "by": sites.words(page.meta.get("og:novel:author") or page.meta.get("book:author"), 100) or home, "next": found["next"], "search": "web" if found.get("ways") else "", "ways": found.get("ways", []), "books": [], "chapters": [{"url": c["url"], "name": c["name"]} for c in found["chapters"]], "text": False}
    entry = lambda title, by, **more: {"title": title, "by": by, "cover": "", "open": "", "epub": "", "deep": "", **more}; groups = {}
    for l in page.links:
        u, name = l["url"], sites.words(l["text"], 110) or sites.words(l["title"], 110)
        if not u.startswith("http") or "/send/" in u or u.rstrip("/") in seen or u.rstrip("/") == here: continue
        if EPUB.match(u) or len(name) <= 40 and SAYS.search(name):
            seen.add(u.rstrip("/")); last = urllib.parse.unquote(urllib.parse.urlsplit(u).path.rsplit("/", 1)[-1]); stem = re.sub(r"[_-]", " ", re.sub(r"\.epub.*", "", last, flags=re.I)).strip()
            out["books"].append(entry(name if len(name) > 8 and not SAYS.search(name) and "download" not in name.lower() else stem if len(re.findall("[a-z]", stem, re.I)) >= 4 else "", name if "epub" in name.lower() else "EPUB", epub=u)); continue
        if len(name) < 3 or sites.host(u) != home or sites.chapter_of(l) is not None or not urllib.parse.urlsplit(u).path.strip("/"): continue
        seen.add(u.rstrip("/")); groups.setdefault((sites.group(u), urllib.parse.urlsplit(u).path.rstrip("/").rsplit("/", 1)[-1].isdigit()), []).append((u, name))
    files = len(out["books"])
    for i, b in enumerate(out["books"]):  # one file on a page is what the page is about; of more, each needs a name of its own
        if files == 1 or not b["title"]: b["title"] = out["title"] + (f" {i + 1}" if i else "")
    if out["chapters"]:
        sure = 0
        for l in page.links:
            name = sites.words(l["text"], 60).lower(); sign = l["next"] or int(name in ("next", "next page", ">", "\u203a", "\u00bb"))
            if sign > sure and sites.host(l["url"]) == home and l["url"].rstrip("/") != here and sites.chapter_of(l) is None: sure, out["next"] = sign, l["url"]
    else:
        tiles = [entry(m["title"], "", open=m["url"], cover=m["cover"]) for m in found["manga"] if not EPUB.match(m["url"])]
        if len(tiles) < 3:  # without covers: the links that are built alike and say the most
            best = max(groups.values(), key=lambda g: sum(min(60, len(n)) for _, n in g), default=[]); tiles = [entry(n, "", open=u) for u, n in best] if len(best) > 2 else []
        out["books"] += tiles[:300]; known = {b["open"] for b in tiles}; lists = [entry(l["name"], "A list of this website", open=l["url"]) for l in found["lists"] if l["url"] not in known]; out["books"] += lists
        if not tiles: out["books"] += [entry(n, "", open=u) for g in groups.values() for u, n in g if u not in {l["open"] for l in lists}][:300]
        out["text"] = length(words_of(text)) >= 1200
    if not (out["books"] or out["chapters"] or out["text"]): raise CannotFit("There is nothing on this page that the app can use. It may be built by a script.")
    return out


def search(page, what, get):
    """The website's own search; what ignores the question does not count."""
    for way in page["ways"][:6]:
        try: found = get(way + urllib.parse.quote_plus(what))
        except CannotFit: continue
        if not found.get("chapters") and any(w in b["title"].lower() for w in what.lower().split() if len(w) > 2 or len(what) < 3 for b in found["books"]): return found
    raise CannotFit(f"Nothing was found for \u201c{what}\u201d.")


def chapters_of(page, get, more=lambda: None):
    """All chapters of a book, over all pages of the list, from the first to the last."""
    all_, next_ = {c["url"]: c for c in page["chapters"]}, page["next"]
    for _ in range(MOST_LISTS):
        if not next_ or len(all_) > 3000: break
        more()
        try: p = get(next_)
        except CannotFit: break
        before = len(all_); [all_.setdefault(c["url"], c) for c in p.get("chapters", [])]; next_ = p["next"]
        if len(all_) == before: break
    number = lambda c: sites.chapter_of({"url": c["url"], "text": c["name"]}) or 0
    return sorted(all_.values(), key=number)


def book(chapters, done=lambda n, of: None, referer=""):
    """[(name, paragraphs)] and words for the user when it ends early. The first chapter must be there."""
    out = []
    for i, c in enumerate(chapters):
        done(i, len(chapters)); why = ""
        for again in (True, True, False):
            try: text = words_of(sites.get(c["url"], referer, most=8 << 20)[0].decode("utf-8", "replace")); break
            except CannotFit as e:
                why = str(e); text = []
                if not again or "does not answer" not in why: break
        if length(text) < FEWEST:
            why = why or "Its words are not on the page. The website may want you to sign in there."
            if not out: raise CannotFit(f"{c['name']}: {why}")
            return out, f"It ends before {c['name']}: {why}"
        out.append((c["name"], text if text[0].startswith("# ") else ["# " + c["name"], *text]))
    return out, ""
