"""Reads manga websites the way a person does: finds the manga on a page, the chapters of a manga, the pages of a chapter.

It knows no website by name. It asks like an ordinary visitor, one thing at a time, and takes no for an answer."""
import html.parser, http.client, ipaddress, json, re, socket, ssl, time, urllib.error, urllib.parse, urllib.request, zlib
import truststore  # Windows itself checks who a website is: its list of signers is the complete one
from fit import CannotFit, natural

AGENT = "Mozilla/5.0 (compatible; personal-comic-reader/1.0)"
CHAPTER = re.compile(r"(?:\b|_)(?:chapter|chapitre|cap[ií]tulo|kapitel|episode|épisode|chap|ch|ep|cap)[\s._/#:-]*(\d+(?:[.-]\d{1,2})?)(?!\d)", re.I)
SHORT = re.compile(r"(?:^|/)c(\d+(?:\.\d+)?)/*$", re.I)  # some websites only write c001
LISTS = re.compile(r"\b(popular|hot|latest|new|newest|completed|directory|trending|ranking|top|updated|updates|browse|all)\b", re.I)
NOISE = re.compile(r"\.(svg|gif)(\?|$)|logo|avatar|banner|\bico(n|_)|/ads?/", re.I)
PICTURE = re.compile(r"\.(?:jpe?g|png|webp|avif)(?:[?#]|$)", re.I)


def public(url):
    """Only addresses out on the internet, never a machine at home."""
    p = urllib.parse.urlsplit(url)
    if p.scheme not in ("http", "https") or not p.hostname: raise CannotFit("That is not the address of a website.")
    try: found = {a[4][0] for a in socket.getaddrinfo(p.hostname, p.port or 443, type=socket.SOCK_STREAM)}
    except (OSError, UnicodeError): raise CannotFit(f"There is no website at {p.hostname}.")
    if not all(ipaddress.ip_address(a.split("%")[0]).is_global for a in found): raise CannotFit("That address is not on the internet.")


class Careful(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, to): check(to); return super().redirect_request(req, fp, code, msg, headers, to)


def check(url): public(url)  # the tests put their own in its place
_open = urllib.request.build_opener(Careful(), urllib.request.HTTPSHandler(context=truststore.SSLContext(ssl.PROTOCOL_TLS_CLIENT))); _last = {}


def get(url, referer="", most=20 << 20, pause=.35):
    url = urllib.parse.quote(url, safe="%/:=&?~#+!$,;'@()*[]"); check(url); host = urllib.parse.urlsplit(url).netloc
    time.sleep(max(0, _last.get(host, 0) + pause - time.time()))
    head = {"User-Agent": AGENT, "Accept-Language": "en,*;q=.5", "Accept-Encoding": "gzip"}
    if referer: head["Referer"] = referer
    try:
        with _open.open(urllib.request.Request(url, headers=head), timeout=25) as r:
            data = r.read(most + 1); at = r.geturl()
            if r.headers.get("Content-Encoding") == "gzip": d = zlib.decompressobj(31); data = d.decompress(data, most + 1)
    except urllib.error.HTTPError as e:
        if e.code in (401, 403, 429, 503): raise CannotFit(f"{host} does not let apps in. Another website may have the same.")
        raise CannotFit("That page is not there any more." if e.code in (404, 410) else f"{host} answered with an error ({e.code}).")
    except (OSError, http.client.HTTPException, zlib.error): raise CannotFit(f"{host} does not answer.")
    finally: _last[host] = time.time()
    if len(data) > most: raise CannotFit("That is too large.")
    return data, at


class Page(html.parser.HTMLParser):
    def __init__(self, url, text):
        super().__init__(convert_charrefs=True); self.url = url; self.links, self.pictures, self.meta, self.form, self.search, self.loose, self.choices, self.main = [], [], {}, None, "", [], [], ""
        self.title = ""; self.scripts = []; self._in = None; self._a = None; self.feed(text); self.close()
    def full(self, to): return urllib.parse.urljoin(self.url, (to or "").strip())
    def handle_starttag(self, tag, attrs):
        a = {k: v or "" for k, v in attrs}
        if tag == "base" and a.get("href"): self.url = self.full(a["href"])
        elif tag == "meta": self.meta[a.get("property") or a.get("name")] = a.get("content", "")
        elif tag in ("title", "script"): self._in = tag; self.scripts += [""] if tag == "script" else []
        elif tag == "a" and a.get("href"):
            self._a = {"url": self.full(a["href"]).split("#")[0], "text": "", "title": a.get("title", ""), "cover": "", "next": 3 if "next" in a.get("rel", "").lower() else 2 if "next" in a.get("class", "").lower() else 0}; self.links.append(self._a)
        elif tag == "img":
            src = next((a[k] for k in ("data-src", "data-lazy-src", "data-original", "data-url", "data-cfsrc", "src") if a.get(k, "").strip() and not a[k].strip().startswith("data:")), "") or a.get("srcset", a.get("data-srcset", "")).split(" ")[0]
            if src:
                self.pictures.append(self.full(src))
                if not self.main and not NOISE.search(self.full(src)) and re.search("image|page|comic|manga|chapter", " ".join((a.get("id", ""), a.get("class", ""), a.get("alt", ""))), re.I): self.main = self.full(src)
                if self._a is not None: self._a["cover"] = self._a["cover"] or self.full(src); self._a["title"] = self._a["title"] or a.get("alt", "")
        elif tag == "form": self.form = {"to": self.full(a["action"]) if a.get("action") else self.url, "good": a.get("method", "get").lower() == "get" and bool(a.get("method") or a.get("action")), "hidden": "", "field": ""}
        elif tag == "input":
            kind, name = a.get("type", "text").lower(), a.get("name", "")
            if self.form:
                if kind == "password": self.form["good"] = False  # that is where one signs in
                elif kind == "hidden" and name: self.form["hidden"] += urllib.parse.urlencode({name: a.get("value", "")}) + "&"
                elif kind in ("text", "search") and not self.form["field"]: self.form["field"] = name
            elif kind in ("text", "search") and name and "search" in (a.get("id", "") + a.get("class", "") + a.get("placeholder", "") + kind).lower(): self.loose.append(name)
        elif tag == "select": self.choices.append([])
        elif tag == "option" and self.choices and a.get("value"): self.choices[-1].append([self.full(a["value"]), ""]); self._in = "option"
    def handle_endtag(self, tag):
        if tag in ("title", "script", "option", "select"): self._in = None
        elif tag == "a": self._a = None
        elif tag == "form":
            f = self.form; self.form = None
            if f and f["good"] and f["field"] and not self.search: self.search = f["to"] + ("&" if "?" in f["to"] else "?") + f["hidden"] + urllib.parse.quote(f["field"]) + "="
    def handle_data(self, d):
        if self._in == "title": self.title += d
        elif self._in == "script": self.scripts[-1] += d
        elif self._in == "option": self.choices[-1][-1][1] += d
        elif self._a is not None: self._a["text"] += " " + d


def words(s, most=120): return re.sub(r"\s+", " ", s or "").strip()[:most]


def group(url):
    """Addresses that differ only in their numbers belong together."""
    p = urllib.parse.urlsplit(url); return p.netloc + re.sub(r"\d+", "#", p.path.rsplit("/", 1)[0])


def in_path(path): return CHAPTER.search(path.rsplit("/", 1)[-1]) or CHAPTER.search(path) or SHORT.search(path)
def chapter_of(link):
    m = CHAPTER.search(words(link["text"])) or in_path(urllib.parse.unquote(urllib.parse.urlsplit(link["url"]).path.rstrip("/")))
    return float(m[1].replace("-", ".")) if m else None


def series_of(url):
    """What is left of a chapter's address without the chapter: the same for all chapters of one manga."""
    path = urllib.parse.unquote(urllib.parse.urlsplit(url).path); m = CHAPTER.search(path) or SHORT.search(path); return re.sub(r"([/._-]+(v|vol(ume)?|season)[/._ -]*\d+)?[/._-]*$", "", path[:m.start()] if m else path.rstrip("/").rsplit("/", 1)[0], flags=re.I).lower()


def host(url): return urllib.parse.urlsplit(url).netloc.lower().removeprefix("www.")
def folder(url): return urllib.parse.urlsplit(url).path.rstrip("/").rsplit("/", 1)[0]


def look(url):
    """A website's page: {title, cover, chapters} when it is a manga, {manga, search} when it lists them."""
    data, at = get(url, most=8 << 20); return read(data.decode("utf-8", "replace"), at)


def read(text, at):
    page = Page(at, text); home = urllib.parse.urlsplit(at).netloc
    title = words(page.meta.get("og:title") or page.title); title = re.split(r"\s+[|–—•»]\s+|\s+-\s+(?=[^-]*$)", title)[0]
    title = re.sub(r"^(read|lire)\s+|\s+(manga|manhwa|manhua)?\s*(read\s+)?(online|free|scan)\b.*$", "", title, flags=re.I).strip() or title
    found = {}
    for l in page.links:
        n = chapter_of(l)
        if n is not None and urllib.parse.urlsplit(l["url"]).scheme in ("http", "https") and l["url"].rstrip("/") != at.rstrip("/"): found.setdefault(l["url"], (n, words(l["text"], 80), l))
    sets = {}
    for u, (n, t, _) in found.items(): sets.setdefault(series_of(u), []).append({"url": u, "n": n, "name": t if t and CHAPTER.search(t) else f"Chapter {n:g}"})
    best = max(sets.values(), key=len, default=[])
    out = {"url": at, "site": home, "title": title, "cover": page.full(page.meta["og:image"]) if page.meta.get("og:image") else "", "chapters": [], "manga": [], "search": False, "lists": [], "next": ""}
    own = re.sub(r"\.\w+$", "", urllib.parse.unquote(urllib.parse.urlsplit(at).path).strip("/").rsplit("/", 1)[-1].lower())
    mine = [k for k in sets if own and own in k.split("/")]
    if mine: best = max((sets[k] for k in mine), key=len)
    most = len(best) * 2 > len(found)
    if own and best and (mine or most and (len(sets) < 4 or own in series_of(best[0]["url"]))):
        out["chapters"] = [{**c, "name": re.sub(r"\s*(\d+ (second|minute|hour|day|week|month|year)s? ago|new|\d{1,2}[/.]\d{1,2}[/.]\d{2,4})\s*$", "", c["name"], flags=re.I)} for c in sorted(best, key=lambda c: c["n"])]
    else:
        # The name of a manga may stand on its cover, or on a second link to the same place.
        names, seen, root = {}, {}, f"{urllib.parse.urlsplit(at).scheme}://{urllib.parse.urlsplit(at).netloc}"
        for l in page.links:
            if n := words(l["title"] or l["text"], 90): names.setdefault(l["url"], n)
        for l in page.links:
            u = l["url"].rstrip("/"); path = urllib.parse.urlsplit(u).path
            if l["cover"] and not NOISE.search(l["cover"]) and path and chapter_of(l) is None and host(u) == host(at) and u != at.rstrip("/"):
                seen.setdefault(u, {"url": l["url"], "title": words(l["title"], 90) or names.get(l["url"]) or words(re.sub("[-_]", " ", path.rsplit("/", 1)[-1]), 90).capitalize(), "cover": l["cover"]})
        out["manga"] = list(seen.values())[:200]; places = {folder(m["url"]) for m in out["manga"]} - {""}; sure = 0; lists = {}
        for l in page.links:
            if host(l["url"]) != host(at) or l["url"].rstrip("/") == at.rstrip("/") or chapter_of(l) is not None: continue
            name = words(l["text"], 60); sign = l["next"] or int(name.lower() in ("next", "next page", ">", "\u203a", "\u00bb"))
            if sign > sure: sure, out["next"] = sign, l["url"]
            if not l["cover"] and 2 < len(name) <= 24 and LISTS.search(name) and urllib.parse.urlsplit(l["url"]).path.strip("/") and folder(l["url"]) not in places: lists.setdefault(l["url"], name)
        out["lists"] = [{"url": u, "name": n} for u, n in list(lists.items())[:8]]
        out["ways"] = list(dict.fromkeys(([page.search] if page.search else []) + [f"{root}/search?{urllib.parse.quote(n)}=" for n in page.loose[:2]] + [root + w for w in ("/search?q=", "/search?name=", "/?s=", "/search?keyword=")])); out["search"] = True
    return out


_ways = {}  # where the search of a website answered before


def search(url, what):
    """The website's own search. Not every website shows an app where it is: then the usual addresses are tried."""
    ways = look(url).get("ways", []); home = host(url); known = _ways.get(home)
    for way in dict.fromkeys(([known] if known else []) + ways[:6]):
        try: page = look(way + urllib.parse.quote_plus(what))
        except CannotFit: continue
        if not page["manga"]: continue
        if not any(w in m["title"].lower() for w in what.lower().split() if len(w) > 2 or len(what) < 3 for m in page["manga"]):
            # The names need not hold the words. But a search that ignores what it is asked for gives the same for nonsense.
            try: nonsense = look(way + "qzxvqzx")["manga"]
            except CannotFit: nonsense = []
            if nonsense and nonsense[0]["url"] == page["manga"][0]["url"]: continue
        _ways[home] = way; return page
    raise CannotFit(f"Nothing was found for \u201c{what}\u201d.")


def pages_of(url):
    """The addresses of a chapter's pages, in their order."""
    data, at = get(url, most=8 << 20); page = Page(at, data.decode("utf-8", "replace")); sets = {}
    for u in dict.fromkeys(page.pictures):
        if u.startswith("http") and not NOISE.search(u): sets.setdefault(group(u), []).append(u)
    # Some websites only put the pages into a script. In the order in which they stand there.
    for s in page.scripts:
        own = {}
        for u in re.findall(r"""["'](https?:[^"'\s<>]{8,400}|/[^"'\s<>]{4,300})["']""", s.replace("\\/", "/")):
            if PICTURE.search(u): own.setdefault(group(page.full(u)), []).append(page.full(u))
        for g, us in own.items():
            if len(us) > len(sets.get(g, ())): sets[g] = list(dict.fromkeys(us))
    best = max(sets.values(), key=len, default=[])
    # Or every page has a web page of its own, and a field to choose from them.
    stem = at.split("?")[0].rstrip("/"); up, _, last = stem.rpartition("/")
    if re.fullmatch(r"\d+(\.\w+)?", last) and in_path(urllib.parse.urlsplit(up).path): stem = up
    for choice in page.choices:
        places = list(dict.fromkeys(u for u, n in choice if n.strip().isdigit() and u.startswith(stem)))
        if len(places) > max(1, len(best)): return places, at, True
    if not best: raise CannotFit("There are no pages to be found in this chapter. This website builds them in a way that an app cannot read.")
    return best, at, False


def main_picture(url, referer):
    data, at = get(url, referer, most=8 << 20); page = Page(at, data.decode("utf-8", "replace")); found = page.main or next((u for u in page.pictures if u.startswith("http") and not NOISE.search(u)), "")
    if not found: raise CannotFit("A page of this chapter is missing on the website.")
    return found, at


def chapter(url, done=lambda n, of: None):
    urls, at, places = pages_of(url); out = []
    for i, u in enumerate(urls):
        done(i, len(urls)); picture, place = main_picture(u, at) if places else (u, at); out.append(get(picture, referer=place)[0])
    return out
