// Reads manga websites the way a person does: the manga on a page, the chapters of a manga, the pages of a chapter.
// It knows no website by name and takes no for an answer. The same rules as sites.py in the PC app.
import { ask } from "./base.js";

const CHAPTER = /(?:\b|_)(?:chapter|chapitre|cap[ií]tulo|kapitel|episode|épisode|chap|ch|ep|cap)[\s._/#:-]*(\d+(?:[.-]\d{1,2})?)(?!\d)/i, SHORT = /(?:^|\/)c(\d+(?:\.\d+)?)\/*$/i;
const LISTS = /\b(popular|hot|latest|new|newest|completed|directory|trending|ranking|top|updated|updates|browse|all)\b/i, NOISE = /\.(svg|gif)(\?|$)|logo|avatar|banner|\bico(n|_)|\/ads?\//i, PICTURE = /\.(?:jpe?g|png|webp|avif)(?:[?#]|$)/i;
const words = (s, most = 120) => (s || "").replace(/\s+/g, " ").trim().slice(0, most), bare = u => u.replace(/\/+$/, "");
const plain = s => { try { return decodeURIComponent(s); } catch { return s; } }, pathOf = u => plain(new URL(u).pathname), host = u => new URL(u).host.toLowerCase().replace(/^www\./, ""), folder = u => bare(new URL(u).pathname).replace(/\/[^/]*$/, "");
const group = u => { const p = new URL(u); return p.host + p.pathname.replace(/\/[^/]*$/, "").replace(/\d+/g, "#"); };
const inPath = path => CHAPTER.exec(path.split("/").pop()) || CHAPTER.exec(path) || SHORT.exec(path);
const chapterOf = l => { const m = CHAPTER.exec(words(l.text)) || inPath(bare(pathOf(l.url))); return m ? parseFloat(m[1].replace("-", ".")) : null; };
const seriesOf = u => { const path = pathOf(u), m = CHAPTER.exec(path) || SHORT.exec(path); return (m ? path.slice(0, m.index) : bare(path).replace(/\/[^/]*$/, "")).replace(/([/._-]+(v|vol(ume)?|season)[/._ -]*\d+)?[/._-]*$/i, "").toLowerCase(); };

async function get(url, referer = "") { const r = await ask("/fetch", { url, referer }); return { text: r.text, at: r.at }; }

export function parse(text, at) {
  const doc = new DOMParser().parseFromString(text, "text/html"); let base = at; const b = doc.querySelector("base[href]"); if (b) try { base = new URL(b.getAttribute("href"), at).href; } catch { /* keep */ }
  const full = to => { try { const u = new URL((to || "").trim(), base); return /^https?:$/.test(u.protocol) ? u.href : ""; } catch { return ""; } };
  const src = i => { for (const k of ["data-src", "data-lazy-src", "data-original", "data-url", "data-cfsrc", "src"]) { const v = (i.getAttribute(k) || "").trim(); if (v && !v.startsWith("data:")) return full(v); } const set = i.getAttribute("srcset") || i.getAttribute("data-srcset") || ""; return set ? full(set.trim().split(/\s/)[0]) : ""; };
  const links = [...doc.querySelectorAll("a[href]")].map(a => { const im = a.querySelector("img"); return { url: full(a.getAttribute("href")).split("#")[0], text: a.textContent, title: a.title || im?.alt || "", cover: im ? src(im) : "", next: /next/i.test(a.rel) ? 3 : /next/i.test(a.className) ? 2 : 0 }; }).filter(l => l.url);
  const imgs = [...doc.querySelectorAll("img")], pictures = imgs.map(src).filter(Boolean);
  const main = imgs.find(i => src(i) && !NOISE.test(src(i)) && /image|page|comic|manga|chapter/i.test([i.id, i.className, i.alt].join(" ")));
  let search = "";
  for (const f of doc.querySelectorAll("form")) { const field = f.querySelector('input[type=text][name],input[type=search][name],input:not([type])[name]'); if (!field || f.querySelector("input[type=password]") || (f.getAttribute("method") || "get").toLowerCase() !== "get") continue; const to = full(f.getAttribute("action") || at); if (!to) continue; search = to + (to.includes("?") ? "&" : "?") + [...f.querySelectorAll("input[type=hidden][name]")].map(i => `${encodeURIComponent(i.name)}=${encodeURIComponent(i.value)}&`).join("") + encodeURIComponent(field.name) + "="; break; }
  const choices = [...doc.querySelectorAll("select")].map(s => [...s.options].filter(o => o.getAttribute("value")).map(o => [full(o.getAttribute("value")), o.textContent]));
  return { full, links, pictures, main: main ? src(main) : "", search, choices, scripts: [...doc.scripts].map(s => s.textContent), title: words(doc.querySelector('meta[property="og:title"]')?.content || doc.title), cover: full(doc.querySelector('meta[property="og:image"]')?.content || "x:") };
}

export function read(text, at) {
  const page = parse(text, at); let title = page.title.split(/\s+[|–—•»]\s+|\s+-\s+(?=[^-]*$)/)[0]; title = title.replace(/^(read|lire)\s+|\s+(manga|manhwa|manhua)?\s*(read\s+)?(online|free|scan)\b.*$/gi, "").trim() || title;
  const found = new Map(), sets = {}; for (const l of page.links) { const n = chapterOf(l); if (n !== null && bare(l.url) !== bare(at) && !found.has(l.url)) found.set(l.url, { n, name: words(l.text, 80) }); }
  for (const [url, c] of found) (sets[seriesOf(url)] ||= []).push({ url, n: c.n, name: c.name && CHAPTER.test(c.name) ? c.name : `Chapter ${c.n}` });
  const longest = lists => lists.reduce((a, b) => b.length > a.length ? b : a, []); let best = longest(Object.values(sets));
  const out = { url: at, site: host(at), title, cover: page.cover, chapters: [], manga: [], search: false, lists: [], next: "" };
  const own = bare(pathOf(at)).split("/").pop().toLowerCase().replace(/\.\w+$/, ""), mine = Object.keys(sets).filter(k => own && k.split("/").includes(own)); if (mine.length) best = longest(mine.map(k => sets[k]));
  if (own && best.length && (mine.length || best.length * 2 > found.size && (Object.keys(sets).length < 4 || seriesOf(best[0].url).includes(own)))) {
    out.chapters = best.sort((a, b) => a.n - b.n).map(c => ({ ...c, name: c.name.replace(/\s*(\d+ (second|minute|hour|day|week|month|year)s? ago|new|\d{1,2}[/.]\d{1,2}[/.]\d{2,4})\s*$/i, "") })); return out;
  }
  const names = {}, seen = new Map(), root = new URL(at).origin; for (const l of page.links) { const n = words(l.title || l.text, 90); if (n) names[l.url] ||= n; }
  for (const l of page.links) { const u = bare(l.url), path = new URL(l.url).pathname; if (l.cover && !NOISE.test(l.cover) && path !== "/" && chapterOf(l) === null && host(u) === host(at) && u !== bare(at) && !seen.has(u)) seen.set(u, { url: l.url, title: words(l.title, 90) || names[l.url] || words(plain(bare(path).split("/").pop()).replace(/[-_]/g, " "), 90), cover: l.cover }); }
  out.manga = [...seen.values()].slice(0, 200); const places = new Set(out.manga.map(m => folder(m.url)).filter(Boolean)), lists = new Map(); let sure = 0;
  for (const l of page.links) {
    if (host(l.url) !== host(at) || bare(l.url) === bare(at) || chapterOf(l) !== null) continue; const name = words(l.text, 60), sign = l.next || (["next", "next page", ">", "\u203a", "\u00bb"].includes(name.toLowerCase()) ? 1 : 0); if (sign > sure) { sure = sign; out.next = l.url; }
    if (!l.cover && name.length > 2 && name.length <= 24 && LISTS.test(name) && new URL(l.url).pathname !== "/" && !places.has(folder(l.url)) && !lists.has(l.url)) lists.set(l.url, name);
  }
  out.lists = [...lists].slice(0, 8).map(([url, name]) => ({ url, name })); out.search = true; out.ways = [...new Set([page.search, ...["/search?q=", "/search?name=", "/?s=", "/search?keyword="].map(w => root + w)].filter(Boolean))]; return out;
}

export async function look(url) { const { text, at } = await get(url); return read(text, at); }
const ways = {};
export async function search(url, what) {
  const known = ways[host(url)], list = [...new Set([known, ...((await look(url)).ways || [])].filter(Boolean))].slice(0, 6), has = p => p.manga.some(m => what.toLowerCase().split(/\s+/).some(w => (w.length > 2 || what.length < 3) && m.title.toLowerCase().includes(w)));
  for (const way of list) {
    let page; try { page = await look(way + encodeURIComponent(what)); } catch { continue; } if (!page.manga.length) continue;
    if (!has(page)) { const none = await look(way + "qzxvqzx").catch(() => null); if (none?.manga.length && none.manga[0].url === page.manga[0].url) continue; }  // it ignores what it is asked
    ways[host(url)] = way; return page;
  }
  throw Error(`Nothing was found for “${what}”.`);
}

// The addresses of a chapter's pictures, in their order
export async function pagesOf(url, tell = () => {}) {
  const { text, at } = await get(url), page = parse(text, at), sets = {}; for (const u of new Set(page.pictures)) if (!NOISE.test(u)) (sets[group(u)] ||= []).push(u);
  for (const s of page.scripts) { const own = {}; for (const [, u] of s.replaceAll("\\/", "/").matchAll(/["'](https?:[^"'\s<>]{8,400}|\/[^"'\s<>]{4,300})["']/g)) { const f = PICTURE.test(u) && page.full(u); if (f) (own[group(f)] ||= []).push(f); } for (const g in own) if (own[g].length > (sets[g]?.length || 0)) sets[g] = [...new Set(own[g])]; }
  const best = Object.values(sets).reduce((a, b) => b.length > a.length ? b : a, []);
  let stem = bare(at.split("?")[0]); const last = stem.split("/").pop(), up = stem.slice(0, -last.length - 1); if (/^\d+(\.\w+)?$/.test(last) && inPath(pathOf(up))) stem = up;
  for (const choice of page.choices) {  // or every page is a web page of its own, with a field to choose from them
    const places = [...new Set(choice.filter(([u, n]) => /^\d+$/.test(n.trim()) && u.startsWith(stem)).map(c => c[0]))]; if (places.length <= Math.max(1, best.length)) continue; const out = [];
    for (const [i, u] of places.entries()) { tell(i, places.length); const r = await get(u, at), p = parse(r.text, r.at), one = p.main || p.pictures.find(x => !NOISE.test(x)); if (!one) throw Error("A page of this chapter is missing on the website."); out.push(one); } return { pages: out, referer: at };
  }
  if (!best.length) throw Error("No pages were found in this chapter. This website builds them in a way that an app cannot read."); return { pages: best, referer: at };
}
