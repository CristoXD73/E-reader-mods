"""Books to get: OPDS catalogues, the open standard that Project Gutenberg and private libraries use, and ordinary websites (webbooks.py). No shop is known by name but the first one."""
import re, urllib.parse
import xml.etree.ElementTree as ET
import sites, webbooks
from fit import CannotFit

FIRST = "https://www.gutenberg.org/ebooks/search.opds/?sort_order=downloads"
ASKS = "https://www.gutenberg.org/ebooks/search.opds/?query={searchTerms}"  # the file that should say this is gone from their website
ATOM, SEARCH = "{http://www.w3.org/2005/Atom}", "{http://a9.com/-/spec/opensearch/1.1/}"
G = "https://raw.githubusercontent.com/google/fonts/main/ofl/"
R4 = ("Regular", "Bold", "Italic", "BoldItalic")
FONTS = {  # free to use and to pass on (SIL Open Font License): folder, start of the file names, styles, what it is good for
    "Spectral": ("spectral", "Spectral", R4, "Made for reading on screens"), "Crimson Text": ("crimsontext", "CrimsonText", R4, "Like an old printed novel"),
    "PT Serif": ("ptserif", "PT_Serif-Web", R4, "Strong and clear"), "Gentium Book Plus": ("gentiumbookplus", "GentiumBookPlus", R4, "A little heavier, good on e-ink"),
    "Atkinson Hyperlegible": ("atkinsonhyperlegible", "AtkinsonHyperlegible", R4, "Letters that cannot be mixed up"), "IBM Plex Serif": ("ibmplexserif", "IBMPlexSerif", R4, "Modern, with firm edges"),
    "Zilla Slab": ("zillaslab", "ZillaSlab", R4, "Thick feet, easy in small sizes"), "Neuton": ("neuton", "Neuton", ("Regular", "Bold", "Italic"), "Narrow: more words on a page"),
    "Cardo": ("cardo", "Cardo", ("Regular", "Bold", "Italic"), "Classic, for old books"), "Alegreya Sans": ("alegreyasans", "AlegreyaSans", R4, "Warm, without feet"),
    "Fira Sans": ("firasans", "FiraSans", R4, "Plain and open"), "Andika": ("andika", "Andika", R4, "For learning to read"),
    "Charis SIL": ("charissil", "CharisSIL", R4, "Sturdy, made for poor printers"), "Comic Neue": ("comicneue", "ComicNeue", R4, "Loose handwriting"), "Courier Prime": ("courierprime", "CourierPrime", R4, "A typewriter")}


def font_files(name):
    folder, start, styles, _ = FONTS[name]; return [(f"{start}-{s}.ttf", f"{G}{folder}/{start}-{s}.ttf") for s in styles]


def text(e, name):
    f = e.find(ATOM + name); return re.sub(r"\s+", " ", "".join(f.itertext())).strip() if f is not None else ""


def parse(raw):
    if b"<!ENTITY" in raw[:4096] or b"<!DOCTYPE" in raw[:1024]: raise CannotFit("This is a web page, not a book catalogue. Look for its OPDS address.")
    try: return ET.fromstring(raw)
    except ET.ParseError: raise CannotFit("This is not a book catalogue. Look for its OPDS address.")


def look(url, what=""):
    """One page of a catalogue: books to get, or shelves to open."""
    if what:
        first = look(url); t = first["search"]
        if first.get("web"): return webbooks.search(first, what, look)
        if not t: raise CannotFit("This catalogue cannot be searched.")
        url = re.sub(r"\{searchTerms\??\}", urllib.parse.quote(what), t); url = re.sub(r"\{[^}]*\}", "", url)
    raw, at = sites.get(url, most=8 << 20)
    if b"<feed" not in raw[:4096]: return webbooks.look(raw, at)
    feed = parse(raw)
    if feed.tag != ATOM + "feed": raise CannotFit("This is not a book catalogue. Look for its OPDS address.")
    full = lambda to: urllib.parse.urljoin(at, to or ""); out = {"url": at, "title": text(feed, "title") or urllib.parse.urlsplit(at).netloc, "next": "", "search": "", "books": []}
    for l in feed.findall(ATOM + "link"):
        rel, kind, to = l.get("rel", ""), l.get("type", ""), full(l.get("href"))
        if rel == "next": out["next"] = to
        elif rel == "search": out["search"] = l.get("href") and urllib.parse.unquote(to) if "{" in (l.get("href") or "") else template(to)
    for e in feed.findall(ATOM + "entry"):
        book = {"title": text(e, "title"), "by": ", ".join(filter(None, (text(a, "name") for a in e.findall(ATOM + "author")))) or text(e, "content")[:80], "cover": "", "open": "", "epub": "", "deep": ""}
        for l in e.findall(ATOM + "link"):
            rel, kind, to = l.get("rel", ""), l.get("type", ""), full(l.get("href"))
            if "opds-spec.org/image" in rel and re.match(r"https?:|data:image/(?:png|jpeg|gif);base64,", l.get("href", "") if l.get("href", "").startswith("data:") else to) and (not book["cover"] or "thumbnail" in rel): book["cover"] = l.get("href") if l.get("href", "").startswith("data:") else to
            elif "opds-spec.org/acquisition" in rel and "epub+zip" in kind and not book["epub"] and not rel.endswith(("/buy", "/borrow", "/sample")): book["epub"] = to
            elif "atom+xml" in kind and "acquisition" not in rel and not book["open"]: book["open"] = to
        if not book["epub"] and re.search(r"/ebooks/\d+\.opds$", book["open"]): book["deep"], book["open"] = book["open"], ""  # one book, its file a page further in
        if book["cover"].startswith("data:") and (own := re.fullmatch(r"https://www\.gutenberg\.org/ebooks/(\d+)\.opds", book["deep"])): book["cover"] = "https://www.gutenberg.org/cache/epub/{0}/pg{0}.cover.medium.jpg".format(own[1])  # the list only has a small drawing of a book
        if book["title"] and (book["epub"] or book["open"] or book["deep"]): out["books"].append(book)
    if not out["search"] and at.startswith(ASKS.split("?")[0]): out["search"] = ASKS
    return out


def template(url):
    """The search address, out of the small file that describes it."""
    try: found = parse(sites.get(url, most=1 << 18)[0])
    except CannotFit: return ""
    return next((urllib.parse.urljoin(url, u.get("template", "")) for u in found.iter(SEARCH + "Url") if "atom" in u.get("type", "")), "")


def epub_of(url):
    """Some catalogues keep the file one page further in."""
    page = look(url); return next((b["epub"] for b in page["books"] if b["epub"]), "")
