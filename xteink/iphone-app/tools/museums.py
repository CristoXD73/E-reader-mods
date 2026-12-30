"""Makes ios/Xteink/Web/send/museums.json: the first page of every subject under Wallpapers, so that the app shows pictures
at once, also when a museum's server is slow. Only names and addresses; the pictures themselves come from the museums.
    python tools/museums.py
"""
import json, pathlib, re, sys, time, urllib.parse, urllib.request
from concurrent.futures import ThreadPoolExecutor
APP = pathlib.Path(__file__).resolve().parent.parent / "ios" / "Xteink"
themes = re.search(r"static let themes: \[Theme\] = \[(.*?)\n    \]", (APP / "Catalog.swift").read_text("utf8"), re.S)[1]
wanted = sorted(set(re.findall(r'\.(cleveland|wellcome|nasa): "([^"]+)"', themes)))
WHERE = {"cleveland": lambda q: "https://openaccess-api.clevelandart.org/api/artworks/?" + urllib.parse.urlencode({"q": q, "cc0": 1, "has_image": 1, "limit": 40, "skip": 0, "fields": "id,title,creators,images"}),
         "wellcome": lambda q: "https://api.wellcomecollection.org/catalogue/v2/images?" + urllib.parse.urlencode({"query": q, "pageSize": 40, "page": 1, "locations.license": "pdm,cc-0"}),
         "nasa": lambda q: "https://images-api.nasa.gov/search?" + urllib.parse.urlencode({"q": q, "media_type": "image", "page_size": 40, "page": 1})}

def small(museum, top):
    """Only what Museum.read() looks at, in the same places."""
    if museum == "cleveland":
        web = lambda r: {k: ((r.get("images") or {}).get("web") or {}).get(k) for k in ("url", "width", "height")}
        return {"data": [{"id": r["id"], "title": r.get("title"), "creators": [{"description": c.get("description")} for c in (r.get("creators") or [])[:1]], "images": {"web": web(r)}} for r in top["data"]]}
    if museum == "wellcome":
        return {"results": [{"id": r["id"], "aspectRatio": r.get("aspectRatio"), "thumbnail": {"url": (r.get("thumbnail") or {}).get("url")}, "source": {"title": (r.get("source") or {}).get("title")}} for r in top["results"]]}
    return {"collection": {"items": [{"data": [{k: r["data"][0].get(k) for k in ("nasa_id", "title")}], "links": [{k: l.get(k) for k in ("href", "width", "height")} for l in r.get("links", []) if l.get("href", "").lower().endswith(".jpg")]} for r in top["collection"]["items"]]}}

def one(ask):
    museum, words = ask
    for attempt in range(4):
        try:
            start = time.time()
            raw = urllib.request.urlopen(urllib.request.Request(WHERE[museum](words), headers={"User-Agent": "Mozilla/5.0 (compatible; personal-reader/1.0)"}), timeout=10).read()
            return f"{museum}|{words}", small(museum, json.loads(raw)), time.time() - start, attempt
        except Exception as e: why = e; time.sleep(1)
    sys.exit(f"{museum} {words}: {why}")

with ThreadPoolExecutor(4) as pool: got = list(pool.map(one, wanted))
for name, page, took, again in got: print(f"{name:32} {len(next(iter(page.values())) if 'collection' not in page else page['collection']['items']):3} in {took:.1f} s" + (f", {again} times without an answer" if again else ""))
out = APP / "Web" / "send" / "museums.json"
out.write_text(json.dumps({name: page for name, page, *_ in got}, ensure_ascii=False, separators=(",", ":")), "utf8", newline="\n"); print(out.name, out.stat().st_size // 1024, "KB")
