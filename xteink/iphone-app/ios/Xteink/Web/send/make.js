// One tool, filling the page. make.html?tool=lyric
import { $, el, press, post, say, ask } from "./base.js";
import { TOOLS, Pen, ink, setToday, W, H } from "./play.js";
import { IDEAS, STUDIO } from "./ideas.js";

const DAYS = 30, DAILY = new Set(["month", "count", "year", "life", "boost"]);  // these change by themselves from one day to the next
export const ALL = [...IDEAS, STUDIO, ...TOOLS.filter(t => t.draw)];
const store = { get(k, or) { try { return JSON.parse(localStorage.getItem(k)) ?? or; } catch { return or; } }, set(k, v) { try { localStorage.setItem(k, JSON.stringify(v)); } catch { /* full */ } } };
const asked = new URLSearchParams(location.search), id = asked.get("tool"), t = ALL.find(x => x.id === id);

if (/^[0-9a-f]{6}$/.test(asked.get("tint"))) document.documentElement.style.setProperty("--tint", "#" + asked.get("tint"));

export const fresh = t => Object.fromEntries(t.fields.map(f => [f.k, f.value ?? ""]));
const png = canvas => new Promise(r => canvas.toBlob(r, "image/png"));
const base64 = blob => new Promise(r => { const f = new FileReader(); f.onload = () => r(f.result.split(",")[1]); f.readAsDataURL(blob); });

async function open() {
  await Promise.all([400, 500, 600].map(w => document.fonts.load(`${w} 40px Jost`)));
  const v = { ...fresh(t), ...store.get("tool." + t.id, {}) }, m = {}, canvas = el("canvas", { width: W, height: H }), form = el("div", { className: "form" }), sheet = el("div", { className: "sheet" + (t.strokes ? " big" : "") }, canvas); let pen, texts = [];
  canvas.setAttribute("role", "img"); canvas.setAttribute("aria-label", `${t.name}, as the reader will show it`);
  const paint = () => { pen = new Pen(canvas); t.draw(pen, v, m); canvas.classList.toggle("through", !!t.clear?.(v)); store.set("tool." + t.id, v); };
  let due = 0; const soon = () => { if (!due) due = requestAnimationFrame(() => { due = 0; paint(); }); };
  for (const f of t.fields) form.append(entry(f, v, m, soon, texts));
  const sync = () => texts.forEach(([i, k]) => { if (i.value !== String(v[k])) i.value = v[k]; });

  form.append(el("div", { className: "two" }, ...[t.action || []].flat().map(a => el("button", { className: "wide", textContent: a.label, onclick: e => {
    if (!a.turn || matchMedia("(prefers-reduced-motion: reduce)").matches) { a.does(v); sync(); return paint(); }
    const b = e.currentTarget, from = performance.now(); let done = false; b.disabled = true;
    const spin = at => { const k = Math.min(1, (at - from) / 1100); if (k > .55 && !done) { done = true; a.does(v); } m.turn = Math.cos(k * Math.PI * 6 * (2 - k)); if (k < 1) requestAnimationFrame(spin); else { m.turn = 1; b.disabled = false; } paint(); }; requestAnimationFrame(spin);
  } }))));
  if (t.mine) { const b = el("button", { className: "wide", textContent: "Get the latest from the reader", onclick: async () => { b.disabled = true; b.textContent = "Asking the reader"; try { m.mine = await ask("/mine", {}); paint(); say("Up to date"); } catch (e) { say(e.message); } b.disabled = false; b.textContent = "Get the latest from the reader"; } }); form.append(b); }
  if (t.note) form.append(el("p", { className: "note", textContent: t.note }));

  const sleep = toggle("Show it when the reader sleeps", "", store.get("sleepscreen", true), on => store.set("sleepscreen", on)); form.append(sleep.row);
  if (t.daily || DAILY.has(t.id)) {
    const now = await ask("/daily").catch(() => ({})), mine = now.id === t.id, day = toggle("A new one every day", mine ? until(now) : "It becomes the sleep screen each morning.", mine, async on => {
      day.box.disabled = true;
      try { const r = on ? await every(v, m, day.small) : await ask("/daily", {}); day.small.textContent = on ? until(r) : "Off"; if (on) say("The first one is on its way"); } catch (e) { day.box.checked = !on; say(e.message); }
      day.box.disabled = false;
    }); form.append(day.row);
  }
  form.append(el("button", { className: "wide", textContent: "Share or save the picture", onclick: async () => post({ share: await base64(await png(canvas)), name: t.name }) }));

  canvas.onclick = e => { const r = canvas.getBoundingClientRect(), x = (e.clientX - r.left) * W / r.width, y = (e.clientY - r.top) * H / r.height, h = pen?.hits.find(h => x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h); if (h) { h.does(); paint(); } };
  if (t.strokes) brush(canvas, v, () => pen, paint);
  if (t.drag) drag(canvas, v, soon);
  $("page").replaceChildren(sheet, form);
  $("go").onclick = async () => {
    $("go").disabled = true;
    try { await ask(`/add?name=${encodeURIComponent(t.name + ".png")}&plain=1&auto=1${sleep.box.checked ? "&sleep=1" : ""}${t.clear?.(v) ? "&clear=1" : ""}`, await png(canvas), true); post({ sent: true }); say("On its way to the reader"); } catch (e) { say(e.message); }
    $("go").disabled = false;
  };
  paint();
  try { if (t.mine) m.mine = await ask("/mine"); if (t.load) await t.load(m); paint(); } catch { /* shown as empty */ }
}

const until = d => d.until ? `On. Made up to ${new Date(d.until + "T12:00").toLocaleDateString("en", { day: "numeric", month: "long" })}; open this again for more.` : "On";
function toggle(text, under, on, does) {
  const box = el("input", { type: "checkbox", checked: on, onchange: () => does(box.checked) }), small = el("small", { textContent: under }); box.setAttribute("role", "switch");
  return { box, small, row: el("label", { className: "row" }, el("span", {}, text, small), box) };
}

// All pictures for the coming days are drawn now, so that the app only has to send one of them each morning.
export async function every(v, m, tell) {
  const days = [], c = el("canvas", { width: W, height: H }), start = new Date();
  try {
    for (let i = 0; i < DAYS; i++) {
      const d = new Date(start.getFullYear(), start.getMonth(), start.getDate() + i, 12); setToday(d); if (tell) tell.textContent = `Drawing ${i + 1} of ${DAYS}`;
      const own = { ...v }; if (t.id === "boost" && !own.own) own.n = (Number(v.n) || 0) + i; if (t.id === "month") own.month = `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, "0")}`; if (t.id === "year") own.year = String(d.getFullYear());
      if (t.load) {  // the website is asked slowly; when it has had enough, the days so far will do
        const have = () => m.days?.[`${d.getMonth() + 1}/${d.getDate()}`]?.length;
        for (let n = 0; n < 3 && !have(); n++) { if (i || n) await new Promise(r => setTimeout(r, n ? 4000 : 350)); await t.load(m).catch(() => {}); }
        if (!have()) { if (days.length > 2) break; throw Error("Wikipedia did not answer. Try again later."); }
      }
      t.draw(new Pen(c), own, m); days.push({ day: `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, "0")}-${String(d.getDate()).padStart(2, "0")}`, png: await base64(await png(c)) });
    }
  } finally { setToday(new Date()); }
  return ask("/daily", { id: t.id, name: t.name, days });
}

function entry(f, v, m, paint, texts) {
  if (f.type === "pick") { const box = el("div", { className: "picks" }), set = o => { v[f.k] = o; for (const b of box.children) press(b, "pressed", b.textContent === o); paint(); }; box.append(...f.options.map(o => press(el("button", { type: "button", className: "chip", textContent: o, onclick: () => set(o) }), "pressed", o === v[f.k]))); return el("fieldset", {}, el("legend", { textContent: f.label, style: "margin-bottom:7px" }), box); }
  if (f.type === "photo") {
    const pick = el("input", { type: "file", accept: "image/*", hidden: true }), b = el("button", { type: "button", className: "wide", textContent: "Choose a photo", onclick: () => pick.click() }), off = el("button", { type: "button", className: "wide", textContent: "Without", hidden: true, onclick: () => { m.photo = null; off.hidden = true; b.textContent = "Choose a photo"; paint(); } });
    pick.onchange = async () => { const file = pick.files[0]; pick.value = ""; if (!file) return; try { m.photo = await photo(file); v.x = v.y = 0; off.hidden = false; b.textContent = "Another photo"; paint(); } catch { say("This photo cannot be opened. JPG, PNG and HEIC work."); } }; return el("div", { className: "two" }, pick, b, off);
  }
  if (f.type === "range") { const i = el("input", { type: "range", min: f.min, max: f.max, value: v[f.k], oninput: () => { v[f.k] = Number(i.value); paint(); } }); texts.push([i, f.k]); return el("label", {}, f.label, i); }
  const i = el(f.type === "area" ? "textarea" : "input", { value: v[f.k], oninput: () => { v[f.k] = i.value; paint(); } }); if (f.type && f.type !== "area") i.type = f.type; if (f.type === "number") i.inputMode = "numeric"; texts.push([i, f.k]); return el("label", {}, f.label, i);
}
// Large photos are made smaller first: the phone would run out of room while they are moved about.
async function photo(file) {
  const im = await createImageBitmap(file, { imageOrientation: "from-image" }), k = Math.min(1, 1800 / Math.max(im.width, im.height)); if (k === 1) return im;
  const c = el("canvas", { width: Math.round(im.width * k), height: Math.round(im.height * k) }), q = c.getContext("2d"); q.imageSmoothingQuality = "high"; q.drawImage(im, 0, 0, c.width, c.height); im.close?.(); return c;
}
function drag(canvas, v, paint) {
  let last = null; canvas.style.touchAction = "none"; canvas.onpointerdown = e => { canvas.setPointerCapture(e.pointerId); last = e; };
  canvas.onpointermove = e => { if (!last) return; const k = W / canvas.getBoundingClientRect().width; v.x = (v.x || 0) + (e.clientX - last.clientX) * k; v.y = (v.y || 0) + (e.clientY - last.clientY) * k; last = e; paint(); }; canvas.onpointerup = canvas.onpointercancel = () => { last = null; };
}
function brush(canvas, v, pen, paint) {
  let s = null, at = 0, wide = 0; canvas.style.touchAction = "none"; const colour = () => v.paper === "Night" ? "#fff" : "#000";
  const point = e => {
    const r = canvas.getBoundingClientRect(), x = Math.round((e.clientX - r.left) * W / r.width), y = Math.round((e.clientY - r.top) * H / r.height), n = s.p.length, d = n ? Math.hypot(x - s.p[n - 3], y - s.p[n - 2]) : 0; if (n && d < 3 || n > 9000) return;
    const speed = n ? d / Math.max(1, e.timeStamp - at) : 0, want = e.pointerType === "pen" && e.pressure ? .3 + 1.2 * e.pressure : v.brush === "Firm" ? 1 : Math.max(.35, 1.25 - speed * .3); at = e.timeStamp; wide = n ? wide + (want - wide) * .3 : v.brush === "Soft" ? .45 : want; s.p.push(x, y, Math.round(wide * 100) / 100); if (n) ink(pen(), s, colour(), n / 3);
  };
  canvas.onpointerdown = e => { if (e.button) return; e.preventDefault(); canvas.setPointerCapture(e.pointerId); s = { b: v.brush, s: v.size, p: [] }; point(e); };
  canvas.onpointermove = e => { if (s) for (const c of e.getCoalescedEvents?.().length ? e.getCoalescedEvents() : [e]) point(c); };
  canvas.onpointerup = canvas.onpointercancel = () => { if (!s) return; const q = s.p; if (s.b === "Soft") [.2, .45, .7, .88].forEach((k, i) => { const j = q.length - 1 - i * 3; if (j > 5) q[j] = Math.round(q[j] * k * 100) / 100; }); v.strokes = [...(v.strokes || []), s]; s = null; paint(); };
}

if (t) open(); else if (id) { $("deal").hidden = true; $("page").append(el("p", { className: "empty", textContent: "This tool is not in this version of the app." })); }
