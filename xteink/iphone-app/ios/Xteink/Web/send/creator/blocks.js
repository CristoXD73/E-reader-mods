// More blocks for the reader's page. Same shape as in reader.js: draw(c, b, x, y, w, env) returns the height.

const LETTERS = ["M", "T", "W", "T", "F", "S", "S"];
const middle = (c, text, x, y, w, h, px, o = {}) => { const tall = words(c, text, x, 0, w, px, { ...o, align: "center", dry: true }); words(c, text, x, y + (h - tall) / 2, w, px, { ...o, align: "center" }); };
const head = (c, b, x, y, w, right) => { words(c, b.name || "", x, y, w - (right ? 130 : 0), 27, { bold: true, most: 1 }); if (right) words(c, right, x + w - 130, y, 130, 27, { align: "right", most: 1 }); };
const pairsOf = b => listOf(b).map(s => { const i = s.indexOf("="); return i < 0 ? [s] : [s.slice(0, i).trim(), s.slice(i + 1).trim()]; });
const questionsOf = b => pairsOf(b).filter(p => p[1]).map(([ask, rest], n) => {
  const all = rest.split("|").map(s => s.trim()).filter(Boolean).slice(0, 4), turn = (n * 7 + 1) % Math.max(1, all.length);
  return { ask, right: all[0], of: [...all.slice(turn), ...all.slice(0, turn)] };
});
const WINS = [[0, 1, 2], [3, 4, 5], [6, 7, 8], [0, 3, 6], [1, 4, 7], [2, 5, 8], [0, 4, 8], [2, 4, 6]];

Object.assign(DRAW, {
  quote(c, b, x, y, w, e) {
    const px = SIZES[b.size || "l"], text = fillIn(e.app, e.mem, b.text) || " ", tall = words(c, text, x, 0, w, px, { dry: true });
    if (!e.dry) {
      c.font = font(110, true); c.fillStyle = INK; c.textAlign = "left"; c.textBaseline = "alphabetic"; c.fillText("\u201C", x - 6, y + 88);
      words(c, text, x, y + 54, w, px); if (b.who) words(c, b.who, x, y + 62 + tall, w, 27, { bold: true, most: 1 });
    }
    return 54 + tall + (b.who ? 44 : 0);
  },
  number(c, b, x, y, w, e) {
    const h = 146; if (e.dry) return h;
    words(c, b.name || "", x, y, w, 27, { align: "center", most: 1 });
    const text = (b.before || "") + calc(e.app, e.mem, b) + (b.unit ? " " + b.unit : ""); let px = 84;
    c.font = font(px, true); while (px > 27 && c.measureText(text).width > w) c.font = font(px -= 6, true);
    c.fillStyle = INK; c.textAlign = "center"; c.textBaseline = "alphabetic"; c.fillText(text, x + w / 2, y + 118);
    return h;
  },
  list(c, b, x, y, w, e) {
    let h = 0;
    (listOf(b).length ? listOf(b) : [" "]).forEach((s, i) => {
      if (!e.dry) { if (b.look === "numbers") words(c, i + 1 + ".", x, y + h, 46, 27, { bold: true }); else if (b.look === "lines") { c.fillStyle = INK; c.fillRect(x + 4, y + h + 18, 20, LOOK.line); } else { c.fillStyle = INK; c.beginPath(); c.arc(x + 12, y + h + 19, 5.5, 0, 7); c.fill(); } }
      h += words(c, fillIn(e.app, e.mem, s), x + 46, y + h, w - 46, 27, { dry: e.dry }) + 10;
    });
    return h - 10;
  },
  table(c, b, x, y, w, e) {
    const rows = pairsOf(b), row = 48, h = Math.max(1, rows.length) * row; if (e.dry) return h;
    rows.forEach(([a, z], i) => {
      const top = y + i * row;
      words(c, fillIn(e.app, e.mem, a), x, top + 5, z === undefined ? w : w * .56 - 8, 27, { most: 1, bold: z === undefined });
      if (z !== undefined) words(c, fillIn(e.app, e.mem, z), x + w * .56, top + 5, w * .44, 27, { most: 1, bold: true, align: "right" });
      if (i < rows.length - 1) { c.fillStyle = z === undefined ? INK : PALE; c.fillRect(x, top + row - 3, w, 2); }
    });
    return h;
  },
  month(c, b, x, y, w, e) {
    const h = 84 + 6 * 48; if (e.dry) return h;
    const d = e.now, y4 = d.getFullYear(), m = d.getMonth(), from = (new Date(y4, m, 1).getDay() + 6) % 7, days = new Date(y4, m + 1, 0).getDate(), cell = w / 7, on = e.mem.v[b.id] || {};
    words(c, `${MONTHS[m]} ${y4}`, x, y, w, 34, { bold: true, most: 1 });
    LETTERS.forEach((l, i) => words(c, l, x + i * cell, y + 52, cell, 21, { align: "center" }));
    for (let n = 1; n <= days; n++) {
      const at = from + n - 1, cx = x + (at % 7) * cell, cy = y + 84 + Math.floor(at / 7) * 48, key = `${y4}-${m + 1}-${n}`, now = n === d.getDate(), full = b.mark ? on[key] : now;
      if (full || now) box(c, cx + cell / 2 - 21, cy + 3, 42, 42, 21, full ? { fill: INK } : { line: INK });
      words(c, String(n), cx, cy + 9, cell, 24, { align: "center", bold: now, ink: full ? PAPER : INK });
      if (b.mark) e.hit(cx, cy, cell, 48, () => { const v = { ...(e.mem.v[b.id] || {}) }; if (v[key]) delete v[key]; else v[key] = true; e.mem.v[b.id] = v; return "part"; });
    }
    return h;
  },
  passed(c, b, x, y, w, e) {
    const h = 78; if (e.dry) return h;
    const d = e.now, of = b.of2 || "year", start = of === "week" ? dayOf(fromISO(weekKey(d))) : of === "month" ? new Date(d.getFullYear(), d.getMonth(), 1) : new Date(d.getFullYear(), 0, 1);
    const end = of === "week" ? new Date(start.getFullYear(), start.getMonth(), start.getDate() + 7) : of === "month" ? new Date(d.getFullYear(), d.getMonth() + 1, 1) : new Date(d.getFullYear() + 1, 0, 1);
    const part = Math.min(1, (dayOf(d) - start + 864e5) / (end - start));
    head(c, { name: of === "week" ? (w < 300 ? "Week" : "This week") : of === "month" ? (w < 300 ? MONTHS[d.getMonth()].slice(0, 3) : MONTHS[d.getMonth()]) : String(d.getFullYear()) }, x, y, w, Math.floor(part * 100) + "%");
    gauge(c, x, y + 44, w, part);
    return h;
  },
  switch(c, b, x, y, w, e) {
    const h = 64; if (e.dry) return h;
    const on = !!e.mem.v[b.id], left = x + w - 88;
    words(c, b.name || "", x, y + 13, w - 104, 27, { bold: true, most: 1 });
    box(c, left + 2, y + 10, 84, 44, 22, on ? { fill: INK } : { line: INK });
    box(c, on ? left + 48 : left + 10, y + 17, 30, 30, 15, { fill: on ? PAPER : INK });
    e.hit(x, y, w, h, () => { e.mem.v[b.id] = on ? 0 : 1; return "part"; });
    return h;
  },
  choice(c, b, x, y, w, e) {
    const list = listOf(b), top = b.name ? 46 : 0, now = e.mem.v[b.id], set = i => () => { e.mem.v[b.id] = now === i ? -1 : i; return "part"; };
    if (b.look === "list") {
      const h = top + Math.max(1, list.length) * 58; if (e.dry) return h;
      if (top) head(c, b, x, y, w);
      list.forEach((s, i) => { const t = y + top + i * 58; box(c, x + 2.5, t + 12.5, 33, 33, 17, { line: INK }); if (now === i) box(c, x + 10, t + 20, 18, 18, 9, { fill: INK }); words(c, s, x + 52, t + 11, w - 52, 27, { most: 1, bold: now === i }); e.hit(x, t, w, 58, set(i)); });
      return h;
    }
    const per = Math.max(1, Math.min(w < 300 ? 2 : 3, list.length)), h = top + Math.max(1, Math.ceil(list.length / per)) * 68; if (e.dry) return h;
    if (top) head(c, b, x, y, w);
    list.forEach((s, i) => { const cw = w / per, cx = x + (i % per) * cw, cy = y + top + Math.floor(i / per) * 68, on = now === i; box(c, cx + 5, cy + 5, cw - 10, 56, 28, on ? { fill: INK } : { line: INK }); middle(c, s, cx + 14, cy + 5, cw - 28, 56, 24, { bold: true, most: 1, ink: on ? PAPER : INK }); e.hit(cx, cy, cw, 68, set(i)); });
    return h;
  },
  stars(c, b, x, y, w, e) {
    const top = b.name ? 42 : 0, cell = w / 5, h = top + Math.min(76, cell); if (e.dry) return h;
    if (top) head(c, b, x, y, w); const n = e.mem.v[b.id] || 0, size = Math.min(60, cell - 6);
    for (let i = 1; i <= 5; i++) { glyph(c, b.icon || "star", i <= n, x + (i - 1) * cell + (cell - size) / 2, y + top + (h - top - size) / 2, size); }
    e.hit(x, y + top, w, h - top, px => { const i = Math.min(5, Math.floor((px - x) / cell) + 1); e.mem.v[b.id] = i === n ? i - 1 : i; return "part"; });
    return h;
  },
  mood(c, b, x, y, w, e) {
    const top = b.name ? 44 : 0, cell = w / 5, h = top + 80; if (e.dry) return h;
    if (top) head(c, b, x, y, w); const now = e.mem.v[b.id];
    ["smiley-x-eyes", "smiley-sad", "smiley-meh", "smiley", "smiley-wink"].forEach((n, i) => glyph(c, n, now === i, x + i * cell + (cell - 64) / 2, y + top + 8, 64));
    e.hit(x, y + top, w, 80, px => { const i = Math.min(4, Math.floor((px - x) / cell)); e.mem.v[b.id] = now === i ? -1 : i; return "part"; });
    return h;
  },
  scale(c, b, x, y, w, e) {
    const h = 104; if (e.dry) return h; const top = Number(b.goal) || 10, n = e.mem.v[b.id] || 0, cell = w / top;
    head(c, b, x, y, w, `${n} of ${top}`);
    for (let i = 0; i < top; i++) box(c, x + i * cell + 3, y + 50, cell - 6, 42, 8, i < n ? { fill: INK } : { line: INK });
    e.hit(x, y + 40, w, 64, px => { const i = Math.min(top, Math.floor((px - x) / cell) + 1); e.mem.v[b.id] = i === n ? i - 1 : i; return "part"; });
    return h;
  },
  menu(c, b, x, y, w, e) {
    const row = 64, h = Math.max(1, e.app.pages.length - 1) * row; if (e.dry) return h;
    const list = e.page ? e.app.pages.filter(p => p.id !== e.page.id) : e.app.pages.slice(1);
    if (!list.length) words(c, "Your other pages stand here", x, y + 12, w, 27, { ink: GREY, most: 1 });
    list.forEach((p, i) => { const t = y + i * row; words(c, p.name || "Page", x, t + 12, w - 50, 27, { bold: true, most: 1 }); glyphUI(c, "caret-right", x + w - 34, t + 15, 32); if (i < list.length - 1) { c.fillStyle = PALE; c.fillRect(x, t + row - 2, w, 2); } e.hit(x, t, w, row, () => enter(e.app, e.mem, p.id)); });
    return h;
  },
  week(c, b, x, y, w, e) {
    const list = listOf(b), row = 98, h = Math.max(1, list.length) * row - 6; if (e.dry) return h;
    const on = e.mem.v[b.id] || {}, cell = w / 7, today = (e.now.getDay() + 6) % 7;
    list.forEach((s, r) => {
      const t = y + r * row; words(c, s, x, t, w - 90, 27, { bold: true, most: 1 }); words(c, LETTERS.filter((_, d) => on[`${r}-${d}`]).length + " of 7", x + w - 90, t, 90, 27, { align: "right" });
      LETTERS.forEach((l, d) => { const full = on[`${r}-${d}`], cx = x + d * cell; box(c, cx + cell / 2 - 21, t + 42, 42, 42, 21, full ? { fill: INK } : { line: d === today ? INK : GREY }); words(c, l, cx, t + 49, cell, 21, { align: "center", bold: d === today, ink: full ? PAPER : INK }); });
      e.hit(x, t + 36, w, 56, px => { const d = Math.min(6, Math.floor((px - x) / cell)), v = { ...(e.mem.v[b.id] || {}) }, k = `${r}-${d}`; if (v[k]) delete v[k]; else v[k] = true; e.mem.v[b.id] = v; return "part"; });
    });
    return h;
  },
  basket(c, b, x, y, w, e) {
    const rows = Number(b.rows) || 6, row = 54, h = 46 + rows * row + 60; if (e.dry) return h;
    const list = Array.isArray(e.mem.v[b.id]) ? e.mem.v[b.id] : [], done = list.filter(i => i.on).length; head(c, b, x, y, w, list.length ? `${done} of ${list.length}` : "");
    if (!list.length) words(c, "Nothing on it yet", x, y + 56, w, 27, { ink: GREY });
    list.slice(0, rows).forEach((it, i) => { const t = y + 46 + i * row; box(c, x + 2.5, t + 10.5, 33, 33, 17, it.on ? { fill: INK } : { line: INK }); if (it.on) tick(c, x, t - 2); words(c, it.s, x + 52, t + 9, w - 52, 27, { most: 1, ink: it.on ? GREY : INK }); e.hit(x, t, w, row, () => { e.mem.v[b.id] = list.map((o, j) => j === i ? { ...o, on: !o.on } : o); return "part"; }); });
    const t = y + 46 + rows * row; middle(c, list.length < rows ? "Add" : "Full", x, t, w / 2, 60, 27, { bold: true, ink: list.length < rows ? INK : GREY }); box(c, x + 2, t + 4, w / 2 - 12, 52, 26, { line: INK });
    e.hit(x, t, w / 2, 60, () => list.length < rows ? { ask: b, put: s => { if (s.trim()) e.mem.v[b.id] = [...list, { s: s.trim(), on: false }]; }, was: "" } : "part");
    if (done) { middle(c, "Clear ticked", x + w / 2, t, w / 2, 60, 27, {}); e.hit(x + w / 2, t, w / 2, 60, () => { e.mem.v[b.id] = list.filter(i => !i.on); return "part"; }); }
    return h;
  },
  dice(c, b, x, y, w, e) {
    const n = Math.min(5, Math.max(1, Number(b.n) || 1)), coin = b.sides === "coin", size = Math.floor(Math.min(coin ? 150 : 124, (w - (n - 1) * 14) / n)), h = size + (n > 1 && !coin ? 50 : 6); if (e.dry) return h;
    const r = e.mem.v[b.id] || [], from = x + (w - n * size - (n - 1) * 14) / 2, sides = Number(b.sides) || 6;
    for (let i = 0; i < n; i++) {
      const dx = from + i * (size + 14), v = r[i];
      if (coin) { c.beginPath(); c.arc(dx + size / 2, y + size / 2, size / 2 - 3, 0, 7); c.lineWidth = LOOK.line; c.strokeStyle = INK; c.stroke(); middle(c, !v ? "?" : v === 1 ? "Heads" : "Tails", dx, y, size, size, Math.min(34, size / 3.6), { bold: true, most: 1 }); continue; }
      box(c, dx + 2, y + 2, size - 4, size - 4, size * .2, { line: INK });
      if (v && sides === 6) { const s = size * .27, q = size / 2; c.fillStyle = INK; const dots = { 1: [[0, 0]], 2: [[-1, -1], [1, 1]], 3: [[-1, -1], [0, 0], [1, 1]], 4: [[-1, -1], [1, -1], [-1, 1], [1, 1]], 5: [[-1, -1], [1, -1], [0, 0], [-1, 1], [1, 1]], 6: [[-1, -1], [1, -1], [-1, 0], [1, 0], [-1, 1], [1, 1]] }[v]; for (const [a, z] of dots) { c.beginPath(); c.arc(dx + q + a * s, y + q + z * s, size * .085, 0, 7); c.fill(); } }
      else middle(c, v ? String(v) : "?", dx, y, size, size, Math.min(56, size * .5), { bold: true });
    }
    if (n > 1 && !coin) words(c, r.length ? `Together ${r.reduce((a, z) => a + z, 0)}` : "Tap to roll", x, y + size + 12, w, 27, { align: "center" });
    e.hit(x, y, w, h, () => act(e.app, e.mem, { do: "roll", to: b.id }));
    return h;
  },
  quiz(c, b, x, y, w, e) {
    const list = questionsOf(b), most = Math.max(2, ...list.map(q => q.of.length)), h = 198 + most * 72; if (e.dry) return h;
    const v = e.mem.v[b.id] || begin(b), q = list[v.at];
    if (!list.length) { words(c, "No questions yet", x, y + 40, w, 27, { align: "center", ink: GREY }); return h; }
    if (!q) { middle(c, `${v.score} of ${list.length} right`, x, y, w, h * .6, 46, { bold: true }); middle(c, "Tap to start again", x, y + h * .5, w, 60, 27); e.hit(x, y, w, h, () => { e.mem.v[b.id] = begin(b); return "part"; }); return h; }
    words(c, `${v.at + 1} of ${list.length}`, x, y, w, 21, { ink: GREY }); words(c, q.ask, x, y + 30, w, 34, { bold: true, most: 2 });
    q.of.forEach((s, i) => {
      const t = y + 152 + i * 72, told = v.said >= 0, right = s === q.right, solid = told && right;
      box(c, x + 2, t + 2, w - 4, 60, 30, solid ? { fill: INK } : { line: told && v.said !== i ? PALE : INK }); words(c, s, x + 28, t + 14, w - 90, 27, { most: 1, bold: true, ink: solid ? PAPER : told && v.said !== i ? GREY : INK });
      if (told && (right || v.said === i)) glyphUI(c, right ? "check" : "x", x + w - 58, t + 18, 30, solid ? PAPER : INK);
      if (!told) e.hit(x, t, w, 68, () => { e.mem.v[b.id] = { ...v, said: i, score: v.score + (right ? 1 : 0) }; return "part"; });
    });
    if (v.said >= 0) { words(c, "Tap for the next one", x, y + h - 40, w, 27, { align: "center" }); e.hit(x, y, w, h, () => { e.mem.v[b.id] = { at: v.at + 1, said: -1, score: v.score }; return "part"; }); }
    return h;
  },
  board(c, b, x, y, w, e) {
    const size = Math.min(w, 366), cell = size / 3, h = size + 50; if (e.dry) return h;
    const v = Array.isArray(e.mem.v[b.id]) ? e.mem.v[b.id] : Array(9).fill(""), left = x + (w - size) / 2, won = WINS.find(l => v[l[0]] && l.every(i => v[i] === v[l[0]])), full = v.every(Boolean), turn = v.filter(Boolean).length % 2 ? "O" : "X";
    c.fillStyle = INK; for (const i of [1, 2]) { c.fillRect(left + i * cell - 2, y, LOOK.line + 1, size); c.fillRect(left, y + i * cell - 2, size, LOOK.line + 1); }
    v.forEach((s, i) => {
      const cx = left + (i % 3) * cell, cy = y + Math.floor(i / 3) * cell, p = cell * .24, on = won && won.includes(i); c.strokeStyle = won && !on ? GREY : INK; c.lineWidth = 10; c.lineCap = "round"; c.beginPath();
      if (s === "X") { c.moveTo(cx + p, cy + p); c.lineTo(cx + cell - p, cy + cell - p); c.moveTo(cx + cell - p, cy + p); c.lineTo(cx + p, cy + cell - p); c.stroke(); } else if (s === "O") { c.arc(cx + cell / 2, cy + cell / 2, cell / 2 - p, 0, 7); c.stroke(); }
      if (!s && !won) e.hit(cx, cy, cell, cell, () => { e.mem.v[b.id] = v.map((o, j) => j === i ? turn : o); return "part"; });
    });
    words(c, won ? `${v[won[0]]} wins. Tap to play again` : full ? "A draw. Tap to play again" : `${turn} to play`, x, y + size + 12, w, 27, { align: "center", most: 1 });
    if (won || full) e.hit(x, y, w, h, () => { e.mem.v[b.id] = Array(9).fill(""); return "part"; });
    return h;
  },
  pixels(c, b, x, y, w, e) {
    const n = Number(b.n) || 12, cell = Math.floor((w - 4) / n), size = cell * n, left = x + (w - size) / 2, h = size + 4; if (e.dry) return h;
    const v = e.mem.v[b.id] || {}; c.fillStyle = PALE; for (let i = 0; i <= n; i++) { c.fillRect(left + i * cell, y + 2, 1, size); c.fillRect(left, y + 2 + i * cell, size, 1); }
    c.fillStyle = INK; for (const k in v) if (k < n * n) c.fillRect(left + (k % n) * cell, y + 2 + Math.floor(k / n) * cell, cell, cell);
    c.lineWidth = LOOK.line; c.strokeStyle = INK; c.strokeRect(left, y + 2, size, size);
    e.hit(left, y, size, h, (px, py) => { const k = Math.min(n - 1, Math.floor((px - left) / cell)) + n * Math.min(n - 1, Math.max(0, Math.floor((py - y - 2) / cell))), o = { ...(e.mem.v[b.id] || {}) }; if (o[k]) delete o[k]; else o[k] = 1; e.mem.v[b.id] = o; return "part"; });
    return h;
  },
  bingo(c, b, x, y, w, e) {
    const cols = Number(b.cols) || 3, list = listOf(b), rows = Math.max(1, Math.ceil(list.length / cols)), cell = w / cols, tall = cols === 4 ? 88 : 98, h = rows * tall + 46; if (e.dry) return h;
    const v = e.mem.v[b.id] || {}, all = (n, f) => Array.from({ length: n }, (_, i) => f(i)), lines = [...all(rows, r => all(cols, i => r * cols + i)), ...(rows > 1 ? all(cols, i => all(rows, r => r * cols + i)) : []), ...(rows === cols ? [all(cols, i => i * cols + i), all(cols, i => i * cols + cols - 1 - i)] : [])];
    list.forEach((s, i) => { const cx = x + (i % cols) * cell, cy = y + Math.floor(i / cols) * tall, on = v[i]; box(c, cx + 3, cy + 3, cell - 6, tall - 6, 12, on ? { fill: INK } : { line: INK }); middle(c, s, cx + 10, cy, cell - 20, tall, cols === 4 ? 18 : 22, { most: 3, bold: true, ink: on ? PAPER : INK }); e.hit(cx, cy, cell, tall, () => { const o = { ...v }; if (o[i]) delete o[i]; else o[i] = true; e.mem.v[b.id] = o; return "part"; }); });
    const won = lines.some(l => l.every(i => list[i] && v[i])); words(c, won ? "Bingo!" : `${Object.keys(v).length} of ${list.length}`, x, y + rows * tall + 8, w, 27, { align: "center", bold: won });
    return h;
  },
  turn(c, b, x, y, w, e) {
    const list = listOf(b), h = 152; if (e.dry) return h; const at = (e.mem.v[b.id] || 0) % Math.max(1, list.length);
    words(c, b.name || "", x, y, w, 27, { align: "center", most: 1 }); words(c, list[at] || "Nobody", x, y + 36, w, 56, { align: "center", bold: true, most: 1 });
    if (list.length > 1) words(c, `Then ${list[(at + 1) % list.length]}`, x, y + 112, w, 27, { align: "center", ink: GREY, most: 1 });
    e.hit(x, y, w, h, () => act(e.app, e.mem, { do: "next", to: b.id }));
    return h;
  },
  pager(c, b, x, y, w, e) {
    const h = 56; if (e.dry) return h; const l = e.app.pages, at = Math.max(0, l.findIndex(p => p.id === e.page?.id)), side = Math.min(120, w / 3);
    if (at > 0) { glyphUI(c, "caret-left", x + 4, y + 8, 40); e.hit(x, y, side, h, () => enter(e.app, e.mem, l[at - 1].id)); }
    if (at < l.length - 1) { glyphUI(c, "caret-right", x + w - 44, y + 8, 40); e.hit(x + w - side, y, side, h, () => enter(e.app, e.mem, l[at + 1].id)); }
    words(c, b.look === "names" ? l[at].name || "" : `${at + 1} of ${l.length}`, x + 50, y + 10, w - 100, 27, { align: "center", most: 1 });
    return h;
  },
  chart(c, b, x, y, w, e) {
    const h = 216; if (e.dry) return h; const of = find(e.app, b.of), days = Array.from({ length: 7 }, (_, i) => { const d = dayOf(e.now); d.setDate(d.getDate() - 6 + i); return d; });
    const n = days.map((d, i) => !of ? 0 : i === 6 ? valueOf(e.app, e.mem, of.id) : (e.mem.h?.[dayKey(d)] || {})[of.id] || 0), top = Math.max(1, of ? goalOf(of) : 0, ...n), cell = w / 7;
    words(c, b.name || nameFor(of), x, y, w, 27, { bold: true, most: 1 });
    n.forEach((v, i) => { const tall = Math.round(v / top * 104), cx = x + i * cell; if (tall) box(c, cx + 9, y + 176 - tall, cell - 18, tall, Math.min(8, tall / 2), { fill: INK }); if (v) words(c, String(v), cx - 6, y + 176 - tall - 28, cell + 12, 19, { align: "center", most: 1 }); words(c, LETTERS[(days[i].getDay() + 6) % 7], cx, y + 184, cell, 21, { align: "center", bold: i === 6 }); });
    c.fillStyle = INK; c.fillRect(x, y + 177, w, LOOK.line);
    return h;
  },
});
const nameFor = b => b ? b.name || (b.t === "checklist" ? "Checklist" : b.t === "week" ? "Week" : b.t === "month" ? "Month" : "") : "Last 7 days";
