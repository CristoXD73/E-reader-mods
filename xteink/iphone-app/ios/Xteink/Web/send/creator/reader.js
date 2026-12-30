// Draws and runs an app as the reader does: 480 x 800, black on white, four greys.
// The same rules are meant for the player on the reader, so what you see here is what you get there.
const PAGE = { w: 480, h: 800 };
const INK = "#000", PAPER = "#fff", GREY = "#9a9a9a", PALE = "#d6d6d6";
const SIZES = { s: 21, m: 27, l: 34, xl: 46 };  // pixels; 10, 13, 16 and 22 points on the reader

/** How the whole app looks. LOOK is the one being drawn right now; env() sets it. */
let LOOK = { round: 99, line: 3 };
function lookOf(app) {
  const l = app.look || {}, head = l.head ? 56 : 0, foot = l.foot ? 34 : 0, edge = l.edge && l.edge !== "none" ? 8 : 0;
  const side = { tight: 18, airy: 38 }[l.room] || 26, gap = { tight: 12, airy: 26 }[l.room] || 18;
  return { round: { soft: 12, square: 0 }[l.corner] ?? 99, line: { thin: 2, thick: 5 }[l.line] || 3, side: side + edge, top: side + edge + head, bottom: side + edge + foot, gap, inner: PAGE.w - 2 * (side + edge) };
}

const Paths = new Map();
const Own = {};  // the user's own drawings: "own:<id>" -> picture
function glyph(c, name, fill, x, y, size, ink = INK) {
  if (Own[name]) {  // a photo as a drawing: an empty one (a glass not drunk yet) is lighter
    const shot = Photos.get(Own[name]); if (!shot) { loadPhoto(Own[name]); return; }
    c.save(); c.beginPath(); c.roundRect(x, y, size, size, Math.min(size * .16, LOOK.round)); c.clip(); c.drawImage(shot, x, y, size, size);
    if (!fill) { c.globalAlpha = .7; c.fillStyle = PAPER; c.fillRect(x, y, size, size); c.globalAlpha = 1; }
    if (LOOK.dark) positive(c, x, y, size, size); c.restore(); return;
  }
  const d = GLYPHS[name] || GLYPHS.star, key = name + fill;
  if (!Paths.has(key)) Paths.set(key, new Path2D(d[fill ? 1 : 0]));
  c.save(); c.translate(x, y); c.scale(size / 256, size / 256); c.fillStyle = ink; c.fill(Paths.get(key)); c.restore();
}
function box(c, x, y, w, h, r, { fill, line, width = LOOK.line } = {}) {
  c.beginPath(); c.roundRect(x, y, w, h, Math.max(0, Math.min(r, h / 2, w / 2, LOOK.round)));
  if (fill) { c.fillStyle = fill; c.fill(); }
  if (line) { c.lineWidth = width; c.strokeStyle = line; c.stroke(); }
}
const font = (px, bold) => `${bold ? 700 : 400} ${px}px Reader, "Noto Sans", sans-serif`;

function wrap(c, text, w) {
  const lines = [];
  for (const part of String(text).split("\n")) {
    let line = "";
    for (let word of part.split(" ")) {
      while (c.measureText(word).width > w && word.length > 1) {  // a word longer than the line is cut
        let n = word.length - 1;
        while (n > 1 && c.measureText(word.slice(0, n)).width > w) n--;
        if (line) { lines.push(line); line = ""; }
        lines.push(word.slice(0, n)); word = word.slice(n);
      }
      const next = line ? line + " " + word : word;
      if (line && c.measureText(next).width > w) { lines.push(line); line = word; } else line = next;
    }
    lines.push(line);
  }
  return lines;
}
/** Text from its top-left corner. Returns its height; with `most` lines, the rest is cut with an ellipsis. */
function words(c, text, x, y, w, px, { bold, align = "left", ink = INK, most = 99, dry } = {}) {
  c.font = font(px, bold);
  let lines = wrap(c, text, w);
  if (lines.length > most) {
    lines = lines.slice(0, most);
    let last = lines[most - 1];
    while (last && c.measureText(last + "…").width > w) last = last.slice(0, -1);
    lines[most - 1] = last.trimEnd() + "…";
  }
  const step = Math.round(px * 1.32);
  if (!dry) {
    c.fillStyle = ink; c.textBaseline = "alphabetic"; c.textAlign = align;
    const at = align === "center" ? x + w / 2 : align === "right" ? x + w : x;
    lines.forEach((line, i) => c.fillText(line, at, Math.round(y + step * i + px * 1.02)));
  }
  return lines.length * step;
}

// ---- What an app remembers -------------------------------------------------------------------------------

const every = (app, f) => app.pages.forEach(p => p.blocks.forEach(b => f(b, p)));
const find = (app, id) => { let hit; every(app, b => { if (b.id === id) hit = b; }); return hit; };
const dayOf = d => new Date(d.getFullYear(), d.getMonth(), d.getDate());
const dayKey = d => `${d.getFullYear()}-${d.getMonth() + 1}-${d.getDate()}`;
function weekKey(d) { const m = dayOf(d); m.setDate(m.getDate() - (m.getDay() + 6) % 7); return dayKey(m); }
const fromISO = s => { const [y, m, d] = String(s || "").split("-").map(Number); return y ? new Date(y, m - 1, d) : null; };

/** A fresh memory, or the old one with the blocks that start again on a new day or week put back. */
function remember(app, old, now = new Date()) {
  const mem = { page: app.pages[0].id, day: dayKey(now), week: weekKey(now), v: {}, h: old?.h || {} };
  if (old && old.day !== mem.day) {  // what each day ended on, for the chart
    const last = {}; every(app, b => { if (COUNTS.includes(b.t)) last[b.id] = valueOf(app, old, b.id); });
    mem.h = Object.fromEntries([...Object.entries(mem.h), [old.day, last]].slice(-14));
  }
  every(app, b => {
    const kept = old && old.v[b.id];
    const over = kept === undefined || (b.again === "day" && old.day !== mem.day) || ((b.again === "week" || b.t === "week") && old.week !== mem.week);
    mem.v[b.id] = over ? begin(b, now) : kept;
  });
  return mem;
}
function begin(b, now) {
  if (b.t === "counter") return b.start || 0;
  if (b.t === "checklist") return {};
  if (b.t === "cards") return { at: 0, turned: false };
  if (b.t === "pick") return b.first === "day" ? Math.floor(Date.UTC(now.getFullYear(), now.getMonth(), now.getDate()) / 864e5) % Math.max(1, listOf(b).length) : -1;
  if (b.t === "note") return "";
  if (["month", "week", "pixels", "bingo"].includes(b.t)) return {};
  if (["basket", "dice"].includes(b.t)) return [];
  if (["mood", "choice"].includes(b.t)) return -1;
  if (b.t === "switch") return b.on ? 1 : 0;
  if (b.t === "board") return Array(9).fill("");
  if (b.t === "quiz") return { at: 0, said: -1, score: 0 };
  return 0;
}
const listOf = b => String(b.list || "").split("\n").map(s => s.trim()).filter(Boolean);
const cardsOf = b => listOf(b).map(s => { const i = s.indexOf("="); return i < 0 ? [s, ""] : [s.slice(0, i).trim(), s.slice(i + 1).trim()]; });

/** Everything that has a number: for texts, rules, bars and the chart. */
const COUNTS = ["counter", "switch", "stars", "scale", "mood", "checklist", "week", "month"];
function valueOf(app, mem, id) {
  if (mem.force && id in mem.force) return mem.force[id];
  const b = find(app, id), v = b && mem.v[id]; if (v === undefined || v === null) return 0;
  if (["checklist", "week"].includes(b.t)) return Object.values(v).filter(Boolean).length;
  if (b.t === "month") { const [y, m] = mem.day.split("-"); return Object.keys(v).filter(k => k.startsWith(`${y}-${m}-`)).length; }
  return b.t === "mood" ? v + 1 : Number(v) || 0;
}
const goalOf = b => Number(b.goal) || { stars: 5, scale: 10, mood: 5, switch: 1, checklist: listOf(b).length, week: listOf(b).length * 7, month: 31 }[b.t] || 0;
/** A small sum: a counter with another counter or a fixed number. */
function calc(app, mem, b) {
  const a = valueOf(app, mem, b.of), z = b.by ? valueOf(app, mem, b.by) : Number(b.n) || 0;
  const r = { plus: a + z, minus: a - z, times: a * z, over: z ? a / z : 0 }[b.op] ?? a;
  return Math.round(r * 100) / 100;
}
/** A block with a rule is only there while the rule is true. */
function shown(app, mem, b) {
  if (!b.if || !find(app, b.if.of)) return true;
  const v = valueOf(app, mem, b.if.of), n = Number(b.if.n) || 0;
  return b.if.is === "less" ? v < n : b.if.is === "just" ? v === n : v >= n;
}

/** {Water} in a text is the number that Water has right now. */
function fillIn(app, mem, text) {
  return String(text ?? "").replace(/\{([^}]+)\}/g, (all, name) => {
    let hit; every(app, b => { if ((COUNTS.includes(b.t) || b.t === "number") && (b.name || "").trim().toLowerCase() === name.trim().toLowerCase()) hit ??= b; });
    return hit ? hit.t === "number" ? calc(app, mem, hit) : valueOf(app, mem, hit.id) : all;
  });
}

// ---- Actions ---------------------------------------------------------------------------------------------

/** Opens a page and does what that page does when it opens. Those actions never open another page. */
function enter(app, mem, id) {
  const p = app.pages.find(p => p.id === id); if (!p) return "part";
  if (mem.page !== id) mem.back = mem.page; mem.page = id;
  for (const a of p.does || []) if (!["page", "back", "random"].includes(a.do)) act(app, mem, a);
  return "page";
}
/** Does one action. Returns "page" when another page is shown, else "part". */
function act(app, mem, a, dice = Math.random) {
  const b = a.to && find(app, a.to);
  if (a.do === "page") { return enter(app, mem, a.to); }
  if (a.do === "back") return mem.back ? enter(app, mem, mem.back) : "part";
  if (a.do === "random") { const l = app.pages.filter(p => p.id !== mem.page); return l.length ? enter(app, mem, l[Math.floor(dice() * l.length)].id) : "part"; }
  if (a.do === "say") { mem.say = fillIn(app, mem, a.text || ""); return "part"; }
  if (!b) return "part";
  if (a.do === "add") mem.v[b.id] = Math.max(0, (mem.v[b.id] || 0) + (Number(a.n) || 0));
  if (a.do === "set") mem.v[b.id] = Math.max(0, Number(a.n) || 0);
  if (a.do === "take") mem.v[b.id] = Math.max(0, (mem.v[b.id] || 0) - (Number(a.n) || 0));
  if (a.do === "flip") mem.v[b.id] = mem.v[b.id] ? 0 : 1;
  if (a.do === "today") { const d = new Date(); mem.v[b.id] = `${d.getFullYear()}-${d.getMonth() + 1}-${d.getDate()}`; }
  if (a.do === "all") mem.v[b.id] = Object.fromEntries(listOf(b).map((_, i) => [i, true]));
  if (a.do === "next") mem.v[b.id] = b.t === "cards" ? { at: ((mem.v[b.id]?.at || 0) + 1) % Math.max(1, listOf(b).length), turned: false } : ((mem.v[b.id] || 0) + 1) % Math.max(1, listOf(b).length);
  if (a.do === "clear") mem.v[b.id] = begin(b, new Date());
  if (a.do === "roll" && b.t === "dice") { const s = b.sides === "coin" ? 2 : Number(b.sides) || 6; mem.v[b.id] = Array.from({ length: Math.min(5, Math.max(1, Number(b.n) || 1)) }, () => 1 + Math.floor(dice() * s)); return "part"; }
  if (a.do === "roll") {
    const n = listOf(b).length, was = mem.v[b.id];
    if (n) { let next = Math.floor(dice() * n); if (n > 1 && next === was) next = (next + 1) % n; mem.v[b.id] = next; }
  }
  return "part";
}

// ---- Blocks ----------------------------------------------------------------------------------------------
// draw(c, b, x, y, w, env) returns the height it takes. env: { app, mem, now, hit(x, y, w, h, action), dry }

const DAYS = "Sunday Monday Tuesday Wednesday Thursday Friday Saturday".split(" ");
const MONTHS = "January February March April May June July August September October November December".split(" ");
const Photos = new Map();

const DRAW = {
  title(c, b, x, y, w, e) {
    let h = words(c, fillIn(e.app, e.mem, b.text) || " ", x, y, w, SIZES[b.size || "xl"], { bold: true, align: b.align, dry: e.dry });
    if (b.rule) { h += 10; if (!e.dry) { c.fillStyle = INK; c.fillRect(x, y + h, w, LOOK.line); } h += 3; }
    return h;
  },
  text(c, b, x, y, w, e) {
    return words(c, fillIn(e.app, e.mem, b.text) || " ", x, y, w, SIZES[b.size || "m"], { bold: b.bold, align: b.align, dry: e.dry });
  },
  line(c, b, x, y, w, e) {
    const h = b.look === "drawing" ? 44 : b.look === "wave" ? 22 : 13; if (e.dry) return h; const at = y + h / 2;
    c.fillStyle = c.strokeStyle = INK;
    if (b.look === "dots") for (let i = 4; i < w; i += 14) { c.beginPath(); c.arc(x + i, at, 2.5, 0, 7); c.fill(); }
    else if (b.look === "dashes") for (let i = 0; i < w; i += 24) c.fillRect(x + i, at - 1.5, Math.min(14, w - i), LOOK.line);
    else if (b.look === "double") { c.fillRect(x, at - 5, w, 2); c.fillRect(x, at + 3, w, 2); }
    else if (b.look === "wave") { c.lineWidth = LOOK.line; c.beginPath(); for (let i = 0; i <= w; i += 2) c.lineTo(x + i, at + Math.sin(i / 9) * 6); c.stroke(); }
    else if (b.look === "drawing") { c.fillRect(x, at - 1.5, w / 2 - 34, LOOK.line); c.fillRect(x + w / 2 + 34, at - 1.5, w / 2 - 34, LOOK.line); glyph(c, b.icon || "star", 1, x + w / 2 - 20, y + 2, 40); }
    else c.fillRect(x, at - 1.5, w, LOOK.line);
    return h;
  },
  space(c, b, x, y, w, e) { return b.size === "fill" ? (e.spare || 0) : { s: 14, m: 44, l: 96 }[b.size || "m"]; },
  picture(c, b, x, y, w, e) {
    if (b.photo) {
      const shot = Photos.get(b.photo);
      const tall = Math.round(w * (b.ratio || 0.75));
      if (!e.dry) { if (shot) { c.drawImage(shot, x, y, w, tall); if (LOOK.dark) positive(c, x, y, w, tall); } else { box(c, x, y, w, tall, 0, { fill: PALE }); loadPhoto(b.photo); } }
      return tall;
    }
    const size = Math.min(w, { s: 64, m: 120, l: 210 }[b.size || "m"]);
    const at = b.align === "left" ? x : b.align === "right" ? x + w - size : x + (w - size) / 2;
    if (!e.dry) glyph(c, b.icon || "star", b.look !== "outline", at, y, size);
    return size;
  },
  button(c, b, x, y, w, e) {
    const h = { s: 54, l: 96 }[b.size] || 68, solid = !b.look || b.look === "solid", top = y + (h - 68) / 2;
    if (e.dry) return h;
    if (b.look !== "plain") box(c, x + 2, y + 2, w - 4, h - 4, 48, solid ? { fill: INK } : { line: INK });
    const text = fillIn(e.app, e.mem, b.text), ink = solid ? PAPER : INK;
    c.font = font(27, true);
    const icon = b.icon ? 40 : 0, room = w - 48 - icon, wide = Math.min(room, c.measureText(text).width);
    if (b.icon) glyph(c, b.icon, true, x + (w - wide - icon) / 2, top + 19, 30, ink);
    words(c, text, x + (w - wide - icon) / 2 + icon, top + 16, wide + 2, 27, { bold: true, ink, most: 1 });
    e.hit(x, y, w, h, () => {
      let far = "part";
      for (const a of b.does || []) if (act(e.app, e.mem, a) === "page") far = "page";
      return far;
    });
    return h;
  },
  counter(c, b, x, y, w, e) {
    const n = e.mem.v[b.id] ?? 0, goal = Number(b.goal) || 0, step = Number(b.step) || 1;
    const set = to => () => { e.mem.v[b.id] = Math.max(0, to); return "part"; };
    if (b.show === "icons" && goal) {
      const across = Math.min(goal, goal === 8 || goal === 4 ? 4 : goal <= 5 ? goal : w < 300 ? 4 : 5), cell = w / across;
      const size = Math.min(cell - 14, 76), row = size + 18, rows = Math.ceil(Math.min(goal, 20) / across);
      const head = 44, h = head + rows * row;
      if (e.dry) return h;
      words(c, b.name, x, y, w - 130, 27, { bold: true, most: 1 });
      words(c, `${n} of ${goal}`, x + w - 130, y, 130, 27, { align: "right", most: 1 });
      for (let i = 0; i < Math.min(goal, 20); i++) {
        const cx = x + (i % across) * cell, cy = y + head + Math.floor(i / across) * row;
        glyph(c, b.icon || "drop", i < n, cx + (cell - size) / 2, cy + 6, size);
        e.hit(cx, cy, cell, row, set(i + 1 === n ? i : i + 1));  // tap the last filled one to take it back
      }
      return h;
    }
    const type = () => b.typed && { ask: b, was: String(n), number: true, put: s => { e.mem.v[b.id] = Math.min(99999, Math.max(0, Math.round(Number(s) || 0))); } };
    if (b.show === "ring") {
      const h = 236, cx = x + w / 2, r = 84, full = Math.min(1, n / (goal || 10)); if (e.dry) return h;
      words(c, b.name, x, y, w, 27, { align: "center", most: 1, bold: true });
      c.lineWidth = 3; c.strokeStyle = INK; for (const q of [r + 9, r - 9]) { c.beginPath(); c.arc(cx, y + 138, q, 0, 7); c.stroke(); }
      if (full) { c.lineWidth = 12; c.beginPath(); c.arc(cx, y + 138, r, -Math.PI / 2, -Math.PI / 2 + full * Math.PI * 2); c.stroke(); }
      middle(c, String(n), cx - 70, y + 78, 140, 112, n > 999 ? 40 : 56, { bold: true }); if (goal) words(c, "of " + goal, cx - 60, y + 172, 120, 19, { align: "center", ink: GREY });
      e.hit(cx - 80, y + 44, 160, 188, () => type() || set(n + step)());
      if (w > 300) for (const [bx, sign] of [[x + 4, -1], [x + w - 68, 1]]) { box(c, bx + 2, y + 108, 60, 60, 60, { line: INK }); c.fillStyle = INK; c.fillRect(bx + 19, y + 136, 26, 4); if (sign > 0) c.fillRect(bx + 30, y + 125, 4, 26); e.hit(bx - 4, y + 100, 72, 76, set(n + sign * step)); }
      return h;
    }
    const slim = w < 300, h = slim ? 196 : 150;
    if (e.dry) return h;
    words(c, b.name + (goal ? ` of ${goal}` : ""), x, y, w, 27, { align: "center", most: 1 });
    const big = String(n), px = big.length > 3 ? 62 : 84;
    c.font = font(px, true); c.fillStyle = INK; c.textAlign = "center"; c.textBaseline = "alphabetic";
    c.fillText(big, x + w / 2, y + 118);
    if (b.typed) e.hit(slim ? x : x + 80, y + 36, slim ? w : w - 160, 90, type);
    const r = 64, by = slim ? y + 134 : y + 56, less = slim ? x + w / 2 - r - 10 : x + 4, more = slim ? x + w / 2 + 10 : x + w - r - 4;
    for (const [bx, sign] of [[less, -1], [more, 1]]) {
      box(c, bx + 2, by + 2, r - 4, r - 4, r, { line: INK });
      c.fillStyle = INK; c.fillRect(bx + 19, by + r / 2 - 2, r - 38, 4);
      if (sign > 0) c.fillRect(bx + r / 2 - 2, by + 19, 4, r - 38);
      e.hit(bx - 8, by - 8, r + 16, r + 16, set(n + sign * step));
    }
    return h;
  },
  bar(c, b, x, y, w, e) {
    const of = find(e.app, b.of), goal = of && goalOf(of) || 10, n = of ? valueOf(e.app, e.mem, of.id) : 0, top = b.say ? 40 : 0;
    if (e.dry) return top + 30;
    if (top) { words(c, nameFor(of), x, y, w - 90, 27, { most: 1 }); words(c, Math.round(Math.min(1, n / goal) * 100) + "%", x + w - 90, y, 90, 27, { align: "right", bold: true }); }
    gauge(c, x, y + top, w, n / goal);
    return top + 30;
  },
  checklist(c, b, x, y, w, e) {
    const list = listOf(b), done = e.mem.v[b.id] || {}, row = 58, top = b.count ? 44 : 0;
    if (e.dry) return top + Math.max(1, list.length) * row;
    if (top) { words(c, `${list.filter((_, i) => done[i]).length} of ${list.length} done`, x, y, w, 27, { bold: true }); y += top; }
    if (!list.length) words(c, "Nothing on the list", x, y + 10, w, 27, { ink: GREY });
    list.forEach((name, i) => {
      const top = y + i * row, on = !!done[i];
      if (on) { box(c, x + 1, top + 11, 36, 36, 18, { fill: INK }); tick(c, x, top); }
      else box(c, x + 2.5, top + 12.5, 33, 33, 17, { line: INK });
      words(c, name, x + 52, top + 11, w - 52, 27, { most: 1, ink: on ? GREY : INK });
      e.hit(x, top, w, row, () => { (e.mem.v[b.id] ||= {})[i] = !on; return "part"; });
    });
    return (b.count ? 44 : 0) + list.length * row;
  },
  cards(c, b, x, y, w, e) {
    const list = cardsOf(b), h = b.size === "m" ? 330 : 470, face = h - 84, v = e.mem.v[b.id] || begin(b), at = Math.min(v.at, Math.max(0, list.length - 1));
    if (e.dry) return h;
    box(c, x + 2, y + 2, w - 4, face - 4, 18, { line: INK });
    const [front, back] = list[at] || ["No cards yet", ""], shown = v.turned ? back : front;
    const px = shown.length < 14 && w > 300 ? 46 : 34, tall = words(c, shown, x + 24, 0, w - 48, px, { bold: !v.turned, dry: true, most: 6 });
    words(c, shown, x + 24, y + (face - tall) / 2 - 8, w - 48, px, { bold: !v.turned, align: "center", most: 6 });
    words(c, v.turned ? front : "Tap to turn", x + 24, y + face - 50, w - 48, 21, { align: "center", ink: GREY, most: 1 });
    e.hit(x, y, w, face, () => { e.mem.v[b.id] = { at, turned: !v.turned }; return "part"; });
    const go = by => () => { e.mem.v[b.id] = { at: (at + by + list.length) % Math.max(1, list.length), turned: false }; return "part"; };
    glyphUI(c, "caret-left", x + 8, y + h - 54, 40); glyphUI(c, "caret-right", x + w - 48, y + h - 54, 40);
    words(c, list.length ? `${at + 1} of ${list.length}` : "", x + 60, y + h - 52, w - 120, 27, { align: "center", most: 1 });
    e.hit(x, y + face, w / 3, h - face, go(-1)); e.hit(x + w * 2 / 3, y + face, w / 3, h - face, go(1));
    return h;
  },
  pick(c, b, x, y, w, e) {
    const list = listOf(b), n = e.mem.v[b.id], h = { s: 130, m: 230, l: 380 }[b.size || "m"];
    if (e.dry) return h;
    const shown = n >= 0 && list[n] ? list[n] : b.wait || "Tap to choose", px = shown.length > 60 ? 27 : shown.length > 22 || w < 300 ? 34 : 46;
    if (b.frame !== false) box(c, x + 2, y + 2, w - 4, h - 4, 18, { line: INK });
    const opts = { bold: n >= 0 && shown.length <= 60, align: "center", most: Math.floor((h - 24) / (px * 1.32)), ink: n >= 0 ? INK : GREY };
    const tall = words(c, shown, x + 22, 0, w - 44, px, { ...opts, dry: true });
    words(c, shown, x + 22, y + (h - tall) / 2, w - 44, px, opts);
    e.hit(x, y, w, h, () => act(e.app, e.mem, { do: "roll", to: b.id }));
    return h;
  },
  date(c, b, x, y, w, e) {
    const d = e.now;
    if (b.look === "week") { const t = dayOf(d); t.setDate(t.getDate() + 3 - (t.getDay() + 6) % 7); const one = new Date(t.getFullYear(), 0, 4); return words(c, `Week ${1 + Math.round(((t - one) / 864e5 - 3 + (one.getDay() + 6) % 7) / 7)}`, x, y, w, 34, { align: b.align, bold: true, dry: e.dry, most: 1 }); }
    if (b.look === "line") return words(c, `${DAYS[d.getDay()]}, ${d.getDate()} ${MONTHS[d.getMonth()]}`, x, y, w, 27, { align: b.align, dry: e.dry, most: w < 300 ? 2 : 1 });
    if (e.dry) return 92;
    c.font = font(96, true); c.fillStyle = INK; c.textAlign = "left"; c.textBaseline = "alphabetic";
    const day = String(d.getDate()), wide = c.measureText(day).width;
    c.fillText(day, x - 4, y + 80);
    words(c, DAYS[d.getDay()], x + wide + 14, y + 6, w - wide - 14, 34, { bold: true, most: 1 });
    words(c, MONTHS[d.getMonth()], x + wide + 14, y + 47, w - wide - 14, 27, { most: 1 });
    return 92;
  },
  countdown(c, b, x, y, w, e) {
    const since = b.count === "since", to = fromISO(e.mem.v[b.id] || b.date), gap = to ? Math.round((to - dayOf(e.now)) / 864e5) : null, left = since && gap !== null ? -gap : gap, h = 196;
    if (e.dry) return h;
    const big = left === null ? "?" : left > 0 ? String(left) : left === 0 ? (since ? "0" : "Today") : since ? "Soon" : "Done";
    c.font = font(/\d/.test(big) ? 132 : 84, true); c.fillStyle = INK; c.textAlign = "center"; c.textBaseline = "alphabetic";
    c.fillText(big, x + w / 2, y + 112);
    words(c, left > 0 || since && left === 0 ? `${left === 1 ? "day" : "days"} ${since ? "since" : "until"} ${b.name}` : b.name, x, y + 140, w, 27, { align: "center", most: 1 });
    return h;
  },
  note(c, b, x, y, w, e) {
    const said = e.mem.v[b.id] || "", most = b.size === "l" ? 9 : 3, h = 48 + most * 36 + 18;
    if (e.dry) return h;
    words(c, b.name, x, y, w - 44, 27, { bold: true, most: 1 });
    glyphUI(c, "pencil-line", x + w - 34, y + 2, 32);
    for (let i = 1; i <= most; i++) { c.fillStyle = PALE; c.fillRect(x, y + 48 + i * 36, w, 2); }
    words(c, said || "Tap to write", x, y + 47, w, 27, { most, ink: said ? INK : GREY });
    e.hit(x, y, w, h, () => ({ ask: b }));
    return h;
  },
};
function tick(c, x, top) { c.strokeStyle = PAPER; c.lineWidth = 4; c.lineCap = c.lineJoin = "round"; c.beginPath(); c.moveTo(x + 11, top + 30); c.lineTo(x + 17, top + 36); c.lineTo(x + 28, top + 23); c.stroke(); }
function gauge(c, x, y, w, part) { box(c, x + 2, y + 3, w - 4, 24, 12, { line: INK }); if (part > 0) box(c, x + 8, y + 9, Math.max(12, Math.min(1, part) * (w - 16)), 12, 6, { fill: INK }); }
const UIPaths = new Map();
function glyphUI(c, name, x, y, size, ink = INK) {
  if (!UIPaths.has(name)) UIPaths.set(name, new Path2D(UI[name]));
  c.save(); c.translate(x, y); c.scale(size / 256, size / 256); c.fillStyle = ink; c.fill(UIPaths.get(name)); c.restore();
}

// ---- Pages -----------------------------------------------------------------------------------------------

const Dry = document.createElement("canvas").getContext("2d");
/** Turns a part around once more, so photos on a dark page or in a black block stay as they are. */
function positive(c, x, y, w, h) { c.save(); c.globalCompositeOperation = "difference"; c.fillStyle = PAPER; c.fillRect(x, y, w, h); c.restore(); }
const env = (app, mem, more) => { LOOK = lookOf(app); LOOK.dark = !!more?.dark; for (const id in app.icons || {}) Own["own:" + id] = app.icons[id].photo; return { app, mem, now: new Date(), hit() {}, ...more }; };
const WIDE = { full: 1, half: 1 / 2, third: 1 / 3 };
const widths = t => ["button", "picture", "text", "title", "number", "date"].includes(t) ? ["full", "half", "third"] : ["counter", "pick", "countdown", "switch", "choice", "dice", "bar", "list", "table", "turn", "passed", "quote", "line", "checklist"].includes(t) ? ["full", "half"] : ["full"];
const partOf = b => widths(b.t).includes(b.wide) ? WIDE[b.wide] : 1;
const widthOf = (app, b) => { const l = lookOf(app), n = Math.round(1 / partOf(b)); return (l.inner - (n - 1) * l.gap) / n; };
const heightOf = (app, mem, b) => drawBlock(Dry, b, 0, 0, widthOf(app, b), env(app, mem, { dry: true }));

/** A block with what stands behind it: nothing, a frame, grey or black. */
function drawBlock(c, b, x, y, w, e) {
  if (!b.back || b.back === "none" || b.t === "space" || b.t === "line") return DRAW[b.t](c, b, x, y, w, e);
  const pad = 14, h = DRAW[b.t](c, b, 0, 0, w - pad * 2, { ...e, dry: true }) + pad * 2; if (e.dry) return h;
  if (b.back === "grey") box(c, x, y, w, h, 16, { fill: PALE });
  if (b.back === "frame") box(c, x + 2, y + 2, w - 4, h - 4, 16, { line: INK });
  if (b.back === "paper") box(c, x, y, w, h, 16, { fill: PAPER });
  if (b.back === "black") { LOOK.dark = !LOOK.dark; box(c, x, y, w, h, 16, { fill: PAPER }); }
  DRAW[b.t](c, b, x + pad, y + pad, w - pad * 2, e);
  if (b.back === "black") { c.save(); c.globalCompositeOperation = "difference"; box(c, x, y, w, h, 16, { fill: PAPER }); c.restore(); LOOK.dark = !LOOK.dark; }
  return h;
}
/** What the whole app has on every page: a frame, a bar with the name, dots for the pages. */
function drawFrame(c, app, page, dark) {
  const l = app.look || {}, k = lookOf(app); LOOK = k;
  if (page.photo) { const shot = Photos.get(page.photo); if (shot) { c.drawImage(shot, 0, 0, PAGE.w, PAGE.h); if (dark) positive(c, 0, 0, PAGE.w, PAGE.h); } else loadPhoto(page.photo); }
  if (l.edge && l.edge !== "none") { box(c, 9, 9, PAGE.w - 18, PAGE.h - 18, 22, { line: INK }); if (l.edge === "double") box(c, 17, 17, PAGE.w - 34, PAGE.h - 34, 16, { line: INK, width: 2 }); }
  const at = app.pages.indexOf(page), n = app.pages.length;
  if (l.head) { const y = k.top - 58; words(c, app.name, k.side, y, k.inner - 100, 24, { bold: true, most: 1 }); if (n > 1) words(c, `${at + 1} of ${n}`, PAGE.w - k.side - 100, y, 100, 24, { align: "right" }); c.fillStyle = INK; c.fillRect(k.side, y + 38, k.inner, k.line); }
  if (l.foot) for (let i = 0; i < n; i++) { c.beginPath(); c.arc(PAGE.w / 2 + (i - (n - 1) / 2) * 24, PAGE.h - k.bottom + 32, 6, 0, 7); c.lineWidth = 2; c.strokeStyle = c.fillStyle = INK; i === at ? c.fill() : c.stroke(); }
}

/** Where every block goes. Narrow blocks after each other share a row. With `all`, blocks hidden by a rule count too. */
function layout(app, mem, page, all) {
  const rows = [], K = lookOf(app);
  for (const b of page.blocks) {
    if (!all && !shown(app, mem, b)) continue;
    const part = partOf(b), last = rows.at(-1), h = heightOf(app, mem, b);
    if (last && last.part + part < 1.01) { last.items.push(b); last.part += part; last.h = Math.max(last.h, h); } else rows.push({ part, items: [b], h });
  }
  let used = K.top + K.bottom + Math.max(0, rows.length - 1) * K.gap + rows.reduce((n, r) => n + r.h, 0);
  const fills = rows.filter(r => r.items[0].t === "space" && r.items[0].size === "fill"), spare = Math.max(0, PAGE.h - used) / (fills.length || 1);
  let y = K.top; const spots = [];
  for (const r of rows) {
    if (fills.includes(r)) r.h = spare;
    let x = K.side; for (const b of r.items) { const w = widthOf(app, b); spots.push({ b, x, y, w, h: r.h, own: b.t === "space" && b.size === "fill" ? spare : heightOf(app, mem, b) }); x += w + K.gap; }
    y += r.h + K.gap;
  }
  return { spots, used, full: used > PAGE.h, spare };
}

/** Too much for the page, now or as soon as one of its rules comes true. */
function tooFull(app, mem, page) {
  const cases = [{}, ...page.blocks.filter(b => b.if && find(app, b.if.of)).flatMap(b => { const n = Number(b.if.n) || 0; return [{ [b.if.of]: n }, { [b.if.of]: Math.max(0, n - 1) }]; })];
  return cases.some(force => layout(app, { ...mem, force }, page).full);
}

/** Draws a whole page and returns the places to tap. */
function drawPage(canvas, app, mem, page, scale = 1, dark = false) {  // dark: the page is shown inverted, photos must not be
  canvas.width = Math.round(PAGE.w * scale); canvas.height = Math.round(PAGE.h * scale);
  const c = canvas.getContext("2d"), hits = [];
  c.scale(scale, scale); c.fillStyle = PAPER; c.fillRect(0, 0, PAGE.w, PAGE.h);
  const plan = layout(app, mem, page);
  drawFrame(c, app, page, dark);
  const e = env(app, mem, { dark, page, spare: plan.spare, hit: (x, y, w, h, go) => hits.push({ x, y, w, h, go }) });
  for (const s of plan.spots) drawBlock(c, s.b, s.x, s.y, s.w, e);
  if (mem.say) {  // a message lies over the page until it is tapped away
    const tall = words(c, mem.say, 0, 0, 340, 34, { bold: true, dry: true, most: 6 }), h = tall + 100, y = (PAGE.h - h) / 2;
    c.fillStyle = PAPER; c.fillRect(30, y - 10, PAGE.w - 60, h + 20); box(c, 40, y, PAGE.w - 80, h, 24, { line: INK, width: 5 });
    words(c, mem.say, 70, y + 26, 340, 34, { bold: true, align: "center", most: 6 }); words(c, "Tap to go on", 70, y + h - 50, 340, 21, { align: "center", ink: GREY });
    hits.push({ x: 0, y: 0, w: PAGE.w, h: PAGE.h, go: () => { delete mem.say; return "part"; } });
  }
  return hits;
}

let onPhoto = () => {};
function loadPhoto(url) {
  if (Photos.has(url)) return;
  Photos.set(url, null);
  const image = new Image(); image.onload = () => { Photos.set(url, image); onPhoto(); }; image.src = url;
}
