// The pages around Send and Manga: Device, the tools, InkApp, Book Store and Me
import { $, el, press, say, ask, act, add, art, cross, tab, start, now } from "./app.js";
import { TOOLS, ICONS, Pen, ink, W, H } from "./play.js";
const svg = (inner, box = "0 0 24 24") => { const s = document.createElementNS("http://www.w3.org/2000/svg", "svg"); s.setAttribute("viewBox", box); s.setAttribute("aria-hidden", "true"); s.innerHTML = inner; return s; };
const store = { get(k, or) { try { return JSON.parse(localStorage.getItem(k)) ?? or; } catch { return or; } }, set(k, v) { try { localStorage.setItem(k, JSON.stringify(v)); } catch { /* private window */ } } };
const many = (n, one) => `${n} ${n === 1 ? one : one + "s"}`, UP = '<path d="m6 15 6-6 6 6"/>';
let there = null, mine = null, tool = null, leave = () => {};

// --- Device
for (const b of document.querySelectorAll("nav button")) b.onclick = () => { if (b.dataset.to === "manga" && !$("manga").hidden) start(); tab(b.dataset.to); };
$("sendback").onclick = () => tab("device");
function card(t) { const b = el("button", { className: "card", onclick: () => open(t) }, svg(ICONS[t.id]), el("span", { textContent: t.name })); return b; }
for (const g of ["Delight", "Creation", "Tool", "Calendar"]) {
  const cards = el("div", { className: "cards", id: "g" + g }, ...TOOLS.filter(t => t.group === g).map(card)), word = el("em"), head = el("button", { className: "group", onclick: () => fold(!cards.hidden) }, g, el("span", {}, word, svg(UP)));
  const fold = shut => { cards.hidden = shut; press(head, "expanded", !shut); word.textContent = shut ? "Expand" : "Collapse"; store.set("fold." + g, shut); }; word.style.fontStyle = "normal"; head.setAttribute("aria-controls", cards.id); fold(store.get("fold." + g, false)); $("play").append(head, cards);
}
$("res").append(el("div", { className: "cards" }, ...TOOLS.filter(t => t.group === "Resources").map(card)));
for (const [t, p] of [["tplay", "play"], ["tres", "res"]]) $(t).onclick = () => { for (const [a, b] of [["tplay", "play"], ["tres", "res"]]) { press($(a), "selected", a === t); $(b).hidden = b !== p; } };

function tell(s) {
  there = s; $("mine").classList.remove("looking"); $("connect").disabled = false;
  if (s.there) { $("there").textContent = "Xteink X4 Pro"; $("thereabout").textContent = s.busy ? "Files are on their way to it." : `Battery ${s.battery} %. ${s.asleep ? "Asleep, and listening." : "Awake, on your Wi-Fi."}`; $("connect").textContent = "Send files"; }
  else { $("there").textContent = "Your Xteink is resting"; $("thereabout").textContent = "Connect calls it over Bluetooth. It answers within a minute when it is near this PC."; $("connect").textContent = "Connect"; }
}
const picture = src => { const i = new Image(); i.onload = () => { $("now").src = i.src; $("now").hidden = false; }; i.src = src; };
async function look(ring) {
  $("mine").classList.add("looking"); $("connect").disabled = true; if (ring) { $("there").textContent = "Calling your Xteink"; $("thereabout").textContent = "It listens every 30 seconds while it sleeps."; }
  try { tell(await ask(ring ? "/ring" : "/state", ring ? {} : undefined)); if (there.there && !there.busy && !there.asleep) picture("/screen?" + Date.now()); else if (ring && !there.there) say(there.why || "Your Xteink did not answer"); } catch (e) { tell({ there: false }); say(e.message); }
}
$("connect").onclick = () => { if (there?.there) { tab("send"); if (!now().items.some(i => i.state === "ready")) $("pick").click(); } else look(true); };
picture("/lastscreen"); look(false);

// --- A tool
const seen = {};
async function knowing(fresh) { mine = await ask("/mine", fresh ? {} : undefined); return mine; }
const getMine = (after, words = "Get them from your Xteink") => { const b = el("button", { className: "white dark", textContent: words, onclick: async () => { b.disabled = true; b.textContent = "Asking your Xteink"; try { await knowing(true); after(); say("Up to date"); } catch (e) { say(e.message); } b.disabled = false; b.textContent = words; } }); return b; };
const frame = (inside, more = "") => el("div", { className: "device " + more }, (() => { const s = svg('<use href="#x4"/>', "-6 0 702 1114"); s.setAttribute("class", "body"); return s; })(), el("div", { className: "glass" }, inside));
function back() { leave(); leave = () => {}; tool = null; }
$("toolback").onclick = () => { const to = tool?.pick ? "inkapp" : "device"; back(); tab(to); };
addEventListener("page", e => { if (e.detail !== "tool" && tool) back(); if (e.detail === "store" && !shopAt) shops(); if (e.detail === "me") me(); });

export async function open(t) {
  back(); tool = t; $("toolgroup").textContent = t.group; $("toolname").textContent = t.name; $("toolabout").textContent = t.about; const body = $("toolbody"); body.replaceChildren(); tab("tool"); $("tool").scrollTo(0, 0);
  if (t.draw) return maker(t, body); try { await SPECIAL[t.id](body); } catch (e) { say(e.message); }
}
async function maker(t, body) {
  const v = { ...Object.fromEntries(t.fields.map(f => [f.k, f.value ?? ""])), ...store.get("tool." + t.id, {}) }, m = seen[t.id] ||= {}, canvas = el("canvas", { width: W, height: H }), form = el("div", { className: "form" }); canvas.setAttribute("role", "img"); canvas.setAttribute("aria-label", t.name + ", as your Xteink will show it"); let pen;
  const paint = () => { if (tool !== t) return; pen = new Pen(canvas); t.draw(pen, v, m); canvas.classList.toggle("through", !!t.clear?.(v)); store.set("tool." + t.id, v); };
  for (const f of t.fields) form.append(entry(f, v, m, paint)); const typed = form.querySelectorAll("label > input, label > textarea"), texts = t.fields.filter(f => !["pick", "photo"].includes(f.type)), sync = () => texts.forEach((f, i) => { if (typed[i].value !== v[f.k]) typed[i].value = v[f.k]; });
  if (t.mine) form.append(getMine(() => { m.mine = mine; paint(); }, "Get the latest from your Xteink"));
  form.append(el("div", { className: "two" }, ...[t.action || []].flat().map(a => el("button", { className: "white dark", textContent: a.label, onclick: e => { if (!a.turn || matchMedia("(prefers-reduced-motion: reduce)").matches) { a.does(v); sync(); return paint(); } const b = e.currentTarget, from = performance.now(); b.disabled = true; let done = false; const spin = at => { const k = Math.min(1, (at - from) / 1100); if (k > .55 && !done) { done = true; a.does(v); } m.turn = Math.cos(k * Math.PI * 6 * (2 - k)); if (k < 1 && tool === t) requestAnimationFrame(spin); else { m.turn = 1; b.disabled = false; } paint(); }; requestAnimationFrame(spin); } }))));
  const sleep = el("input", { type: "checkbox", checked: store.get("sleepscreen", false), onchange: () => store.set("sleepscreen", sleep.checked) }); sleep.setAttribute("role", "switch"); if (t.note) form.append(el("p", { className: "note", textContent: t.note }));
  const file = () => new Promise(r => canvas.toBlob(b => r(new File([b], t.name + ".png", { type: "image/png" }))));
  form.append(el("label", { className: "asleep" }, el("span", { textContent: "Show it when the Xteink sleeps" }), sleep), el("button", { className: "white", textContent: "Send to Xteink", onclick: async () => { const f = await file(); tab("send"); add([f], "&auto=1" + (sleep.checked ? "&sleep=1" : "") + (t.clear?.(v) ? "&clear=1" : "")); } }), el("button", { className: "white dark", textContent: "Save the picture", onclick: async () => { const u = URL.createObjectURL(await file()); el("a", { href: u, download: t.name + ".png" }).click(); setTimeout(() => URL.revokeObjectURL(u), 5000); } }));
  canvas.onclick = e => { const r = canvas.getBoundingClientRect(), x = (e.clientX - r.left) * W / r.width, y = (e.clientY - r.top) * H / r.height, h = pen?.hits.find(h => x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h); if (h) { h.does(); paint(); } };
  if (t.strokes) {
    let s = null, at = 0, wide = 0; canvas.style.cssText = "touch-action:none;cursor:crosshair"; const inks = () => v.paper === "Night" ? "#fff" : "#000";
    const point = e => {
      const r = canvas.getBoundingClientRect(), x = Math.round((e.clientX - r.left) * W / r.width), y = Math.round((e.clientY - r.top) * H / r.height), n = s.p.length, d = n ? Math.hypot(x - s.p[n - 3], y - s.p[n - 2]) : 0; if (n && d < 3 || n > 9000) return;
      const speed = n ? d / Math.max(1, e.timeStamp - at) : 0, want = e.pointerType === "pen" && e.pressure ? .3 + 1.2 * e.pressure : v.brush === "Firm" ? 1 : Math.max(.35, 1.25 - speed * .3); at = e.timeStamp; wide = n ? wide + (want - wide) * .3 : v.brush === "Soft" ? .45 : want; s.p.push(x, y, Math.round(wide * 100) / 100); if (n) ink(pen, s, inks(), n / 3);
    };
    canvas.onpointerdown = e => { if (e.button) return; e.preventDefault(); canvas.setPointerCapture(e.pointerId); s = { b: v.brush, s: v.size, p: [] }; point(e); };
    canvas.onpointermove = e => { if (s) for (const c of e.getCoalescedEvents?.().length ? e.getCoalescedEvents() : [e]) point(c); };
    canvas.onpointerup = canvas.onpointercancel = () => { if (!s) return; const q = s.p; if (s.b === "Soft") [.2, .45, .7, .88].forEach((k, i) => { const j = q.length - 1 - i * 3; if (j > 5) q[j] = Math.round(q[j] * k * 100) / 100; }); v.strokes = [...(v.strokes || []), s]; s = null; paint(); };
  }
  body.append(el("div", { className: "make" }, frame(canvas), form)); await Promise.all([400, 500, 600].map(w => document.fonts.load(`${w} 40px Jost`))); if (t.mine) try { m.mine = mine || await knowing(false); } catch { /* shown as empty */ } paint();
}
function entry(f, v, m, paint) {
  if (f.type === "pick") { const box = el("div", { className: "picks" }), set = o => { v[f.k] = o; for (const b of box.children) press(b, "pressed", b.textContent === o); paint(); }; box.append(...f.options.map(o => press(el("button", { type: "button", className: "chip", textContent: o, onclick: () => set(o) }), "pressed", o === v[f.k]))); return el("fieldset", {}, el("legend", { textContent: f.label, style: "margin-bottom:6px" }), box); }
  if (f.type === "photo") {
    const pick = el("input", { type: "file", accept: "image/*", hidden: true }), b = el("button", { type: "button", className: "white dark", textContent: m.photo ? "Another photo" : "Choose a photo", onclick: () => pick.click() }), off = el("button", { type: "button", className: "white dark", textContent: "Without", hidden: !m.photo, onclick: () => { m.photo = null; off.hidden = true; b.textContent = "Choose a photo"; paint(); } });
    pick.onchange = async () => { try { m.photo = await createImageBitmap(pick.files[0], { imageOrientation: "from-image" }); off.hidden = false; b.textContent = "Another photo"; paint(); } catch { say("This photo cannot be opened here. JPG and PNG work."); } pick.value = ""; }; return el("div", { className: "two" }, pick, b, off);
  }
  const i = el(f.type === "area" ? "textarea" : "input", { value: v[f.k], oninput: () => { v[f.k] = i.value; paint(); } }); if (f.type && f.type !== "area") i.type = f.type; if (f.type === "number") i.inputMode = "numeric"; return el("label", {}, f.label, i);
}

const SPECIAL = {
  convert(body) {
    const list = [["Word, web pages, FictionBook", "become a book with chapters"], ["PDF", "words you can resize, or its real pages"], ["Comics: CBZ, CBR, CB7", "pages the size of the screen"], ["EPUB", "gets lighter, so that it opens faster"], ["Text", "is made readable"]];
    body.append(el("ul", { className: "words" }, ...list.map(([a, b]) => el("li", {}, el("b", { textContent: a }), el("p", { textContent: b })))), el("p", { className: "note", style: "margin:16px 4px", textContent: "Books that a shop locked to its own app cannot be converted." }), el("button", { className: "white", textContent: "Choose a file", onclick: () => $("pick").click() }));
  },
  font(body) {
    const words = el("div", { style: "position:absolute;inset:0;padding:9% 8%;color:#000;overflow:hidden" }), pick = el("input", { type: "file", accept: ".ttf,.otf", hidden: true }), size = el("input", { type: "range", min: 12, max: 40, value: 22, style: "padding:0" }), said = el("textarea", { value: "It was a bright cold day in April, and the clocks were striking thirteen." }), send = el("button", { className: "white", textContent: "Send to Xteink", disabled: true }), name = el("p", { className: "note", textContent: "TTF and OTF fonts work as they are, up to 8 MB." }); let file, face;
    const paint = () => { words.textContent = said.value; words.style.font = `${size.value * words.clientWidth / 392}px/1.4 ${face ? "Own" : "Georgia"}`; };
    pick.onchange = async () => { const f = pick.files[0]; pick.value = ""; if (!f) return; try { const n = new FontFace("Own", await f.arrayBuffer()); await n.load(); if (face) document.fonts.delete(face); face = n; document.fonts.add(n); file = f; name.textContent = f.name; send.disabled = false; paint(); } catch { say("This font cannot be read."); } };
    size.oninput = said.oninput = paint; send.onclick = () => { tab("send"); add([file], "&auto=1"); }; leave = () => { if (face) document.fonts.delete(face); };
    body.append(el("div", { className: "make" }, frame(words), el("div", { className: "form" }, pick, el("button", { className: "white dark", textContent: "Choose a font", onclick: () => pick.click() }), name, el("label", {}, "Size", size), el("label", {}, "Words to try", said), send, el("p", { className: "note", textContent: "On the Xteink it is under Settings, Reader, Text Settings, once it has slept and woken up again. Send Regular, Bold and Italic one after the other: they belong together." })))); paint();
  },
  nano(body) {
    const im = el("img", { alt: "The screen of your Xteink" }), small = frame(im, "nano"), glass = small.querySelector(".glass"), note = el("p", { className: "note", textContent: "Asking your Xteink for its screen" }); note.setAttribute("role", "status"); let busy = false, live = true, float; im.style.opacity = 0; im.onload = () => { im.style.opacity = 1; }; im.src = "/lastscreen";
    const get = async () => { const r = await fetch("/screen?" + Date.now()); if (!r.ok) throw Error("Your Xteink does not answer. Press Wake it."); const f = new FileReader(); f.readAsDataURL(await r.blob()); await new Promise(d => { f.onload = d; }); im.src = f.result; note.textContent = "Tap the small screen. The real one follows."; };
    const go = async a => { if (busy) return; busy = true; small.style.opacity = .75; try { if (a) { await ask("/press", a); await new Promise(r => setTimeout(r, 900)); } if (live) await get(); } catch (e) { note.textContent = e.message; } busy = false; small.style.opacity = ""; };
    glass.onclick = e => { const r = glass.getBoundingClientRect(); go({ x: (e.clientX - r.left) / r.width, y: (e.clientY - r.top) / r.height }); };
    const key = (k, t) => el("button", { className: "white dark", textContent: t, onclick: () => go({ key: k }) }), box = el("div", { className: "make" }), form = el("div", { className: "form" }, note, el("div", { className: "keys" }, key("prev", "Page back"), key("next", "Page on"), key("back", "Back"), key("home", "Home")), el("button", { className: "white dark", textContent: "Look again", onclick: () => go() }), el("button", { className: "white dark", textContent: "Wake it", onclick: async () => { note.textContent = "Calling your Xteink"; const s = await ask("/ring", {}).catch(() => ({})); if (s.there) go(); else note.textContent = s.why || "It did not answer."; } }));
    if ("documentPictureInPicture" in window) form.append(el("button", { className: "white", textContent: "Keep it on top of my windows", onclick: async () => {
      if (float) return float.focus(); float = await documentPictureInPicture.requestWindow({ width: 250, height: 397 }); for (const h of ["app.css", "og.css"]) float.document.head.append(Object.assign(float.document.createElement("link"), { rel: "stylesheet", href: new URL(h, location.href).href })); float.document.body.append(document.querySelector(".defs").cloneNode(true), small); float.document.body.style.cssText = "display:grid;place-items:center;height:100vh"; small.style.cssText = "height:94vh;min-height:0"; float.addEventListener("pagehide", () => { small.style.cssText = ""; box.prepend(small); float = null; }); } }));
    leave = () => { live = false; float?.close(); }; box.append(small, form); body.append(box); go();
  },
  async fonts(body) {
    const ul = el("ul", { className: "apps" }); body.append(ul, el("p", { className: "note", style: "margin:18px 7px", textContent: "They come from Google Fonts and are free to use. On the Xteink they are under Settings, Reader, Text Settings, once it has slept and woken up again." }));
    for (const f of (await ask("/fonts")).fonts) { const id = "F" + f.name.replace(/\W/g, ""), b = el("b", { className: "specimen", textContent: f.name }), get = el("button", { className: "get", textContent: "Get", ariaLabel: `Get ${f.name}`, onclick: async () => { get.disabled = true; get.textContent = "Coming"; await act("/fontget", { name: f.name }); say(`${f.name} is on its way to your Xteink`); } }); ul.append(el("li", {}, el("div", {}, b, el("small", { textContent: `${f.about}. ${many(f.styles, "style")}` })), get)); new FontFace(id, `url("/face?name=${encodeURIComponent(f.name)}")`).load().then(x => { document.fonts.add(x); b.style.fontFamily = id; }).catch(() => {}); }
  },
  async words(body) {
    const list = el("ul", { className: "words" }), find = el("input", { type: "search", placeholder: "Search your words", ariaLabel: "Search your words", oninput: () => paint() }), save = el("button", { className: "white dark", textContent: "Save as flash cards", onclick: () => { const q = s => '"' + s.replace(/"/g, '""') + '"', u = URL.createObjectURL(new Blob(["\ufeff" + mine.words.map(w => [w.word, w.means, w.book].map(q).join(",")).join("\n")], { type: "text/csv" })); el("a", { href: u, download: "Xteink words.csv" }).click(); setTimeout(() => URL.revokeObjectURL(u), 5000); } });
    const paint = () => { const t = find.value.toLowerCase(), all = mine.words.filter(w => (w.word + w.means + w.book).toLowerCase().includes(t)); save.hidden = !mine.words.length; list.replaceChildren(...(all.length ? all.slice(0, 300).map(w => el("li", {}, el("b", { textContent: w.word }), el("p", { textContent: w.means }), el("small", { textContent: w.book }))) : [el("li", {}, el("p", { textContent: mine.words.length ? "No word like that." : "Look up a word while you read, then get it here." }))])); };
    mine ||= await knowing(false); body.append(el("div", { className: "form", style: "margin-top:16px" }, find, el("div", { className: "two" }, getMine(paint), save)), list); paint();
  },
  async sites(body) {
    const field = el("input", { type: "text", inputMode: "url", placeholder: "Address of a website with books", ariaLabel: "Address of a website with books", spellcheck: false }), b = el("button", { textContent: "Add" }), bad = el("p", { className: "problem", hidden: true }), ul = el("ul", { className: "apps" }); bad.setAttribute("role", "alert");
    const paint = s => { shopAt = null; ul.replaceChildren(...s.shops.map(x => el("li", {}, el("div", {}, el("b", { textContent: x.name }), el("small", { textContent: x.page || (x.first ? new URL(x.url).host : ""), className: x.first ? "" : "booksite" })), x.first ? "" : cross(`Remove ${x.name}`, async () => { try { paint(await ask("/shopdrop", { url: x.url })); } catch (e) { say(e.message); } })))); act("/items"); };
    body.append(el("form", { className: "field", style: "margin-top:16px", onsubmit: async e => { e.preventDefault(); bad.hidden = true; b.disabled = true; try { paint(await ask("/shopadd", { url: field.value })); field.value = ""; } catch (x) { bad.textContent = x.message; bad.hidden = false; } b.disabled = false; } }, field, b), bad, ul); paint(await ask("/shops"));
  },
};

// --- InkApp
$("picks").append(...TOOLS.filter(t => t.pick).map(t => el("li", {}, el("span", { className: "tile" }, svg(ICONS[t.id])), el("div", {}, el("b", { textContent: t.name }), el("small", { textContent: t.about })), el("button", { className: "get", textContent: "Open", ariaLabel: `Open ${t.name}`, onclick: () => open(t) }))));

// --- Book Store
let shopAt = null, trail = [], turn = 0;
async function shops() { const s = (await ask("/shops")).shops; $("shops").replaceChildren(...s.map(x => el("button", { className: "chip", textContent: x.name, onclick: e => { if (x.page) return location.assign(x.url); for (const b of $("shops").children) press(b, "pressed", b === e.currentTarget); trail = []; shopAt = null; go(x.url); } })), el("button", { className: "chip", textContent: "Add a site", onclick: () => open(TOOLS.find(t => t.id === "sites")) })); $("shops").firstChild.click(); }
async function go(url, what, more) {
  const own = ++turn; $("shopbad").hidden = true; $("shopmore").disabled = true; if (!more) $("books").style.opacity = .4;
  try { const p = await ask("/shop", { url, what }); if (own !== turn) return; if (more) shopAt.next = p.next; else { if (shopAt) trail.push(shopAt); shopAt = { ...p, books: [], chapters: [] }; } shopAt.books.push(...p.books); if (more && p.chapters?.length) shopAt.chapters.push(...p.chapters.filter(c => !shopAt.chapters.some(o => o.url === c.url))); else if (!more) shopAt.chapters = p.chapters || []; shelf(more && !shopAt.chapters.length ? p.books : null); }
  catch (e) { if (own === turn) { $("shopbad").textContent = e.message; $("shopbad").hidden = false; } } finally { if (own === turn) { $("books").style.opacity = ""; $("shopmore").disabled = false; } }
}
// A book that the website shows chapter by chapter: all of it, or from one chapter to another.
function reading(p) {
  const some = p.chapters?.length, pick = (label, last) => { const s = el("select", { ariaLabel: label }); s.append(...p.chapters.map(c => el("option", { value: c.url, textContent: c.name }))); s.selectedIndex = last ? p.chapters.length - 1 : 0; return s; }, from = some && pick("First chapter", false), to = some && pick("Last chapter", true);
  const get = el("button", { className: "get", textContent: "Get", ariaLabel: `Get ${p.title}`, onclick: async () => { get.disabled = true; get.textContent = "Coming"; const all = some && !from.selectedIndex && to.selectedIndex === p.chapters.length - 1; await act("/booktext", { url: p.url, title: p.title, by: p.by, first: some && !all ? from.value : "", last: some && !all ? to.value : "", send: true }); say(`${p.title} is being collected`); } });
  return el("li", { className: "reading" }, el("span", { className: "tile" }, svg(ICONS.cover)), el("div", {}, el("b", { textContent: p.title }), el("small", { textContent: some ? `${many(p.chapters.length, "chapter")}${p.next ? " and more" : ""}, as one book` : "This page as a book" }), some ? el("div", { className: "two" }, from, to) : ""), get);
}
function shelf(fresh) {
  const rows = (fresh || shopAt.books).map(b => { const get = el("button", { className: "get", textContent: b.epub || b.deep ? "Get" : "Open", ariaLabel: `${b.epub || b.deep ? "Get" : "Open"} ${b.title}`, onclick: async () => { if (!b.epub && !b.deep) return go(b.open); get.disabled = true; get.textContent = "Coming"; await act("/bookget", { url: b.epub || b.deep, direct: !!b.epub, title: b.title, send: true }); say(`${b.title} is on its way to your Xteink`); } }); return el("li", {}, b.cover ? art(b.cover, shopAt.url) : el("span", { className: "tile" }, svg(ICONS.cover)), el("div", {}, el("b", { textContent: b.title }), el("small", { textContent: b.by })), get); });
  if (!fresh && (shopAt.chapters?.length || shopAt.text)) rows.unshift(reading(shopAt));
  if (fresh) $("books").append(...rows); else { $("books").replaceChildren(...rows); if (!rows.length) $("books").append(el("li", {}, el("small", { textContent: "Nothing found." }))); $("store").scrollTo(0, 0); } $("shopmore").hidden = !shopAt.next; $("shopback").hidden = !trail.length; $("seek").hidden = !shopAt.search;
}
$("shopmore").onclick = () => go(shopAt.next, "", true); $("shopback").onclick = () => { turn++; shopAt = trail.pop(); shelf(); $("books").style.opacity = ""; };
$("seek").onsubmit = e => { e.preventDefault(); const t = $("seekfor").value.trim(); if (t && shopAt) { $("seekfor").blur(); go(shopAt.url, t); } };

// --- Me
async function me() {
  try { mine ||= await knowing(false); } catch { mine = { words: [], highlights: [], reading: { days: {}, books: [] } }; } const days = mine.reading.days, on = i => { const d = new Date(); d.setDate(d.getDate() - i); return d; }, secs = d => days[`${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, "0")}-${String(d.getDate()).padStart(2, "0")}`] || 0, week = [6, 5, 4, 3, 2, 1, 0].map(on), all = Object.values(days).reduce((a, b) => a + b, 0), most = Math.max(1, ...week.map(secs)), time = s => s < 3600 ? `${Math.round(s / 60)} min` : `${Math.floor(s / 3600)} h ${Math.round(s % 3600 / 60)}`;
  const stat = (n, t) => el("div", { className: "stat" }, el("b", { textContent: n }), el("span", { textContent: t }));
  const bars = el("div", {}, ...week.map(d => { const i = el("i", { textContent: "SMTWTFS"[d.getDay()], title: time(secs(d)) }); i.style.setProperty("--n", secs(d) / most); return i; }));
  $("mebody").replaceChildren(el("div", { className: "stats" }, el("div", { className: "stat week" }, el("b", { textContent: time(week.reduce((a, d) => a + secs(d), 0)) }), el("span", { textContent: "read in the last seven days, without manga" }), bars), stat(time(all), "read in all"), stat(mine.reading.books.length, "books opened"), stat(mine.words.length, "words looked up"), stat(mine.highlights.length, "highlights")), el("div", { style: "margin:14px auto 0;max-width:480px" }, getMine(me, "Get the latest from your Xteink")));
}
tab(location.hash === "#store" ? "store" : "device");
