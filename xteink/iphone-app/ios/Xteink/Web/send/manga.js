// My manga, the websites where you read, and the chapters to keep or to send
import { $, el, press, post, say, ask } from "./base.js";
import { look, search, pagesOf } from "./sites.js";

let shelf = { sites: [], manga: [] }, here = null, trail = [], picked = new Set(), visit = 0, busy = false;
const EMPTY = "data:image/gif;base64,R0lGODlhAQABAAAAACw=", art = (url, from) => el("img", { src: url ? `/cover?url=${encodeURIComponent(url)}&from=${encodeURIComponent(from || "")}` : EMPTY, alt: "", loading: "lazy", onerror: e => { e.target.onerror = null; e.target.src = EMPTY; } });
const problem = text => { $("problem").textContent = text; $("problem").hidden = !text; }, many = n => `${n} ${n === 1 ? "chapter" : "chapters"}`;
const tiles = (list, from) => el("div", { className: "grid" }, ...list.map(m => el("button", { onclick: () => open(m.url) }, art(m.cover, from || m.url), el("b", { textContent: m.title }))));
function field(hint, button) { const a = $("address"); a.value = ""; a.placeholder = a.ariaLabel = hint; $("gogo").textContent = button; $("find").hidden = !button; }
const deal = () => { $("deal").hidden = !picked.size; $("get").textContent = picked.size > 1 ? `Send ${picked.size}` : "Send to Xteink"; };

async function home() {
  visit++; here = null; trail = []; picked.clear(); deal(); problem(""); $("back").hidden = true; $("head").textContent = "My manga"; field("Website or manga address", "Add");
  try { shelf = await ask("/shelf"); } catch (e) { return problem(e.message); } if (here) return; const p = $("place"); p.className = ""; p.replaceChildren();
  if (shelf.manga.length) p.append(tiles([...shelf.manga].reverse()));
  if (shelf.sites.length) p.append(el("h2", { textContent: "Websites" }), el("ul", { className: "lines" }, ...shelf.sites.map(s => el("li", {}, el("button", { onclick: () => open(s.url) }, el("b", { textContent: s.name })), el("button", { className: "cross", ariaLabel: `Remove ${s.name}`, textContent: "×", onclick: () => forget(s.url) })))));
  if (!p.children.length) p.append(el("p", { className: "empty", textContent: "Add the website where you read. Then pick chapters to keep on this phone or to send to the reader." }));
}
async function forget(url) { try { shelf = await ask("/forget", { url }); home(); } catch (e) { say(e.message); } }

async function open(url, what) {
  const mine = ++visit; problem(""); $("gogo").disabled = true; $("place").className = "busy";
  try { const page = what ? await search(url, what) : await look(url); if (mine !== visit) return null; if (here) trail.push(here); paint(page); return page; }
  catch (e) { if (mine === visit) problem(e.message); return null; }
  finally { if (mine === visit) { $("gogo").disabled = false; $("place").className = ""; } }
}
function paint(page) {
  here = page; picked.clear(); deal(); $("back").hidden = false; scrollTo(0, 0); const p = $("place"); p.replaceChildren();
  if (page.chapters.length) {
    $("head").textContent = page.title; field("", ""); const known = shelf.manga.find(m => m.url === page.url), got = new Set(known?.got || []), rows = new Map(), left = page.chapters.filter(c => !got.has(c.url));
    const set = (c, on) => { if (on) picked.add(c.url); else picked.delete(c.url); press(rows.get(c.url), "checked", on); }, some = (text, list) => el("button", { className: "chip", textContent: text, onclick: () => { page.chapters.forEach(c => set(c, list.includes(c))); deal(); } });
    p.append(el("div", { className: "series" }, art(page.cover, page.url), el("div", {}, el("p", { className: "note", textContent: `${many(page.chapters.length)} on ${page.site}`, style: "margin-bottom:12px" }), el("div", { className: "picks" }, ...(left.length > 5 ? [some(got.size ? "Next 5" : "First 5", left.slice(0, 5))] : []), some("None", []), ...(known ? [el("button", { className: "chip", textContent: "Remove", onclick: () => forget(page.url) })] : [])))));
    p.append(el("ul", { className: "lines" }, ...page.chapters.map(c => { const b = press(el("button", { onclick: () => { set(c, !picked.has(c.url)); deal(); } }, el("span", {}, el("b", { textContent: c.name }), el("small", { textContent: got.has(c.url) ? "Got it before" : "" }))), "checked", false); b.setAttribute("role", "checkbox"); rows.set(c.url, b); return el("li", {}, b); }))); return;
  }
  $("head").textContent = page.site; field("Search, or paste an address", "Search"); if (page.lists.length) p.append(el("div", { className: "picks", style: "margin-bottom:18px" }, ...page.lists.map(l => el("button", { className: "chip", textContent: l.name, onclick: () => open(l.url) }))));
  p.append(page.manga.length ? tiles(page.manga, page.url) : el("p", { className: "empty", textContent: "No manga found on this page. Open the manga in Safari, copy its address and paste it here." }));
  if (page.next && page.manga.length) { const b = el("button", { className: "wide", style: "width:100%;margin-top:22px", textContent: "More", onclick: async () => { b.disabled = true; try { const next = await look(page.next); if (here !== page) return; const known = new Set(page.manga.map(m => m.url)), more = next.manga.filter(m => !known.has(m.url)); page.manga.push(...more); page.next = more.length ? next.next : ""; p.querySelector(".grid").append(...tiles(more, next.url).children); if (page.next) b.disabled = false; else b.remove(); } catch (e) { b.disabled = false; say(e.message); } } }); p.append(b); }
}
$("back").onclick = () => { visit++; $("gogo").disabled = false; $("place").className = ""; problem(""); const p = trail.pop(); if (p) paint(p); else home(); };
$("find").onsubmit = async e => {
  e.preventDefault(); const text = $("address").value.trim(); if (!text) return; $("address").blur(); const link = /^(https?:\/\/)?[\w-]+(\.[\w-]+)+(\/|$)/i.test(text), url = /^https?:/i.test(text) ? text.replace(/^http:/i, "https:") : "https://" + text;
  if (here) return link ? open(url) : open(here.url, text); if (!link) return problem("Paste the address of the website, like example.com."); const page = await open(url);
  if (page) try { shelf = await ask("/site", page.chapters.length ? { url: page.url, title: page.title, cover: page.cover } : { url: page.url, name: page.site }); } catch (x) { say(x.message); }
};

async function order(send) {
  if (busy) return; busy = true; const page = here, list = page.chapters.filter(c => picked.has(c.url)); let done = 0;
  for (const b of [$("keep"), $("get")]) b.disabled = true;
  try {
    for (const c of list) {  // one at a time, as a visitor would
      say(list.length > 1 ? `Finding the pages, ${done + 1} of ${list.length}` : "Finding the pages"); const { pages, referer } = await pagesOf(c.url, (i, n) => say(`Finding page ${i + 1} of ${n}`));
      await ask("/order", { url: page.url, title: page.title, cover: page.cover, chapter: { name: c.name, url: c.url }, pages, referer, send }); done++;
    }
    say(send ? "On the way. See it under Send." : "Coming to this phone. See it under Send."); post({ ordered: true });
  } catch (e) { problem(e.message); scrollTo(0, 0); }
  busy = false; for (const b of [$("keep"), $("get")]) b.disabled = false; if (done) { shelf = await ask("/shelf").catch(() => shelf); if (here === page) { const y = scrollY; paint(page); scrollTo(0, y); } }
}
$("keep").onclick = () => order(false); $("get").onclick = () => order(true);
home();
