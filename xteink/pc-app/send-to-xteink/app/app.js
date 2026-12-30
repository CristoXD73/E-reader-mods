export const $ = id => document.getElementById(id), NS = "http://www.w3.org/2000/svg";
export const el = (tag, props = {}, ...inside) => { const e = Object.assign(document.createElement(tag), props); e.append(...inside); return e; };
export const press = (b, name, on) => { b.setAttribute("aria-" + name, on); return b; };
const TICK = '<svg viewBox="0 0 21 21"><path d="m6 11 3 3 6.500-7"/></svg>', CROSS = '<svg viewBox="0 0 24 24"><path d="m7 7 10 10M17 7 7 17"/></svg>';
const parts = n => n < 1e6 ? [Math.max(1, Math.round(n / 1e3)), "KB"] : [(n / 1e6).toFixed(n < 1e7 ? 1 : 0), "MB"], size = n => parts(n).join(" ");
const many = (n, one, more = one + "s") => `${n} ${n === 1 ? one : more}`;
const HOW = { fill: "Fill", whole: "Whole", turn: "Sideways", text: "Large text", pages: "Real pages" }, KIND = { picture: "Picture", book: "Book", pdf: "PDF", text: "Text", comic: "Comic", manga: "Manga", paper: "Book", font: "Font", frame: "See-through cover" };
const MOVING = ["queued", "sending", "checking"], GETTING = ["coming", "fitting", "getting"];

let items = [], reader = { step: "" }, chosen = null, front = null, timer, last = "", sig = "", bringing = "", told = true, toldBooks = true;

export function say(text) { const t = $("toast"); t.textContent = text; t.classList.add("on"); clearTimeout(say.timer); say.timer = setTimeout(() => t.classList.remove("on"), 3600); }
export async function ask(path, body, raw) {
  let r; try { r = await fetch(path, body === undefined ? {} : { method: "POST", headers: { "X-Xteink": "1" }, body: raw ? body : JSON.stringify(body) }); } catch { throw Error("The app on your PC does not answer."); }
  const a = r.headers.get("Content-Type")?.includes("json") ? await r.json() : {}; if (!r.ok) throw Error(a.why || "That did not work."); return a;
}
export async function act(path, body) { try { take(await ask(path, body)); } catch (e) { say(e.message); } }

// --- The dial: ticks on a line around the reader, 5.6 mm outside its edge
const dial = (() => {
  const N = 88, d = 56, r = 41 + d, w = 690, h = 1114, line = document.createElementNS(NS, "path");
  line.setAttribute("d", `M${w / 2} ${-d}H${w - 41}a${r} ${r} 0 0 1 ${r} ${r}V${h - 41}a${r} ${r} 0 0 1 ${-r} ${r}H41a${r} ${r} 0 0 1 ${-r} ${-r}V41a${r} ${r} 0 0 1 ${r} ${-r}z`);
  const whole = line.getTotalLength(), ticks = []; let power = 0, near = 1e9;
  for (let i = 0; i < N; i++) {
    const at = whole * i / N, p = line.getPointAtLength(at), a = line.getPointAtLength((at + whole - 1) % whole), b = line.getPointAtLength((at + 1) % whole), g = document.createElementNS(NS, "g"), t = document.createElementNS(NS, "line");
    g.setAttribute("transform", `translate(${p.x.toFixed(1)} ${p.y.toFixed(1)}) rotate(${(Math.atan2(b.y - a.y, b.x - a.x) * 180 / Math.PI).toFixed(1)})`); t.setAttribute("y2", -26); g.append(t); $("ticks").append(g); ticks.push(t);
    const off = Math.hypot(p.x - w - d, p.y - 136); if (off < near) { near = off; power = i; }
  }
  let was = "";
  return (share, lead) => {  // share: how much is lit. lead: where the long ones are, or none
    const at = lead === "power" ? power : lead === "end" ? Math.round(share * N) % N : null, key = [Math.round(share * N), at].join(); if (key === was) return; was = key;
    ticks.forEach((t, i) => { const far = at === null ? 9 : Math.min(Math.abs(i - at), N - Math.abs(i - at)), long = [2.5, 2, 1.5, 1.2][far] || 1; t.style.transform = `scaleY(${long})`; t.setAttribute("class", far < 3 ? "lead" : i < share * N ? "lit" : ""); });
  };
})();

// --- Send
function take(a) {
  const before = new Map(items.map(i => [i.id, i.state])), was = reader; items = a.items; reader = a.reader; told = a.told !== false; toldBooks = a.toldbooks !== false; let came = false;
  for (const i of items) if (MOVING.includes(before.get(i.id)) && (i.state === "sent" || i.there && i.state === "kept")) { last = i.id; came = true; }
  if (came) { $("stage").classList.add("all"); setTimeout(() => $("stage").classList.remove("all"), 950); }
  if (was.step && !reader.step) { if (reader.why) say(reader.why); else if (last && !items.some(i => i.state === "ready")) say("Everything is on your Xteink"); }
  for (const s of document.querySelectorAll(".booksite")) { const t = toldBooks ? "On your Xteink too, in Book sites" : "Goes to your Xteink when it wakes"; if (s.textContent !== t) s.textContent = t; }
  show(); clearTimeout(timer); timer = setTimeout(look, reader.step || items.some(i => GETTING.includes(i.state)) ? 450 : 5000);
}
async function look() { try { take(await ask("/items")); } catch (e) { say(e.message); clearTimeout(timer); timer = setTimeout(look, 4000); } }

// In the order they go. What was only downloaded stays in the Manga tab.
const row = () => { const mine = items.filter(i => !i.keep || MOVING.includes(i.state)); return [...mine.filter(i => i.state !== "sent"), ...mine.filter(i => i.state === "sent").reverse()]; };
function line(i) {
  if (i.state === "coming") return "Coming in";
  if (i.state === "fitting") return "Making it fit";
  if (i.state === "getting") return i.of ? `${i.kind === "manga" ? "Page" : "Chapter"} ${Math.min(i.done + 1, i.of)} of ${i.of}` : "Waiting its turn";
  if (i.state === "failed") return i.why;
  if (i.state === "queued") return reader.step === "waiting" ? "Calling your Xteink. It answers within a minute when it is near this PC." : "Next in line";
  if (i.state === "checking") return "Checking that it arrived whole";
  if (i.state === "sent") return i.note === "It was already there" ? "It was already on your Xteink" : "On your Xteink";
  return i.why;
}
function figures(i) {
  if (!i) return []; if (i.state === "sending") return [[Math.floor(100 * i.done / Math.max(1, i.of)), "%", "Sent"], [...parts(i.of), "File"]];
  if (i.state !== "ready" || i.why) return []; const pages = i.note.match(/^(\d+) pages/), out = [];
  if (pages) out.push([pages[1], "", "Pages"]); if (i.size > i.made * 1.05) out.push([...parts(i.size), "Before"], [...parts(i.made), "Now"]); else out.push([...parts(i.made), "Size"]); return out;
}
function show() {
  const all = row(); if (!all.some(i => i.id === chosen)) chosen = null; const active = all.find(i => ["sending", "checking"].includes(i.state));
  front = active || all.find(i => i.id === chosen) || all.findLast(i => !MOVING.includes(i.state) && i.state !== "sent") || all.find(i => MOVING.includes(i.state)) || all.find(i => i.id === last) || all[0] || null;
  const root = document.documentElement.style, [c, h] = front?.tint?.length ? front.tint : [0, 60]; root.setProperty("--c", c); root.setProperty("--h", h);
  // the glass, its light and its dial
  const glass = $("glass"), src = front?.look ? `/look?id=${front.id}&v=${front.look}` : "", calling = reader.step === "waiting";
  if (glass.dataset.src !== src) { glass.dataset.src = src; for (const p of [$("under"), $("over")]) { p.hidden = !src; if (src) p.src = src; } glass.classList.toggle("full", !!src); }
  const share = front ? front.done / Math.max(1, front.of) : 0; $("over").style.setProperty("--there", front && ["queued", "sending"].includes(front.state) ? `${100 * share}%` : "100%");
  $("idle").textContent = front ? front.title : "Books, comics and pictures"; $("stage").classList.toggle("calling", calling); $("stage").classList.toggle("giving", !!active); $("press").hidden = !calling;
  if (calling) dial(0, "power"); else if (front && ["sending", "getting"].includes(front.state)) dial(share, "end"); else dial(front && ["sent", "checking"].includes(front.state) ? 1 : 0, null);
  $("prev").hidden = $("next").hidden = all.length < 2 || !!active;
  // its words
  const [name, ...rest] = front ? front.kind === "manga" ? front.title.split(/, (?=[^,]*$)/) : [front.title] : ["Nothing to send yet"], left = all.filter(i => MOVING.includes(i.state)).length;
  $("title").textContent = bringing || name; $("under-title").textContent = bringing ? "" : rest[0] || (front ? KIND[front.kind] : "");
  const t = $("status"), words = bringing ? "Coming in" : front ? figures(front).length ? "" : line(front) : "Everything you add is made to fit your Xteink first."; if (t.textContent !== words) t.textContent = words; t.className = "status" + (!bringing && front && (front.state === "failed" || front.why && front.state === "ready") ? " bad" : "");
  const f = $("figures"), nums = bringing ? [] : figures(front); if (active?.state === "sending" && left > 1) nums.push([left - 1, "", "To go"]);
  if (f.childElementCount !== nums.length) f.replaceChildren(...nums.map(() => el("p", {}, el("span"), el("sup"), el("small")))); nums.forEach((n, k) => n.forEach((v, j) => { const e = f.children[k].children[j]; if (e.textContent !== String(v)) e.textContent = v; }));
  $("remove").hidden = !front || [...MOVING, "sent"].includes(front.state);
  // what can be chosen for it
  const ready = front?.state === "ready", ways = $("ways"), key = ready && front.ways.length > 1 ? [front.id, front.how, front.ways].join() : ""; ways.hidden = !key;
  if (ways.dataset.key !== key) { ways.dataset.key = key; if (key) { const id = front.id; ways.replaceChildren(...front.ways.map(w => press(el("button", { textContent: HOW[w], onclick: () => { chosen = id; act("/how", { id, how: w }); } }), "pressed", w === front.how))); } }
  $("asleep").hidden = !(ready && ["picture", "frame"].includes(front.kind)); $("sleep").checked = !!front?.sleep;
  // the row of screens
  const ul = $("list"), order = all.map(i => i.id + i.state + i.look).join();
  if (sig !== order) { sig = order; ul.replaceChildren(...all.map(film)); }
  all.forEach((i, k) => { const b = ul.children[k].firstChild; if (b.getAttribute("aria-pressed") !== String(i === front)) { press(b, "pressed", i === front); if (i === front) b.scrollIntoView({ block: "nearest", inline: "nearest" }); } const veil = b.querySelector("i"); if (veil) veil.style.transform = `scaleY(${1 - i.done / Math.max(1, i.of)})`; });
  $("tidy").hidden = !all.some(i => i.state === "sent") || !!reader.step;
  const n = all.filter(i => i.state === "ready").length, go = $("go"), does = n ? "/send" : reader.step ? "/stop" : front?.state === "failed" ? "again" : "add"; go.dataset.does = does;
  go.textContent = { again: "Try again", "/send": n > 1 ? `Send ${n}` : "Send", "/stop": "Stop", add: "Add files" }[does]; go.ariaLabel = does === "/send" ? `Send ${many(n, "file")} to the Xteink` : null;
  chapters();
}
function film(i) {
  const b = el("button", { className: `film ${i.state}${GETTING.includes(i.state) ? " wait" : ""}`, ariaLabel: `${i.title}. ${line(i) || "Ready"}`, title: i.title, onclick: () => { chosen = i.id; show(); } });
  if (i.look) b.append(el("img", { src: `/look?id=${i.id}&v=${i.look}`, alt: "" })); if (["queued", "sending"].includes(i.state)) b.append(el("i"));
  return el("li", {}, b);
}
function flip(by) {  // the reader's own page buttons
  const all = row(); if (all.length < 2 || !front || $("next").hidden) return; const key = document.querySelector(by > 0 ? ".key.next" : ".key.prev"); key.classList.add("in"); setTimeout(() => key.classList.remove("in"), 140);
  chosen = all[(all.indexOf(front) + by + all.length) % all.length].id; show();
}
$("prev").onclick = () => flip(-1); $("next").onclick = () => flip(1);
addEventListener("keydown", e => { if (!$("send").hidden && !e.target.closest("input") && ["ArrowLeft", "ArrowRight"].includes(e.key)) flip(e.key === "ArrowRight" ? 1 : -1); });
let from = 0; const room = document.querySelector(".room"); room.addEventListener("touchstart", e => { from = e.touches[0].clientX; }, { passive: true }); room.addEventListener("touchend", e => { const d = e.changedTouches[0].clientX - from; if (Math.abs(d) > 45) flip(d < 0 ? 1 : -1); });

export async function add(files, more = "") {
  for (const f of files) { bringing = f.name; show(); try { const a = await ask("/add?name=" + encodeURIComponent(f.name) + more, f, true); bringing = ""; chosen = null; take(a); } catch (e) { bringing = ""; show(); say(e.message); } }
}
$("add").onclick = () => $("pick").click(); $("pick").onchange = e => { add([...e.target.files]); e.target.value = ""; };
addEventListener("dragover", e => { e.preventDefault(); $("stage").classList.add("over"); }); addEventListener("dragleave", e => { if (!e.relatedTarget) $("stage").classList.remove("over"); });
addEventListener("drop", e => { e.preventDefault(); $("stage").classList.remove("over"); if (e.dataTransfer.files.length) { tab("send"); add([...e.dataTransfer.files]); } });
$("remove").onclick = () => { if (front) act("/drop", { id: front.id }); }; $("tidy").onclick = () => { last = ""; act("/tidy", {}); };
$("sleep").onchange = () => { chosen = front.id; act("/sleep", { id: front.id, on: $("sleep").checked }); };
$("go").onclick = () => { const does = $("go").dataset.does; if (does === "add") return $("pick").click(); if (does === "again") return act("/again", { id: front.id }); chosen = null; act(does, {}); };

// --- Manga
let shelf = { sites: [], manga: [] }, trail = [], here = null, picked = new Set(), rows = new Map(), visit = 0, kept = "";
const cover = (url, at) => url?.startsWith("data:") ? url : url ? `/cover?url=${encodeURIComponent(url)}&from=${encodeURIComponent(at || "")}` : "data:image/gif;base64,R0lGODlhAQABAAAAACw=";
export const art = (url, at) => el("img", { src: cover(url, at), alt: "", loading: "lazy", onerror: e => { e.target.onerror = null; e.target.src = cover(""); } });
export const cross = (words, does) => el("button", { className: "cross", ariaLabel: words, innerHTML: CROSS, onclick: does });
function problem(text) { $("problem").textContent = text; $("problem").hidden = !text; }
const UNDER = { send: "device", tool: "device" };  // these pages belong to the Device button
export function tab(name) {
  for (const m of document.querySelectorAll("main")) m.hidden = m.id !== name; const lit = UNDER[name] || name;
  for (const b of document.querySelectorAll("nav button")) if (b.dataset.to === lit) b.setAttribute("aria-current", "page"); else b.removeAttribute("aria-current");
  if (name === "manga" && !here) home(); show(); dispatchEvent(new CustomEvent("page", { detail: name }));
}
export function start() { trail = []; visit++; free(); home(); }
export const now = () => ({ items, reader, front });

const tiles = (list, at) => el("div", { className: "grid" }, ...list.map(m => el("button", { onclick: () => open(m.url) }, art(m.cover, at || m.url), el("b", { textContent: m.title }))));
async function home() {
  here = null; picked.clear(); rows.clear(); problem(""); $("head").textContent = "My manga"; $("back").hidden = true; field("Website or manga address", "Add", "url"); show();
  try { shelf = await ask("/shelf"); } catch (e) { return problem(e.message); }
  if (here) return; const p = $("place"); p.replaceChildren();
  if (shelf.manga.length) p.append(tiles([...shelf.manga].reverse()));
  p.append(el("div", { id: "downloads" })); kept = ""; chapters();
  if (shelf.sites.length) p.append(el("h2", { textContent: "Websites" }), el("ul", { className: "lines" }, ...shelf.sites.map(s => el("li", {}, el("button", { className: "pick site", onclick: () => open(s.url) }, el("span", {}, el("b", { textContent: s.name }), el("small"))), cross(`Remove ${s.name}`, () => forget(s))))));
  if (!shelf.sites.length && !shelf.manga.length && !items.some(i => i.keep)) p.append(el("p", { className: "empty", textContent: "Add the websites where you read. Then pick chapters to download or to send to your Xteink." }));
}
const word = i => i.state === "kept" ? i.why || (i.there ? "On your Xteink" : "Downloaded") : i.state === "queued" ? "Waiting for your Xteink" : i.state === "sending" ? `Sending, ${Math.floor(100 * i.done / Math.max(1, i.of))} %` : i.state === "ready" ? i.why || "Ready to send" : line(i);
function chapters() {  // what is known of each chapter, and the downloads
  if ($("manga").hidden) return;
  for (const s of document.querySelectorAll(".site small")) { const t = told ? "On your Xteink too, in Manga under Online" : "Goes to your Xteink when it wakes"; if (s.textContent !== t) s.textContent = t; }
  for (const [url, b] of rows) { const i = items.findLast(i => i.url === url), s = b.querySelector("small"), t = i ? word(i) : b.dataset.got ? "Got it before" : ""; if (s.textContent !== t) s.textContent = t; s.className = i?.state === "failed" ? "bad" : ""; }
  const box = $("downloads"), mine = items.filter(i => i.keep).reverse();
  if (box) {
    const now = mine.map(i => i.id + i.state).join(); if (kept !== now) { kept = now; box.replaceChildren(...(mine.length ? [el("h2", { textContent: "Downloads" }), el("ul", { className: "lines" }, ...mine.map(download))] : [])); }
    const small = box.querySelectorAll(".kept small"); mine.forEach((i, k) => { const s = small[k], t = i.state === "kept" && !i.why ? [i.note, size(i.made), i.there ? "on your Xteink" : ""].filter(Boolean).join(", ") : word(i); if (s.textContent !== t) s.textContent = t; s.className = i.state === "failed" ? "bad" : ""; });
  }
  $("deal").hidden = !picked.size; $("save").textContent = picked.size > 1 ? `Download ${picked.size}` : "Download"; $("get").textContent = "Send to Xteink";
}
function download(i) {
  const li = el("li", {}, el("div", { className: "kept" }, el("b", { textContent: i.title }), el("small")));
  if (i.state === "kept") li.append(el("button", { className: "plain", textContent: "Send", ariaLabel: `Send ${i.title} to the Xteink`, onclick: () => { chosen = null; act("/send", { ids: [i.id] }); tab("send"); } }), el("a", { className: "plain", textContent: "Save", ariaLabel: `Save the file of ${i.title} on this device`, href: `/file?id=${i.id}`, download: "" }));
  if (i.state === "failed") li.append(el("button", { className: "plain", textContent: "Try again", onclick: () => act("/again", { id: i.id }) }));
  if (!MOVING.includes(i.state)) li.append(cross(`Remove ${i.title}`, () => act("/drop", { id: i.id }))); return li;
}
async function forget(s) { try { await ask("/forget", { url: s.url }); trail = []; home(); } catch (e) { say(e.message); } }
function field(hint, button, mode) { const a = $("address"); a.value = ""; a.placeholder = a.ariaLabel = hint; a.inputMode = mode; $("gogo").textContent = button; $("find").hidden = !button; }
const free = () => { $("gogo").disabled = false; $("place").style.opacity = ""; };
async function open(url, what) {
  const mine = ++visit; problem(""); $("gogo").disabled = true; $("place").style.opacity = .4;
  try { const page = await ask("/visit", { url, what }); if (mine !== visit) return; if (here) trail.push(here); else trail = []; paint(page); }
  catch (e) { if (mine === visit) problem(e.message); }
  finally { if (mine === visit) free(); }
}
function paint(page) {
  here = page; picked.clear(); rows.clear(); $("back").hidden = false; $("page").scrollTo(0, 0); const p = $("place"); p.replaceChildren();
  if (page.chapters.length) {
    $("head").textContent = page.title; field("", "", "text"); const left = page.chapters.filter(c => !c.got);
    const set = (c, on) => { if (on) picked.add(c.url); else picked.delete(c.url); press(rows.get(c.url), "checked", on); };
    const some = (text, list) => el("button", { className: "plain", textContent: text, onclick: () => { page.chapters.forEach(c => set(c, list.includes(c))); show(); } });
    p.append(el("div", { className: "series" }, art(page.cover, page.url), el("p", { textContent: `${many(page.chapters.length, "chapter")} on ${page.site.replace(/^www\./, "")}` }), el("div", {}, ...(left.length > 5 ? [some(left.length < page.chapters.length ? "Next 5" : "First 5", left.slice(0, 5))] : []), ...(left.length ? [some(left.length < page.chapters.length ? "All new ones" : "All", left.slice(0, 200))] : []), some("None", []), ...(shelf.manga.some(m => m.url === page.url) ? [el("button", { className: "plain", textContent: "Remove", ariaLabel: "Remove from My manga", onclick: () => forget(page) })] : []))));
    p.append(el("ul", { className: "lines chapters" }, ...page.chapters.map(c => { const b = press(el("button", { className: "pick", onclick: () => { set(c, !picked.has(c.url)); show(); } }, el("i", { className: "tick", innerHTML: TICK }), el("b", { textContent: c.name }), el("small")), "checked", false); b.setAttribute("role", "checkbox"); if (c.got) b.dataset.got = "1"; rows.set(c.url, b); return el("li", {}, b); })));
  } else {
    $("head").textContent = page.site.replace(/^www\./, ""); field(page.search ? "Search, or paste an address" : "Paste a manga’s address", page.search ? "Search" : "Open", "text");
    if (page.lists?.length) p.append(el("div", { className: "lists" }, ...page.lists.map(l => el("button", { className: "plain", textContent: l.name, onclick: () => open(l.url) }))));
    p.append(page.manga.length ? tiles(page.manga, page.url) : el("p", { className: "empty", textContent: "No manga found on this page. Open the manga in your browser, copy its address and paste it here." }));
    if (page.next && page.manga.length) p.append(el("button", { className: "pill more", textContent: "More", onclick: e => more(e.target, page) }));
  }
  show();
}
async function more(button, page) {  // the next page of the list, below this one
  button.disabled = true;
  try {
    const next = await ask("/visit", { url: page.next }); if (here !== page) return;
    const known = new Set(page.manga.map(m => m.url)), fresh = next.manga.filter(m => !known.has(m.url)); page.manga.push(...fresh); page.next = fresh.length ? next.next : "";
    $("place").querySelector(".grid").append(...tiles(fresh, next.url).children); if (page.next) button.disabled = false; else button.remove();
  } catch (e) { button.disabled = false; say(e.message); }
}
$("back").onclick = () => { visit++; free(); problem(""); const p = trail.pop(); if (p) paint(p); else home(); };
$("find").onsubmit = async e => {
  e.preventDefault(); const text = $("address").value.trim(); if (!text) return; $("address").blur(); const link = /^(https?:\/\/)?[\w-]+(\.[\w-]+)+(\/|$)/i.test(text);
  if (here) return link ? open(text) : open(here.url, text);
  $("gogo").disabled = true; problem(""); const mine = ++visit;
  try { const page = await ask("/site", { url: text }), now = await ask("/shelf"); if (mine === visit) { trail = []; shelf = now; paint(page); } } catch (err) { if (mine === visit) problem(err.message); } finally { if (mine === visit) free(); }
};
async function order(to) {
  const list = here.chapters.filter(c => picked.has(c.url));
  try { const a = await ask("/order", { url: here.url, title: here.title, cover: here.cover, chapters: list, to }); list.forEach(c => { c.got = true; }); const at = $("page").scrollTop; shelf = await ask("/shelf"); paint(here); $("page").scrollTo(0, at); take(a); if (to === "reader") tab("send"); else say(`Downloading ${many(list.length, "chapter")}`); } catch (e) { problem(e.message); }
}
$("save").onclick = () => order("keep"); $("get").onclick = () => order("reader");
show(); look();
