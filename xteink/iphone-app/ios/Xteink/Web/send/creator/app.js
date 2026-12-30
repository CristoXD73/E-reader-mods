// The creator: start, editor, try, send. Reader pages are drawn by reader.js. The iPhone app keeps the apps and sends them (MadeApps.swift).
{
const $ = s => document.querySelector(s), view = $("#view");
const esc = s => String(s ?? "").replace(/[&<>"']/g, c => `&#${c.charCodeAt(0)};`);
const ui = n => `<svg viewBox="0 0 256 256" aria-hidden="true"><path d="${UI[n]}"/></svg>`;
const drawing = (n, fill = 1) => n?.startsWith("own:") ? picture(n) : `<svg viewBox="0 0 256 256" aria-hidden="true"><path d="${(GLYPHS[n] || GLYPHS.star)[fill]}"/></svg>`;
const SHARP = Math.min(3, Math.max(2, devicePixelRatio || 1));

// ---- Kept apps ----
// Kept by the iPhone app, not here. This page holds the ones that were open since it was loaded.
const post = message => window.webkit?.messageHandlers?.app?.postMessage(message);
const kept = { apps: [], mem: {} }, unsaved = new Set(), saved = new Set();
let saveTimer;
function keep(a = app) { if (!a) return; unsaved.add(a); clearTimeout(saveTimer); saveTimer = setTimeout(flush, 400); }
function flush() {
  clearTimeout(saveTimer);
  for (const a of unsaved) if (kept.apps.includes(a)) {
    const cv = document.createElement("canvas"); drawPage(cv, a, remember(a, kept.mem[a.id]), a.pages[0], .5); saved.add(a.id);
    post({ save: JSON.stringify({ app: a, mem: kept.mem[a.id] || null }), id: a.id, name: a.name || "My app", rev: a.rev || 0, picture: cv.toDataURL("image/png").split(",")[1] });
  }
  unsaved.clear();
}
addEventListener("pagehide", flush); document.addEventListener("visibilitychange", () => { if (document.hidden) flush(); });
/** Something in the app changed, so the copy on the reader is an older one. */
function touch(a = app) { a.rev = (a.rev || 0) + 1; a.sent = false; keep(a); }
function drop(a) { unsaved.delete(a); kept.apps.splice(kept.apps.indexOf(a), 1); delete kept.mem[a.id]; if (saved.delete(a.id)) post({ remove: a.id }); }
/** Back to the Make tab of the iPhone app. */
function make() { flush(); post({ close: true }); }
const memoryOf = app => (kept.mem[app.id] = remember(app, kept.mem[app.id]));

let app = null, pageId = null, picked = null, tray = "", past = [], ahead = [], lastEdit = "", lastAt = 0, dark = false;
const page = () => app.pages.find(p => p.id === pageId) || app.pages[0];
const block = () => page().blocks.find(b => b.id === picked);

let toastTimer;
function toast(text) { const t = $("#toast"); t.textContent = text; t.classList.add("on"); clearTimeout(toastTimer); toastTimer = setTimeout(() => t.classList.remove("on"), 3200); }

/** One step that can be undone. Typing in the same field counts as one step. */
function edit(change, what = "") {
  const now = Date.now();
  if (!what || what !== lastEdit || now - lastAt > 1500) { past.push(JSON.stringify(app)); if (past.length > 60) past.shift(); }
  lastEdit = what; lastAt = now; ahead = [];
  change(); touch();
}
function travel(from, to) {
  if (!from.length) return;
  to.push(JSON.stringify(app));
  const old = JSON.parse(from.pop()); old.rev = app.rev; old.folder = app.folder; unsaved.delete(app);
  kept.apps[kept.apps.indexOf(app)] = old; app = old; lastEdit = "";
  if (!app.pages.some(p => p.id === pageId)) pageId = app.pages[0].id;
  if (!block()) { picked = null; if (tray === "block") tray = ""; }
  touch(); editor();
}

function thumb(canvas, a, p, wide) { drawPage(canvas, a, remember(a, kept.mem[a.id]), p, wide * SHARP / PAGE.w); }
function open(a) { app = a; pageId = a.pages[0].id; picked = null; tray = ""; past = []; ahead = []; editor(); }

// ---- Start ----
let group = "";
function start() {
  where("start");
  view.innerHTML = `<div class="bar"><button class="round" id="back" aria-label="Back">${ui("caret-left")}</button><div class="name" style="display:grid;place-items:center">What do you want to make?</div><span class="round"></span></div>
    <div class="groups" role="group" aria-label="Kinds">${["", ...GROUPS].map(g => `<button class="pill ${g === group ? "on" : ""}" data-g="${g}" aria-pressed="${g === group}">${g || "All"}</button>`).join("")}</div>
    <div class="scroll"><p class="quiet lead">Pick one that comes close. You can change everything.</p><div class="starts">
    ${TEMPLATES.map((t, i) => group && t.group !== group ? "" : `<button data-i="${i}"><canvas></canvas><b>${esc(t.name)}</b><small>${esc(t.about)}</small></button>`).join("")}${group ? "" : `<button class="blank" data-i="-1">${ui("plus")}<span><b>Empty page</b><small>Put it together yourself</small></span></button>`}</div></div>`;
  view.querySelectorAll(".starts button").forEach(b => {
    const t = TEMPLATES[b.dataset.i];
    if (t) drawPage(b.querySelector("canvas"), t, example(t), t.pages[0], 150 * SHARP / PAGE.w);
    b.onclick = () => { const a = copyApp(t || BLANK); kept.apps.unshift(a); open(a); if (t) guide(0); else { tray = "add"; editor(); } };
  });
  view.querySelectorAll("[data-g]").forEach(b => b.onclick = () => { const x = $(".groups").scrollLeft; group = b.dataset.g; start(); $(".groups").scrollLeft = x; });
  $("#back").onclick = make;
}
// ---- A few questions ----
let step = 0, guidePaint = () => {};
/** One question at a time, with the page beside it. The last one is the name. */
function guide(n) {
  where("guide"); step = n;
  const list = (app.asks || []).filter(([id]) => find(app, id)), last = n >= list.length, [id, k, ask] = list[n] || [], b = last ? app : find(app, id);
  const f = last ? { k: "name", label: "What is your app called?", kind: "text" } : { ...KIND[b.t].ask.find(f => f.k === k), label: ask, note: "" };
  if (!last) pageId = app.pages.find(p => p.blocks.includes(b)).id;
  view.innerHTML = `<div class="bar"><button class="round" id="back" aria-label="Back">${ui("caret-left")}</button><div class="name" style="display:grid;place-items:center">${last ? "Last question" : `Question ${n + 1} of ${list.length + 1}`}</div><span class="round"></span></div>
    <div class="guide">${field(f, b, 0)}</div><div class="try"><div class="x4"><canvas aria-label="Your app so far"></canvas><span class="pad"></span></div></div>
    <div class="under"><button class="pill" id="skip">Skip the questions</button><button class="pill on" id="next">${last ? "See my app" : "Next"}</button></div>`;
  const cv = $(".x4 canvas"); guidePaint = onPhotoTry = () => drawPage(cv, app, memoryOf(app), page(), Math.max(1, SHARP * cv.clientWidth / PAGE.w));
  wire(f, b, 0); guidePaint();
  const see = () => { if (!app.name.trim()) app.name = "My app"; keep(); run(); toast("This is your app. Tap it to try it"); };
  $("#back").onclick = () => { if (n) return guide(n - 1); drop(app); start(); }; $("#skip").onclick = see; $("#next").onclick = () => last ? see() : guide(n + 1);
}
/** A template as it looks after some use. */
function example(t) {
  const m = remember(t), v = { Water: { w: 3 }, Packing: { b: { 0: true, 1: true } }, Habits: { b: { "0-0": true, "0-1": true, "0-2": true, "1-1": true, "2-0": true, "2-2": true, "3-0": true } }, Mood: { b: 3 }, Shopping: { b: [{ s: "Oat milk", on: true }, { s: "Lemons" }, { s: "Bread" }, { s: "Coffee" }] }, "Reading log": { b: 20, e: 4 }, Dice: { b: [5, 3] }, "Road bingo": { b: { 0: true, 5: true, 6: true, 11: true } }, "Three in a row": { b: ["X", "O", "", "", "X", "", "O", "", ""] }, "Split the bill": { b: 84, c: 3 }, Workout: { d: 2, e: 6, b: { 0: true } }, "Sketch pad": { b: Object.fromEntries([14, 21, 27, 32, 28, 31, 39, 40, 41, 42, 43, 44, 50, 57, 62, 69, 74, 76, 79, 81, 86, 93, 99, 104, 112, 113, 114, 115].map(k => [k, 1])) } }[t.name];
  Object.assign(m.v, v); if (["Mood", "Reading log"].includes(t.name)) for (let i = 1; i < 7; i++) { const d = new Date(); d.setDate(d.getDate() - i); m.h[dayKey(d)] = { b: t.name === "Mood" ? [4, 2, 5, 3, 4, 1][i - 1] : [30, 15, 25, 0, 40, 10][i - 1] }; }
  return m;
}

// ---- Editor ----
let width = 280, sorter, lastTray = "";
function editor(keepScroll) {
  where("edit");
  const scroll = keepScroll && $(".desk") ? $(".desk").scrollTop : 0;
  const body = tray + picked === lastTray && $(".tray .body") ? $(".tray .body").scrollTop : 0; lastTray = tray + picked;
  view.innerHTML = `<div class="bar"><button class="round" id="back" aria-label="Back to your apps">${ui("caret-left")}</button>
      <button class="round" id="undo" aria-label="Undo" ${past.length ? "" : "disabled"}>${ui("arrow-counter-clockwise")}</button>
      <button class="name" id="rename" aria-label="Name and picture of the app">${esc(app.name)}</button>
      <button class="round" id="redo" aria-label="Redo" ${ahead.length ? "" : "disabled"}>${ui("arrow-clockwise")}</button>
      <button class="pill on" id="try">Try</button></div>
    <div class="desk"><div class="device"><div class="page" id="page"></div></div></div><div id="notice"></div><div id="foot"></div>`;
  $("#back").onclick = make; $("#undo").onclick = () => travel(past, ahead); $("#redo").onclick = () => travel(ahead, past);
  $("#rename").onclick = ship; $("#try").onclick = () => run();
  const desk = $(".desk");
  width = Math.max(210, Math.min(300, desk.clientWidth - 90, ((view.clientHeight - 52 - 96) - 66) * .6));
  const K = lookOf(app); for (const [k, v] of Object.entries({ "--w": width + "px", "--k": width / PAGE.w, "--side": K.side, "--top": K.top, "--foot": K.bottom, "--gap": K.gap })) desk.style.setProperty(k, v);
  foot(); paint();
  desk.scrollTop = scroll;
  if (body && $(".tray .body")) $(".tray .body").scrollTop = body;
  desk.onclick = e => { if (!e.target.closest(".blk") && (tray || picked)) { picked = null; tray = ""; editor(true); } };
  if (picked) $(".blk.sel")?.scrollIntoView({ block: "center" });
}

/** Draws the page's blocks where they stand, without touching the fields below. */
function paint() {
  if (now === "guide") return guidePaint();
  const el = $("#page"), p = page(), mem = memoryOf(app), plan = layout(app, mem, p, true), k = width / PAGE.w;
  el.innerHTML = `<canvas class="behind"></canvas>` + (p.blocks.length ? "" : `<div class="void">An empty page. Tap Add to put something on it.</div>`);
  { const cv = el.firstChild, z = k * SHARP, c = cv.getContext("2d"); cv.width = PAGE.w * z; cv.height = PAGE.h * z; c.scale(z, z); drawFrame(c, app, p); }
  p.blocks.forEach(refit);
  for (const s of plan.spots) {
    const d = document.createElement("div"), cv = document.createElement("canvas"), c = cv.getContext("2d"), z = k * SHARP;
    d.className = "blk" + (s.b.id === picked ? " sel" : "") + (s.b.t === "space" && (s.b.id === picked || tray === "add") ? " gap" : "") + (s.b.if ? " rule" : "");
    d.dataset.id = s.b.id; d.tabIndex = 0; d.setAttribute("role", "button"); d.setAttribute("aria-label", KIND[s.b.t].name + " " + (s.b.text || s.b.name || ""));
    d.style.width = Math.floor(s.w * k * 100) / 100 + "px"; d.style.height = Math.max(4, s.own * k) + "px";
    cv.width = Math.ceil(s.w * z); cv.height = Math.max(1, Math.ceil(s.own * z)); c.scale(z, z);
    drawBlock(c, s.b, 0, 0, s.w, env(app, mem, { spare: plan.spare, page: p }));
    d.append(cv); d.insertAdjacentHTML("beforeend", `<span class="grip">${ui("dots-six-vertical")}</span>`);
    d.onclick = () => { picked = s.b.id; tray = "block"; editor(true); };
    d.onkeydown = e => { if (e.key === "Enter" || e.key === " ") { e.preventDefault(); d.click(); } if (e.altKey && /Arrow(Up|Down)/.test(e.key)) { e.preventDefault(); shift(s.b.id, e.key === "ArrowUp" ? -1 : 1); } };
    el.append(d);
  }
  sorter?.destroy();
  sorter = Sortable.create(el, { draggable: ".blk", delay: 170, delayOnTouchOnly: true, touchStartThreshold: 5, animation: 160, scroll: true,
    onEnd: e => { const from = e.oldDraggableIndex, to = e.newDraggableIndex; if (from === to) return; edit(() => p.blocks.splice(to, 0, ...p.blocks.splice(from, 1))); editor(true); } });
  const n = $("#notice"); n.innerHTML = tray || !p.blocks.length ? "" : `<p class="quiet hint">Tap something to change it. Hold it to move it.</p>`;
  if (tooFull(app, mem, p) && p.blocks.length > 1) {
    n.innerHTML = `<div class="full"><span>This page is too full</span><button class="pill">Move the last one on</button></div>`;
    n.querySelector("button").onclick = () => { edit(() => { const b = p.blocks.pop(), at = app.pages.indexOf(p); (app.pages[at + 1] || addPage()).blocks.unshift(b); }); picked = null; tray = ""; editor(); toast("It is on the next page now"); };
  }
  app.pages.forEach((q, i) => { const cv = document.querySelectorAll(".pages canvas")[i]; if (cv) thumb(cv, app, q, 40); });
}
onPhoto = () => { if ($("#page")) paint(); else if ($(".x4")) onPhotoTry(); };
function shift(id, by) { const l = page().blocks, i = l.findIndex(b => b.id === id), j = i + by; if (j < 0 || j >= l.length) return; edit(() => l.splice(j, 0, ...l.splice(i, 1))); picked = id; editor(true); }
function addPage() { const p = { id: newId(), name: "Page " + (app.pages.length + 1), blocks: [] }; app.pages.push(p); return p; }

function foot() {
  const el = $("#foot");
  if (!tray) {
    el.className = "dock";
    el.innerHTML = `<div class="pages">${app.pages.map((p, i) => `<button data-i="${i}" aria-current="${p.id === page().id}" aria-label="${esc(p.name)}"><canvas></canvas></button>`).join("")}<button class="plus" id="more" aria-label="New page">${ui("plus")}</button></div><button class="pill style" id="style">${ui("palette")}Style</button><button class="pill on add" id="add">${ui("plus")}Add</button>`;
    el.querySelectorAll("[data-i]").forEach(b => b.onclick = () => { const p = app.pages[b.dataset.i]; if (p.id === page().id) tray = "page"; pageId = p.id; picked = null; editor(); });
    $("#more").onclick = () => { edit(() => pageId = addPage().id); picked = null; editor(); };
    $("#style").onclick = () => { tray = "style"; picked = null; editor(true); };
    $("#add").onclick = () => { everything = false; tray = "add"; picked = null; editor(true); };
    return;
  }
  el.className = "tray";
  const head = (name, extra = "") => `<header><h2>${esc(name)}</h2>${extra}<button class="done" id="done">Done</button></header>`;
  if (tray === "add") {
    const kinds = [...new Set(BLOCKS.map(b => b.group))];
    if (!everything) {
      el.innerHTML = head("What do you want to add?") + `<div class="body"><div class="kinds">${OFTEN.map(t => `<button data-t="${t}"><span><canvas></canvas></span>${KIND[t].name}</button>`).join("")}</div><button class="pill" id="allkinds">Show all ${BLOCKS.length}</button></div>`;
      $("#allkinds").onclick = () => { everything = true; editor(true); };
    } else el.innerHTML = head("What do you want to add?") + `<div class="groups">${kinds.map(g => `<button class="pill" data-go="${g}">${g}</button>`).join("")}</div><div class="body"><div class="kinds">${BLOCKS.map((b, i) => (b.group !== BLOCKS[i - 1]?.group ? `<h3 id="go-${b.group.replace(" ", "")}">${b.group}</h3>` : "") + `<button data-t="${b.t}"><span><canvas></canvas></span>${b.name}</button>`).join("")}</div></div>`;
    el.querySelectorAll("[data-go]").forEach(b => b.onclick = () => { const body = el.querySelector(".body"); body.scrollTo({ top: $("#go-" + b.dataset.go.replace(" ", "")).offsetTop - body.offsetTop - 6, behavior: "smooth" }); });
    el.querySelectorAll("[data-t]").forEach(b => { sample(b.querySelector("canvas"), b.dataset.t); b.onclick = () => insert(b.dataset.t); });
  } else if (tray === "style") {
    const l = app.look ||= {};
    el.innerHTML = head("Style") + `<div class="body"><div class="styles">${STYLES.map(([n, s], i) => `<button data-s="${i}" aria-pressed="${STYLE.every(f => (l[f.k] ?? f.or ?? false) === (s[f.k] ?? f.or ?? false) || f.k === "swipe")}"><canvas></canvas>${n}</button>`).join("")}</div>${fields(STYLE.map(f => ({ ...f, more: true })), l)}</div>`; wireMore();
    STYLE.forEach((f, i) => wire(f, l, i));
    el.querySelectorAll("[data-s]").forEach(b => { const s = STYLES[b.dataset.s][1], show = { ...app, look: s }; drawPage(b.querySelector("canvas"), show, memoryOf(app), page(), 74 * SHARP / PAGE.w); b.onclick = () => { edit(() => app.look = { ...s, swipe: l.swipe }); editor(true); }; });
  } else if (tray === "page") {
    const p = page(), i = app.pages.indexOf(p);
    el.innerHTML = head("Page", `<button class="round" id="copy" aria-label="Copy this page">${ui("copy")}</button><button class="round" id="bin" aria-label="Delete this page" ${app.pages.length < 2 ? "disabled" : ""}>${ui("trash")}</button>`)
      + `<div class="body"><div class="field"><label for="pname">Name, for you only</label><input class="input" id="pname" value="${esc(p.name)}" maxlength="24"></div>
      <div class="row"><span>Page ${i + 1} of ${app.pages.length}<small>Your app opens on page 1</small></span><span class="step"><button class="round" id="left" aria-label="Move forward" ${i ? "" : "disabled"}>${ui("caret-left")}</button><button class="round" id="right" aria-label="Move back" ${i < app.pages.length - 1 ? "" : "disabled"}>${ui("caret-right")}</button></span></div>${fields(PAGES, p)}</div>`; wireMore();
    PAGES.forEach((f, n) => wire(f, p, n));
    $("#pname").oninput = e => edit(() => p.name = e.target.value, "pname");
    const move = by => () => { edit(() => app.pages.splice(i + by, 0, ...app.pages.splice(i, 1))); editor(); };
    $("#left").onclick = move(-1); $("#right").onclick = move(1);
    $("#bin").onclick = () => { edit(() => { app.pages.splice(i, 1); forget([p.id, ...p.blocks.map(b => b.id)]); }); pageId = app.pages[Math.max(0, i - 1)].id; tray = ""; editor(); toast("Page deleted. Undo brings it back"); };
    $("#copy").onclick = () => { edit(() => { const c = copyApp({ pages: [p] }).pages[0]; c.name = p.name + " 2"; app.pages.splice(i + 1, 0, c); pageId = c.id; }); tray = ""; editor(); };
  } else {
    const b = block(), kind = KIND[b.t];
    el.innerHTML = head(kind.name, `<button class="round" id="copy" aria-label="Copy">${ui("copy")}</button><button class="round" id="bin" aria-label="Delete">${ui("trash")}</button>`)
      + `<div class="body">${fields(fieldsOf(b), b)}</div>`; wireMore();
    fieldsOf(b).forEach((f, i) => wire(f, b, i));
    $("#bin").onclick = () => { edit(() => { page().blocks.splice(page().blocks.indexOf(b), 1); forget([b.id]); }); picked = null; tray = ""; editor(); toast("Deleted. Undo brings it back"); };
    $("#copy").onclick = () => { edit(() => { const c = { ...JSON.parse(JSON.stringify(b)), id: newId() }; if (b.t === "counter") c.name = b.name + " 2"; page().blocks.splice(page().blocks.indexOf(b) + 1, 0, c); picked = c.id; }); editor(true); };
  }
  $("#done").onclick = () => { tray = ""; picked = null; editor(true); };
}
/** The settings people need first; the rest behind one button. */
let opened = "", everything = false;
function fields(list, b) {
  const html = more => list.map((f, i) => !!f.more === more ? field(f, b, i) : "").join(""), first = html(false), rest = html(true), open = opened === tray + picked;
  return (first || (tray === "block" ? `<p class="quiet">This works by itself. Hold it to move it.</p>` : "")) + (rest ? `<button class="pill" id="moreopts" aria-expanded="${open}">${open ? "Fewer options" : "More options"}</button>${open ? rest : ""}` : "");
}
function wireMore() { const b = $("#moreopts"); if (b) b.onclick = () => { opened = opened === tray + picked ? "" : tray + picked; editor(true); }; }
/** Nothing may point at something that is gone. */
function forget(ids) { const clean = o => { if (o.does) o.does = o.does.filter(a => !ids.includes(a.to)); }; app.pages.forEach(clean); every(app, b => { clean(b); if (ids.includes(b.of)) delete b.of; if (ids.includes(b.by)) delete b.by; if (b.if && ids.includes(b.if.of)) delete b.if; }); }
const PAGES = [{ k: "photo", kind: "photo", label: "Photo behind the page" }, { k: "does", kind: "does", label: "When this page opens", quiet: true, more: true }];

function sample(cv, t) {
  const demo = { button: { text: "Tap", w: 230 }, title: { text: "Title", w: 200 }, text: { text: "Words on two lines", w: 220 }, picture: { w: 130 }, date: { w: 330 }, countdown: { w: 330, name: "Holiday" }, counter: { w: 330, name: "Count", n: 3 }, checklist: { w: 230, list: "One\nTwo", n: { 0: true } }, note: { w: 300 }, pick: { w: 260, size: "s", wait: "Yes" }, cards: { w: 440 }, bar: { w: 220 }, line: { w: 200 }, space: { w: 200 },
    quote: { w: 280, text: "Begin anywhere.", size: "m" }, list: { w: 200, list: "One\nTwo\nThree" }, table: { w: 320, list: "Open = 9\nShut = 17" }, passed: { w: 260 }, month: { w: 428 }, switch: { w: 260, n: 1 }, choice: { w: 300, name: "", list: "S\nM\nL", n: 1 }, basket: { w: 330, rows: 3, n: [{ s: "Lemons", on: true }, { s: "Bread" }] }, menu: { w: 280 }, week: { w: 428, list: "Read", n: { "0-0": true, "0-1": true, "0-3": true } }, mood: { w: 380, name: "", n: 3 }, stars: { w: 330, name: "", n: 4 }, scale: { w: 380, n: 6 }, chart: { w: 400, name: "Days" }, number: { w: 260, name: "Together", n: 0 }, dice: { w: 250, n: 2, m: [5, 2] }, turn: { w: 280, list: "Anna\nBen" }, quiz: { w: 428, list: "A fruit? = Pear | Leek" }, bingo: { w: 330, m: { 0: true, 4: true } }, board: { w: 260, m: ["X", "", "O", "", "X", "", "", "", "O"] }, pixels: { w: 240, n: 8, m: Object.fromEntries([10, 13, 18, 21, 33, 38, 42, 43, 44, 45].map(k => [k, 1])) }, pager: { w: 260 } }[t];
  const b = { id: "x", t, ...KIND[t].make, ...demo }, a = { name: "", pages: [{ id: "p", name: "One", blocks: [b, { id: "g", t: "counter", name: "g", goal: 5 }] }, { id: "q", name: "Two", blocks: [] }, { id: "r", name: "Three", blocks: [] }] }; if (["bar", "chart", "number"].includes(t)) b.of = "g"; if (t === "number") b.n = 4;
  const m = remember(a); m.v.g = 3; if (demo.m) m.v.x = demo.m; else if (demo.n !== undefined && t !== "number") m.v.x = demo.n;
  if (t === "chart") for (let i = 1; i < 7; i++) { const d = new Date(); d.setDate(d.getDate() - i); m.h[dayKey(d)] = { g: [5, 2, 4, 1, 3, 2][i - 1] }; }
  const more = { page: a.pages[0] }, h = t === "space" ? 70 : DRAW[t](Dry, b, 0, 0, demo.w, env(a, m, { ...more, dry: true })), k = Math.min(96 / demo.w, 62 / h);
  cv.width = demo.w * k * SHARP; cv.height = h * k * SHARP; cv.style.width = demo.w * k + "px"; cv.style.height = h * k + "px";
  const c = cv.getContext("2d"); c.scale(k * SHARP, k * SHARP);
  if (t === "space") { c.strokeStyle = INK; c.lineWidth = 3; c.setLineDash([10, 8]); c.strokeRect(2, 2, 196, 66); glyphUI(c, "arrows-vertical", 80, 15, 40); } else DRAW[t](c, b, 0, 0, demo.w, env(a, m, more));
}
function insert(t) {
  const b = { id: newId(), t, ...JSON.parse(JSON.stringify(KIND[t].make)) };
  if (t === "counter" || COUNTS.includes(t) && b.name) { const names = [], first = b.name; every(app, x => x.name && names.push(x.name)); let n = 2; while (names.includes(b.name)) b.name = `${first} ${n++}`; }
  if (["bar", "chart", "number"].includes(t)) every(app, x => { if (COUNTS.includes(x.t)) b.of ??= x.id; });
  let moved = false;
  edit(() => {
    page().blocks.push(b);
    if (tooFull(app, memoryOf(app), page()) && page().blocks.length > 1) { page().blocks.pop(); const at = app.pages.indexOf(page()); const p = { id: newId(), name: "Page " + (app.pages.length + 1), blocks: [b] }; app.pages.splice(at + 1, 0, p); pageId = p.id; moved = true; }
  });
  picked = b.id; tray = "block"; editor(true);
  if (moved) toast("That page was full, so this is on a new one");
}

// ---- Fields ----
const nameOf = b => b.name || { checklist: "the checklist", pick: "the pick", cards: "the cards", week: "the habits", month: "the marked days", dice: "the dice", quiz: "the quiz", board: "the board", bingo: "the bingo card", pixels: "the drawing" }[b.t] || KIND[b.t].name;
const HAS = { add: ["counter"], take: ["counter"], set: ["counter", "stars", "scale"], roll: ["pick", "dice"], flip: ["switch"], next: ["turn", "cards"], all: ["checklist"], today: ["countdown"], count: COUNTS,
  clear: ["checklist", "counter", "note", "cards", "pick", "switch", "choice", "basket", "week", "month", "mood", "stars", "scale", "dice", "quiz", "board", "bingo", "pixels", "turn"] };
const targets = verb => { if (verb === "page") return app.pages.map(p => [p.id, p.name]); const list = []; every(app, b => { if (HAS[verb]?.includes(b.t)) list.push([b.id, nameOf(b)]); }); return list; };
const VERBS = [["page", "Open"], ["back", "Go back"], ["random", "Open any page"], ["say", "Show the message"], ["add", "Add"], ["take", "Take"], ["set", "Set"], ["flip", "Switch"], ["roll", "Pick or roll"], ["next", "Next of"], ["all", "Tick all of"], ["today", "Count from today"], ["clear", "Start again"]];
const ALONE = ["back", "random", "say"], OPENS = ["page", "back", "random"];

function field(f, b, i) {
  const id = "f" + i, v = b[f.k], label = `<label for="${id}">${f.label}</label>`;
  if (f.kind === "text") return `<div class="field">${label}<input class="input" id="${id}" value="${esc(v)}" maxlength="60" autocomplete="off"></div>`;
  if (f.kind === "date") return `<div class="field">${label}<input class="input" type="date" id="${id}" value="${esc(v)}"></div>`;
  if (f.kind === "long") { const n = f.numbers ? targets("count") : []; return `<div class="field">${label}<textarea class="input" id="${id}">${esc(v)}</textarea>${n.length ? `<span class="label">Put in a number that changes</span><div class="chips">${n.map(([, name]) => `<button class="pill" data-n="${esc(name)}">${ui("plus")}${esc(name)}</button>`).join("")}</div>` : ""}</div>`; }
  if (f.kind === "rows") {
    const rows = rowsOf(v, f.of.length), many = f.of.length > 2;
    return `<div class="field"><span class="label">${f.label}</span><div class="lines" id="${id}">${rows.map((r, n) => `<div class="one ${many ? "many" : ""}">${f.of.map((hint, c) => { const box = `<input class="input" value="${esc(r[c])}" placeholder="${many ? (c > 2 ? "If you like" : "") : hint}" aria-label="${hint} ${n + 1}" maxlength="90" autocomplete="off">`; return many ? `<div class="cap"><span>${c ? hint : `Question ${n + 1}`}</span>${box}</div>` : box; }).join("")}<button class="round" data-cut="${n}" aria-label="Remove ${n + 1}">${ui("x")}</button></div>`).join("")}<button class="pill" data-new>${ui("plus")}Add one</button></div></div>`;
  }
  if (f.kind === "seg") return `<div class="field"><span class="label">${f.label}</span><div class="seg" id="${id}">${f.of.map(([k, n]) => `<button data-v="${k}" aria-pressed="${String(v ?? f.or) === k}">${n}</button>`).join("")}</div></div>`;
  if (f.kind === "switch") return `<div class="row"><span>${f.label}${f.note ? `<small>${f.note}</small>` : ""}</span><button role="switch" id="${id}" aria-label="${f.label}" aria-checked="${!!v}"></button></div>`;
  if (f.kind === "num") return `<div class="row"><span>${f.label}${f.note ? `<small>${f.note}</small>` : ""}</span><span class="step" id="${id}"><button class="round" data-by="-1" aria-label="Less">${ui("minus")}</button><input type="number" inputmode="numeric" aria-label="${f.label}" value="${Number(v) || 0}"><button class="round" data-by="1" aria-label="More">${ui("plus")}</button></span></div>`;
  if (f.kind === "icon") return `<div class="field"><span class="label">${f.label}</span>${icons(id, b.photo ? null : v, f.none)}</div>`;
  if (f.kind === "photo") return `<div class="field">${f.label ? `<span class="label">${f.label}</span>` : ""}<div class="chips"><button class="pill" id="${id}">${ui("image")}${v ? "Another photo" : "Use a photo"}</button>${v ? `<button class="pill" id="${id}c">Crop and greys</button><button class="pill" id="${id}x">Remove</button>` : ""}</div></div>`;
  if (f.kind === "which") { const list = targets("count").filter(([k]) => k !== b.id); return list.length || f.none ? `<div class="field">${label}<select class="input" id="${id}">${f.none ? `<option value="">${f.none}</option>` : list.some(([k]) => k === v) ? "" : `<option value="">Choose one</option>`}${list.map(([k, n]) => `<option value="${k}" ${k === v ? "selected" : ""}>${esc(n)}</option>`).join("")}</select></div>` : `<p class="quiet">This needs something that counts. Add a counter, stars or a checklist first.</p>`; }
  if (f.kind === "does") return `<div class="field"><span class="label">${f.label}</span><div class="says" id="${id}">${(v || []).map((a, n) => say(a, n, f.quiet)).join("")}${(v || []).length >= 5 ? "" : (v || []).length && choosing !== b.id ? `<button class="pill" id="${id}add">${ui("plus")}And then</button>` : acts(f)}</div></div>`;
  if (f.kind === "if") {
    const list = targets("count").filter(([k]) => k !== b.id); if (!list.length) return "";
    const of = v && find(app, v.of), on = of?.t === "switch", opt = (l, now) => l.map(([k, n]) => `<option value="${k}" ${k === now ? "selected" : ""}>${esc(n)}</option>`).join("");
    return `<div class="field"><span class="label">${f.label}</span><div class="seg" id="${id}"><button data-v="" aria-pressed="${!v}">Always</button><button data-v="1" aria-pressed="${!!v}">Only if</button></div>${v ? `<div class="say"><p><select class="word" data-c="of" aria-label="What">${opt(list, v.of)}</select> is <select class="word" data-c="is" aria-label="How">${on ? opt([["more", "on"], ["less", "off"]], v.is) : opt([["more", "at least"], ["less", "less than"], ["just", "exactly"]], v.is)}</select>${on ? "" : ` <input class="word" data-c="n" type="number" inputmode="numeric" value="${Number(v.n) || 0}" aria-label="Number">`}</p></div>` : ""}</div>`;
  }
  return "";
}
/** Lists are kept as lines of text: "a", "front = back" or "question = right | wrong". People only see the boxes. */
function rowsOf(v, cols) {
  const lines = String(v ?? "").split("\n"); if (cols === 1) return lines.map(l => [l]);
  return lines.map(l => { const at = l.indexOf("="), a = (at < 0 ? l : l.slice(0, at)).trim(), b = at < 0 ? "" : l.slice(at + 1).trim(); return cols === 2 ? [a, b] : [a, ...b.split("|").map(s => s.trim())]; });
}
const lineOf = r => { const s = r.map((x, i) => (r.length > 1 && !i ? x.replace(/=/g, ":") : r.length > 2 ? x.replace(/\|/g, "/") : x).trim()); if (s.length === 1) return r[0]; const rest = s.length === 2 ? s[1] : [s[1], ...s.slice(2).filter(Boolean)].join(" | "); return rest ? `${s[0]} = ${rest}` : s[0]; };
/** What a button can do, as plain choices. Only what is possible in this app is shown. */
const EASY = { page: "Open another page", say: "Show a message", add: "Count one more", clear: "Start something again", roll: "Pick or roll" };
const OTHER = { back: "Go back", random: "Open any page", take: "Take one off", set: "Set a number", flip: "Turn a switch on or off", next: "Next player or card", all: "Tick everything", today: "Count days from today" };
let choosing = "", others = false;
function acts(f) {
  const can = l => Object.entries(l).filter(([k]) => !(f.quiet && OPENS.includes(k)) && (k === "page" || ALONE.includes(k) || targets(k).length)), rest = can(OTHER);
  return `<div class="acts">${[...can(EASY), ...(others ? rest : [])].map(([k, n]) => `<button class="pill" data-act="${k}">${n}</button>`).join("")}${!others && rest.length ? `<button class="pill" data-act="">Something else</button>` : ""}</div>`;
}
const mine = () => Object.keys(app.icons || {}).map(k => "own:" + k);
const picture = n => n?.startsWith("own:") ? `<img src="${app.icons?.[n.slice(4)]?.photo || ""}" alt="">` : drawing(n);
const icons = (id, v, none) => `<div class="find"><input class="input" type="search" data-find="${id}" placeholder="Search ${Object.keys(GLYPHS).length} drawings" aria-label="Search drawings" autocomplete="off"><button class="pill" data-own="${id}">${ui("camera")}Your photo</button></div>
  <div class="icons" id="${id}">${none ? `<button data-v="" aria-label="None" aria-pressed="${!v}">${ui("x")}</button>` : ""}${[...mine(), ...Object.keys(GLYPHS)].map(n => `<button data-v="${n}" aria-label="${n.startsWith("own:") ? "Your photo" : n.replace(/-/g, " ")}" aria-pressed="${v === n}">${picture(n)}</button>`).join("")}</div>`;
/** Search, tapping and adding a photo, for every row of drawings. `set` gets the name of the drawing. */
function wireIcons(el, set, again) {
  const find = document.querySelector(`[data-find="${el.id}"]`);
  find.oninput = () => { const q = find.value.trim().toLowerCase(); el.querySelectorAll("button").forEach(b => b.hidden = !!q && !b.getAttribute("aria-label").toLowerCase().includes(q)); el.scrollLeft = 0; };
  el.querySelectorAll("button").forEach(x => { if (x.getAttribute("aria-pressed") === "true") el.scrollLeft = x.offsetLeft - 140; x.onclick = () => { set(x.dataset.v); el.querySelectorAll("button").forEach(o => o.setAttribute("aria-pressed", o === x)); }; });
  document.querySelector(`[data-own="${el.id}"]`).onclick = () => choosePhoto(source => cropper({ source, w: 160, fixed: 1, icon: true, name: "Your drawing", done: r => { const k = newId(); set("own:" + k, () => (app.icons ||= {})[k] = { photo: r.photo }); again(); } }));
}
function choosePhoto(use) {
  const file = $("#photo"); file.value = "";
  file.onchange = async () => { if (!file.files[0]) return; try { await use(await readPhoto(file.files[0])); } catch { toast("That picture could not be opened. Try a JPEG or PNG"); } };
  file.click();
}
/** Photos are made for the exact width they are shown at. When that changes they are made again from the kept original. */
function refit(b) {
  if (!b.photo || !b.source || b.t !== "picture") return; const w = Math.round(widthOf(app, b) - (b.back && b.back !== "none" ? 28 : 0));
  if (Math.abs((b.pw || 428) - w) < 2) return; b.pw = w;
  loadImage(b.source).then(i => { const r = develop(i, b.crop, w); b.photo = r.canvas.toDataURL("image/png"); b.ratio = r.ratio; touch(); if ($("#page")) paint(); });
}
function say(a, i, quiet) {
  const pick = (what, list, now, hint) => `<select class="word ${list.some(([k]) => k === now) ? "" : "none"}" data-a="${i}" data-w="${what}" aria-label="${hint}">${list.some(([k]) => k === now) ? "" : `<option value="">${hint}</option>`}${list.map(([k, n]) => `<option value="${k}" ${k === now ? "selected" : ""}>${esc(n)}</option>`).join("")}</select>`;
  const verb = pick("do", VERBS.filter(([k]) => !(quiet && OPENS.includes(k)) && (k === a.do || ALONE.includes(k) || targets(k).length)), a.do, "do"), n = `<input class="word" data-a="${i}" data-w="n" type="number" inputmode="numeric" value="${Number(a.n) || 0}" aria-label="Number">`;
  const to = ALONE.includes(a.do) ? "" : pick("to", a.do === "page" ? [...targets("page"), ["+", "A new page"]] : targets(a.do), a.to, "choose");
  const text = { add: `${verb} ${n} to ${to}`, take: `${verb} ${n} from ${to}`, set: `${verb} ${to} to ${n}`, clear: `${verb} with ${to}`, today: `${verb} for ${to}`, say: `${verb} <input class="word long" data-a="${i}" data-w="text" value="${esc(a.text)}" maxlength="120" aria-label="Message">` }[a.do] || `${verb} ${to}`;
  return `<div class="say"><p>${text}</p><button class="round" data-x="${i}" aria-label="Remove">${ui("x")}</button></div>`;
}

function wire(f, b, i) {
  const el = $("#f" + i), set = v => edit(() => { b[f.k] = v; }), again = () => now === "guide" ? guide(step) : editor(true), undoable = () => { const u = $("#undo"); if (u) u.disabled = false; };
  if (!el) return;
  if (f.kind === "rows") {
    const read = () => [...el.querySelectorAll(".one")].map(o => lineOf([...o.querySelectorAll("input")].map(i => i.value)));
    const save = (lines, what) => edit(() => { b[f.k] = lines.join("\n"); }, what), plus = () => { const l = read(); if (l.length >= 60) return toast("That is as long as a list can be"); save([...l, ""]); again(); const at = document.querySelectorAll(`#${el.id} .one`); at[at.length - 1].querySelector("input").focus(); };
    el.querySelectorAll("input").forEach(x => { x.oninput = () => { save(read(), b.id + f.k); paint(); undoable(); }; x.onkeydown = e => { if (e.key !== "Enter") return; e.preventDefault(); const l = [...el.querySelectorAll("input")], to = l[l.indexOf(x) + 1]; to ? to.focus() : x.value.trim() && plus(); }; });
    el.querySelectorAll("[data-cut]").forEach(x => x.onclick = () => { const l = read(); l.splice(x.dataset.cut, 1); save(l.length ? l : [""]); again(); });
    el.querySelector("[data-new]").onclick = plus;
  }
  if (["text", "date", "long"].includes(f.kind)) {
    el.oninput = () => { const old = b.name || ""; edit(() => {
      b[f.k] = el.value;
      if ((COUNTS.includes(b.t) || b.t === "number") && f.k === "name" && old.trim()) every(app, x => { for (const k of ["text", "list"]) if (x[k]) x[k] = x[k].replaceAll(`{${old}}`, `{${el.value}}`); });
    }, b.id + f.k); paint(); undoable(); };
    el.parentElement.querySelectorAll("[data-n]").forEach(c => c.onclick = () => { el.setRangeText(`{${c.dataset.n}}`, el.selectionStart, el.selectionEnd, "end"); el.oninput(); el.focus(); });
  }
  if (f.kind === "seg") el.querySelectorAll("button").forEach(x => x.onclick = () => { edit(() => { b[f.k] = x.dataset.v; if (b.t === "counter" && ["icons", "ring"].includes(x.dataset.v) && !b.goal) b.goal = x.dataset.v === "ring" ? 10 : 5; if (["first", "sides"].includes(f.k) && b.id) kept.mem[app.id] && delete kept.mem[app.id].v[b.id]; }); again(); });
  if (f.kind === "switch") el.onclick = () => { set(!b[f.k]); if (["on"].includes(f.k) && kept.mem[app.id]) delete kept.mem[app.id].v[b.id]; again(); };
  if (f.kind === "num") {
    const box = el.querySelector("input"), top = () => f.top || (f.k === "goal" && b.show === "icons" ? 20 : 99999), low = f.low ?? (f.k === "step" ? 1 : 0);
    const go = v => { edit(() => { const old = b[f.k]; b[f.k] = Math.min(top(), Math.max(low, Math.round(Number(v) || 0))); if (f.k === "goal" && old) every(app, x => { if (x.if?.of === b.id && x.if.n === old) x.if.n = b.goal; }); if (f.k === "start" || b.t === "dice") kept.mem[app.id] && delete kept.mem[app.id].v[b.id]; }, b.id + f.k); paint(); undoable(); };
    el.querySelectorAll("button").forEach(x => x.onclick = () => { go((Number(b[f.k]) || 0) + Number(x.dataset.by)); box.value = b[f.k]; });
    box.oninput = () => go(box.value); box.onchange = () => { box.value = b[f.k] ?? low; }; box.onfocus = () => box.select();
  }
  if (f.kind === "icon") wireIcons(el, (n, first) => { edit(() => { first?.(); b[f.k] = n; if (b.t === "picture") { delete b.photo; delete b.source; } }); paint(); undoable(); }, again);
  if (f.kind === "photo") {
    const whole = !b.t, crop = (source, old) => cropper({ source, crop: old, w: whole ? PAGE.w : Math.round(widthOf(app, b) - (b.back && b.back !== "none" ? 28 : 0)), fixed: whole ? 5 / 3 : undefined, name: whole ? "Behind the page" : "Photo", done: r => { edit(() => { Object.assign(b, r); if (!whole) b.pw = Math.round(widthOf(app, b) - (b.back && b.back !== "none" ? 28 : 0)); }); again(); } });
    el.onclick = () => choosePhoto(source => crop(source));
    const c = $(`#f${i}c`), x = $(`#f${i}x`); if (c) c.onclick = () => crop(b.source || b.photo, b.crop);
    if (x) x.onclick = () => { edit(() => { for (const k of ["photo", "ratio", "source", "crop", "pw"]) delete b[k]; }); again(); };
  }
  if (f.kind === "which") el.onchange = () => { set(el.value); again(); };
  if (f.kind === "if") {
    el.querySelectorAll("button").forEach(x => x.onclick = () => { edit(() => { if (x.dataset.v) b.if ||= { of: targets("count").find(([k]) => k !== b.id)[0], is: "more", n: 1 }; else delete b.if; }); again(); });
    el.parentElement.querySelectorAll("[data-c]").forEach(x => x.onchange = () => { edit(() => { b.if[x.dataset.c] = x.dataset.c === "n" ? Math.max(0, Math.round(Number(x.value) || 0)) : x.value; if (x.dataset.c === "of") Object.assign(b.if, { is: "more", n: 1 }); }); again(); });
  }
  if (f.kind === "does") {
    const more = $(`#f${i}add`);
    if (more) more.onclick = () => { choosing = b.id; others = false; again(); };
    el.querySelectorAll("[data-act]").forEach(x => x.onclick = () => {
      const k = x.dataset.act; if (!k) { others = true; return again(); }
      let made = false; edit(() => { const a = { do: k }; if (k === "page") { const other = app.pages.find(p => p.id !== page().id); made = !other; a.to = (other || addPage()).id; } else if (!ALONE.includes(k)) a.to = targets(k)[0][0]; if (["add", "take"].includes(k)) a.n = 1; if (k === "set") a.n = 0; if (k === "say") a.text = "Well done"; (b.does ||= []).push(a); });
      choosing = ""; others = false; again(); if (made) toast("There is a new page for it, at the bottom left");
    });
    el.querySelectorAll("[data-x]").forEach(x => x.onclick = () => { edit(() => b.does.splice(x.dataset.x, 1)); again(); });
    el.querySelectorAll("[data-w]").forEach(x => x.onchange = () => { edit(() => {
      const a = b.does[x.dataset.a];
      if (x.dataset.w === "do") { a.do = x.value; delete a.to; delete a.n; delete a.text; const t = targets(a.do)[0]; if (t && !ALONE.includes(a.do)) a.to = t[0]; if (["add", "take", "set"].includes(a.do)) a.n = a.do === "set" ? 0 : 1; if (a.do === "say") a.text = "Well done"; }
      else if (x.dataset.w === "n") a.n = Math.min(99999, Math.max(0, Math.round(Number(x.value) || 0)));
      else if (x.dataset.w === "text") a.text = x.value;
      else a.to = x.value === "+" ? addPage().id : x.value;
    }); again(); });
  }
}

// ---- Try ----
function run() {
  where("try");
  const mem = memoryOf(app); delete mem.say; delete mem.back; enter(app, mem, app.pages[0].id); let hits = [], swiped = 0;
  view.innerHTML = `<div class="bar"><button class="round" id="back" aria-label="Back to the editor">${ui("caret-left")}</button><div class="name" style="display:grid;place-items:center">${esc(app.name)}</div><button class="round" id="fresh" aria-label="Start over">${ui("arrow-counter-clockwise")}</button><button class="round" id="dark" aria-label="Dark page">${ui(dark ? "sun" : "moon")}</button></div>
    <div class="try"><div class="x4 ${dark ? "dark" : ""}"><canvas aria-label="The app on the reader"></canvas><button class="pad" aria-label="Home key"></button></div></div>
    <div class="under"><button class="pill" id="change">Change it</button><button class="pill on" id="send">Send to Xteink</button></div>`;
  const x4 = $(".x4"), cv = x4.querySelector("canvas");
  const draw = flash => { hits = drawPage(cv, app, mem, app.pages.find(p => p.id === mem.page) || app.pages[0], Math.max(1, SHARP * cv.clientWidth / PAGE.w), dark); if (saved.has(app.id)) keep(); if (flash) { x4.classList.remove("flash"); void x4.offsetWidth; x4.classList.add("flash"); } };
  const turn = by => { const to = app.pages[app.pages.findIndex(p => p.id === mem.page) + by]; if (app.look?.swipe && to && !mem.say) { enter(app, mem, to.id); draw(true); return true; } };
  let from = 0; cv.onpointerdown = e => { from = e.clientX; cv.setPointerCapture(e.pointerId); }; cv.onpointerup = e => { const far = e.clientX - from; if (Math.abs(far) > 50 && turn(far < 0 ? 1 : -1)) swiped = Date.now(); };
  cv.onclick = e => {
    if (Date.now() - swiped < 250) return;
    const r = cv.getBoundingClientRect(), x = (e.clientX - r.left) / r.width * PAGE.w, y = (e.clientY - r.top) / r.height * PAGE.h;
    const hit = hits.findLast(h => x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h); if (!hit) return;
    const what = hit.go(x, y);
    if (what && what.ask) return write(what.ask, what);
    draw(what === "page");
  };
  function write(b, how) {
    const box = document.createElement("form"); box.className = "ask";
    box.innerHTML = `<label for="said" class="quiet">The reader shows its own keyboard here</label><input class="input" id="said" ${how.number ? `inputmode="numeric" type="number"` : ""} value="${esc(how.was ?? mem.v[b.id])}" maxlength="240" autocomplete="off" style="background:var(--ink)"><button class="pill on wide">Done</button>`;
    box.onsubmit = e => { e.preventDefault(); const s = $("#said").value; if (how.put) how.put(s); else mem.v[b.id] = s; box.remove(); draw(); };
    $("#phone").append(box); $("#said").focus(); if (how.number) $("#said").select();
  }
  $("#back").onclick = () => { $(".ask")?.remove(); editor(); }; $("#change").onclick = $("#back").onclick; x4.querySelector(".pad").onclick = () => { delete mem.say; enter(app, mem, app.pages[0].id); draw(true); };
  $("#dark").onclick = () => { dark = !dark; x4.classList.toggle("dark", dark); draw(); $("#dark").innerHTML = ui(dark ? "sun" : "moon"); };
  $("#fresh").onclick = () => { kept.mem[app.id] = undefined; run(); }; $("#send").onclick = ship;
  draw();
  onPhotoTry = () => draw();
}
let onPhotoTry = () => {};

// ---- Send ----
/** What goes to the reader's card, in /plugins/<folder>/. The player (app.bin) is the same file for every app. */
function pack(a) {
  // The first name stays the name of the folder: renamed and sent again it is still the same app.
  const folder = a.folder ||= "my-" + (a.name.toLowerCase().normalize("NFD").replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "").slice(0, 20) || "app") + "-" + a.id.slice(-4);
  const copy = JSON.parse(JSON.stringify(a)), pictures = []; for (const k of ["sent", "asks", "rev", "folder"]) delete copy[k];
  const take = o => { for (const k of ["source", "crop", "pw"]) delete o[k]; if (o.photo) { const name = `photo${pictures.length + 1}.png`; pictures.push({ name, base64: o.photo.split(",")[1] }); o.photo = name; } };
  const used = JSON.stringify([copy.icon, copy.pages.map(p => p.blocks.map(b => b.icon))]); for (const k in copy.icons || {}) if (!used.includes("own:" + k)) delete copy.icons[k];
  copy.pages.forEach(p => { take(p); p.blocks.forEach(take); }); Object.values(copy.icons || {}).forEach(take);
  return { folder, manifest: { title: a.name, description: a.about || "Made with the app creator", id: "local.xteink.made." + a.id, version: "1.0.0" }, app: copy, pictures };
}
window.packApp = pack;
/** For a friend: everything but the original photos, which show more than what was cropped. */
function gift(a) {
  const copy = JSON.parse(JSON.stringify(a)), bare = o => { for (const k of ["source", "crop", "pw"]) delete o[k]; };
  for (const k of ["sent", "asks", "rev", "folder"]) delete copy[k]; copy.pages.forEach(p => { bare(p); p.blocks.forEach(bare); });
  return { xteink: "app", v: 1, app: copy };
}
/** A file from someone else. Only what the creator knows itself is taken over; throws when it is something else. */
function unwrap(file) {
  const from = file?.xteink === "app" && file.app, text = (v, n = 6000) => ["string", "number"].includes(typeof v) ? String(v).slice(0, n) : "";
  if (!from || !Array.isArray(from.pages) || !from.pages.length || from.pages.length > 40) throw Error("This is not an app for the Xteink");
  const photo = v => typeof v === "string" && v.length < 3e6 && /^data:image\/(png|jpeg);base64,[A-Za-z0-9+/=]+$/.test(v) ? v : undefined;
  const icons = {}, names = {}; for (const [k, v] of Object.entries(from.icons || {}).slice(0, 60)) if (photo(v?.photo)) { names["own:" + k] = "own:" + newId(); icons[names["own:" + k].slice(4)] = { photo: v.photo }; }
  const icon = v => names[v] || (typeof v === "string" && Object.hasOwn(GLYPHS, v) ? v : undefined);
  const does = l => (Array.isArray(l) ? l : []).slice(0, 5).filter(a => VERBS.some(([k]) => k === a?.do)).map(a => ({ do: a.do, ...(a.to ? { to: text(a.to, 40) } : {}), ...(a.n !== undefined ? { n: Math.min(99999, Math.max(0, Number(a.n) || 0)) } : {}), ...(a.text ? { text: text(a.text, 120) } : {}) }));
  const block = b => {
    if (!Object.hasOwn(KIND, b?.t)) throw Error("This app was made with a newer version. Update the Xteink app first");
    const own = { id: text(b.id, 40) || newId(), t: b.t }, kind = KIND[b.t];
    for (const k of new Set([...Object.keys(kind.make), ...kind.ask.map(f => f.k), "wide", "back"])) {
      const v = b[k]; if (["does", "photo", "icon"].includes(k) || v === undefined || v === null) continue;
      if (typeof v === "boolean" || typeof v === "number" && Number.isFinite(v)) own[k] = v; else if (typeof v === "string") own[k] = text(v);
    }
    if (b.does) own.does = does(b.does); if (icon(b.icon)) own.icon = icon(b.icon); else if (kind.make.icon) own.icon = "star";
    if (photo(b.photo)) { own.photo = b.photo; own.ratio = Math.min(1.7, Math.max(.2, Number(b.ratio) || .75)); }
    if (b.if) own.if = { of: text(b.if.of, 40), is: ["more", "less", "just"].includes(b.if.is) ? b.if.is : "more", n: Number(b.if.n) || 0 };
    return own;
  };
  const look = {}; for (const f of STYLE) { const v = from.look?.[f.k]; if (f.kind === "switch" ? v === true : f.of.some(([k]) => k === v)) look[f.k] = v; }
  return { ...copyApp({ name: text(from.name, 24) || "My app", icon: icon(from.icon) || "star", about: text(from.about, 50), look, pages: from.pages.map((p, i) => ({ id: text(p?.id, 40) || newId(), name: text(p?.name, 24) || "Page " + (i + 1), ...(photo(p?.photo) ? { photo: p.photo } : {}), ...(p?.does ? { does: does(p.does) } : {}), blocks: (Array.isArray(p?.blocks) ? p.blocks : []).slice(0, 60).map(block) })) }), icons };
}
const nap = ms => new Promise(r => setTimeout(r, ms));
/** Hands the app over and follows it until the reader has confirmed every file. */
let going = null;
async function send(a) {
  const ticket = newId(), rev = a.rev || 0; going = { a, part: 0 }; keep(a);
  const parcel = JSON.stringify(pack(a)); flush(); post({ send: parcel, id: a.id, rev, ticket });
  let now, quiet = 0;
  while (true) {
    await nap(350);
    try { now = await (await fetch("/made?state=" + ticket)).json(); quiet = 0; } catch { now = null; }
    if (!now?.state) { if (++quiet > 14) { now = { state: "failed", why: "The app does not answer. Go back and open this again" }; break; } continue; }
    if (now.state !== "sending") break;
    going.part = now.part || 0; const bar = $(".face output i"); if (bar && app === a) bar.style.width = going.part * 100 + "%";
  }
  going = null; const good = now.state === "there"; if (good && (a.rev || 0) === rev) a.sent = true;
  if (location.hash === "#send" && app === a) ship();
  toast(good ? `${a.name} is on your Xteink` : now.why || "That did not work. Try again");
}
function ship() {
  where("send"); const busy = going?.a === app;
  view.innerHTML = `<div class="bar"><button class="round" id="back" aria-label="Back to the editor">${ui("caret-left")}</button><div class="name"></div><button class="round" id="bin" aria-label="Delete this app">${ui("trash")}</button></div>
    <div class="scroll ship"><div class="face"><div class="mark" id="mark">${drawing(app.icon)}</div><p class="quiet" id="state">${busy ? "Sending" : app.sent ? "On your Xteink" : "Not on your Xteink yet"}</p><output ${busy ? "" : "hidden"}><i style="width:${busy ? going.part * 100 : 0}%"></i></output></div>
      <div class="field"><label for="aname">Name</label><input class="input" id="aname" value="${esc(app.name)}" maxlength="24" autocomplete="off"></div>
      <div class="field"><label for="aabout">What it does, if you like</label><input class="input" id="aabout" value="${esc(app.about)}" maxlength="50" placeholder="One short line" autocomplete="off"></div>
      <div class="field"><span class="label">Picture</span>${icons("aicon", app.icon)}</div>
      <button class="pill on wide" id="go" ${going ? "disabled" : ""}>${app.sent ? "Send again" : "Send to Xteink"}</button><p class="quiet note">Your reader opens made apps after a later reader update. You can send them now.</p><button class="pill wide" id="share">${ui("share-network")}Give it to a friend</button></div>`;
  $("#back").onclick = () => editor();
  $("#aname").oninput = e => { app.name = e.target.value || "My app"; touch(); }; $("#aabout").oninput = e => { app.about = e.target.value; touch(); };
  wireIcons($("#aicon"), (n, first) => { first?.(); app.icon = n; touch(); $("#mark").innerHTML = drawing(app.icon); }, ship);
  $("#go").onclick = () => { send(app); ship(); };
  $("#share").onclick = () => post({ share: JSON.stringify(gift(app)), name: app.name });
  $("#bin").onclick = e => { const b = e.currentTarget; if (!b.dataset.sure) { b.dataset.sure = 1; b.style.color = "var(--coral)"; toast(app.sent ? "Tap the bin again to delete it from this phone. The one on your reader stays" : "Tap the bin again to delete this app"); setTimeout(() => { b.style.color = ""; delete b.dataset.sure; }, 3500); return; } drop(app); app = null; make(); };
}

// ---- Opening ----
let now = "";
/** The address always names the app and the screen, so a page that iOS closed in the background comes back where it was. */
function where(name) {
  now = name; $("#toast").classList.remove("on"); $(".ask")?.remove(); $(".crop")?.remove();
  const at = app && name !== "start" && (saved.has(app.id) || unsaved.has(app)) ? `?app=${app.id}&sent=${app.sent ? 1 : 0}` : "?new=1"; try { history.replaceState(null, "", at + "#" + name); } catch {}
}
function show(s) {
  if (s === "make") return make(); if (s === "start") return start();
  if (!app) { app = copyApp(TEMPLATES[0]); kept.apps.push(app); } pageId ||= app.pages[0].id;
  if (s === "guide") return guide(0); if (s === "try") return run(); if (s === "send") return ship();
  picked = null; everything = false; tray = ["add", "style"].includes(s) ? s : ""; editor();
}
async function begin() {
  const q = new URLSearchParams(location.search), at = location.hash.slice(1);
  const get = async what => { const r = await fetch("/made?" + what); if (!r.ok) throw Error(); return r.json(); };
  try {
    if (q.get("app")) {
      const got = await get("app=" + encodeURIComponent(q.get("app"))), a = got.app; a.sent = q.get("sent") === "1"; kept.apps.push(a); if (got.mem) kept.mem[a.id] = got.mem; saved.add(a.id); open(a);
      if (at === "try") run(); if (at === "send") ship(); return;
    }
    if (q.get("incoming")) {
      const file = await get("incoming=1").catch(() => ({}));
      const a = unwrap(file); kept.apps.unshift(a); open(a); keep(); run(); return toast("This is your own copy. Change it as you like");
    }
    if (q.get("demo")) { const a = copyApp(TEMPLATES.find(t => t.name === q.get("demo")) || TEMPLATES[0]); kept.apps.push(a); open(a); return show(q.get("show") || "edit"); }
  } catch (e) { start(); return toast(q.get("incoming") ? e.message : "This app could not be opened"); }
  start();
}
let sized;
addEventListener("resize", () => { clearTimeout(sized); sized = setTimeout(() => {
  if ($(".crop") || /INPUT|TEXTAREA|SELECT/.test(document.activeElement?.tagName) && now !== "guide") return;  // the keyboard came up
  if (now === "edit") editor(true); if (now === "try") onPhotoTry(); if (now === "guide") guidePaint();
}, 150); });
Promise.all([document.fonts.load('400 27px Reader'), document.fonts.load('700 27px Reader'), document.fonts.load('400 17px Jost')]).catch(() => {}).then(begin).finally(() => post({ ready: true }));
window.creator = { show, sample, gift, unwrap, flush, get app() { return app; }, kept };
}
