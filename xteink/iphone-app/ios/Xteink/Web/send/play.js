// What can be made for the Xteink. Every tool draws on a sheet of 480 x 800, only with the four greys that the screen has.
export const W = 480, H = 800, INK = "#000", DARK = "#2b2b2b", GREY = "#7d7d7d", PAPER = "#fff";
const FACE = { sans: "Jost, sans-serif", serif: "Georgia, serif", mono: "'Courier New', monospace" };
const MONTHS = ["January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"], DAYS = ["Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"];
const two = n => String(n).padStart(2, "0"), iso = d => `${d.getFullYear()}-${two(d.getMonth() + 1)}-${two(d.getDate())}`, day = s => { const [y, m, d] = (s || "").split("-").map(Number); return y && m && d ? new Date(y, m - 1, d) : null; };
const apart = (a, b) => Math.round((Date.UTC(b.getFullYear(), b.getMonth(), b.getDate()) - Date.UTC(a.getFullYear(), a.getMonth(), a.getDate())) / 864e5), rows = s => (s || "").split("\n").map(x => x.trim()).filter(Boolean);
const spoken = d => `${DAYS[d.getDay()]}, ${MONTHS[d.getMonth()]} ${d.getDate()}, ${d.getFullYear()}`;

const BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5];
// A photo in the four greys of the screen: dots that the eye mixes, a printed pattern, or flat
export function mix(c, w, h, { light = 0, contrast = 0, how = "Dots", turned = false } = {}) {
  const im = c.getImageData(0, 0, w, h), d = im.data, g = new Float32Array(w * h), k = contrast >= 0 ? 1 + contrast / 40 : 1 + contrast / 125;
  for (let i = 0; i < g.length; i++) { const v = ((.299 * d[i * 4] + .587 * d[i * 4 + 1] + .114 * d[i * 4 + 2]) - 128) * k + 128 + light * 1.4; g[i] = Math.min(255, Math.max(0, turned ? 255 - v : v)); }
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const i = y * w + x, v = g[i] + (how === "Print" ? (BAYER[y % 4 * 4 + x % 4] / 15 - .5) * 84 : 0), to = how === "Two tones" ? (v < 128 ? 0 : 255) : Math.min(3, Math.max(0, Math.round(v / 85))) * 85;
    if (how === "Dots" || how === "Two tones") { const e = g[i] - to; if (x + 1 < w) g[i + 1] += e * 7 / 16; if (y + 1 < h) { if (x) g[i + w - 1] += e * 3 / 16; g[i + w] += e * 5 / 16; if (x + 1 < w) g[i + w + 1] += e / 16; } }
    d[i * 4] = d[i * 4 + 1] = d[i * 4 + 2] = to; d[i * 4 + 3] = 255;
  }
  c.putImageData(im, 0, 0);
}

export class Pen {
  constructor(canvas) { this.c = canvas.getContext("2d"); this.hits = []; this.c.fillStyle = PAPER; this.c.fillRect(0, 0, W, H); }
  font(size, o = {}) { this.c.font = `${o.italic ? "italic " : ""}${o.weight || 400} ${size}px ${FACE[o.face || "sans"]}`; }
  wrap(text, width) {
    const out = [];
    for (const part of String(text).split("\n")) {
      let line = "";
      for (let word of part.split(/\s+/)) {
        while (this.c.measureText(word).width > width && word.length > 1) { let n = word.length - 1; while (n > 1 && this.c.measureText(word.slice(0, n)).width > width) n--; if (line) { out.push(line); line = ""; } out.push(word.slice(0, n)); word = word.slice(n); }
        const more = line ? line + " " + word : word; if (this.c.measureText(more).width > width && line) { out.push(line); line = word; } else line = more;
      }
      out.push(line);
    }
    return out;
  }
  // Words from the top y on; gives back where they end
  put(text, x, y, size, o = {}) {
    if (!text) return y; this.font(size, o); const lead = size * (o.lead || 1.25), width = o.width || W; let lines = o.width ? this.wrap(text, width) : String(text).split("\n");
    if (o.max && lines.length > o.max) { lines = lines.slice(0, o.max); let l = lines[o.max - 1]; while (l && this.c.measureText(l + "…").width > width) l = l.slice(0, -1); lines[o.max - 1] = l.trimEnd() + "…"; }
    this.c.fillStyle = o.color || INK; this.c.textAlign = o.align || "left"; const at = o.align === "center" ? x + (o.width ? width / 2 : 0) : o.align === "right" ? x + (o.width ? width : 0) : x;
    lines.forEach((l, i) => this.c.fillText(l, at, y + size * .82 + i * lead)); return y + lines.length * lead;
  }
  // The largest size at which the words have room
  size(text, width, height, most, least, o = {}) { for (let s = most; s > least; s -= 2) { this.font(s, o); const l = this.wrap(text, width); if (l.length * s * (o.lead || 1.25) <= height && String(text).split(/\s+/).every(w => this.c.measureText(w).width <= width)) return s; } return least; }
  box(x, y, w, h, fill = INK, r = 0) { this.c.fillStyle = fill; this.c.beginPath(); this.c.roundRect(x, y, w, h, r); this.c.fill(); }
  edge(x, y, w, h, wide = 2, r = 0, color = INK) { this.c.strokeStyle = color; this.c.lineWidth = wide; this.c.beginPath(); this.c.roundRect(x, y, w, h, r); this.c.stroke(); }
  line(x, y, x2, y2, wide = 2, color = INK, dash = []) { this.c.strokeStyle = color; this.c.lineWidth = wide; this.c.setLineDash(dash); this.c.beginPath(); this.c.moveTo(x, y); this.c.lineTo(x2, y2); this.c.stroke(); this.c.setLineDash([]); }
  disc(x, y, r, fill = INK) { this.c.fillStyle = fill; this.c.beginPath(); this.c.arc(x, y, r, 0, 7); this.c.fill(); }
  ring(x, y, r, wide, share = 1, color = INK) { this.c.strokeStyle = color; this.c.lineWidth = wide; this.c.lineCap = share < 1 ? "round" : "butt"; this.c.beginPath(); this.c.arc(x, y, r, -Math.PI / 2, -Math.PI / 2 + Math.PI * 2 * share); this.c.stroke(); this.c.lineCap = "butt"; }
  tick(x, y, s, wide = 4, color = INK) { this.c.strokeStyle = color; this.c.lineWidth = wide; this.c.lineCap = this.c.lineJoin = "round"; this.c.beginPath(); this.c.moveTo(x, y + s * .55); this.c.lineTo(x + s * .36, y + s * .9); this.c.lineTo(x + s, y + s * .1); this.c.stroke(); this.c.lineCap = "butt"; }
  photo(im, x, y, w, h, r = 0) {
    const k = Math.max(w / im.width, h / im.height), a = w / k, b = h / k, s = document.createElement("canvas"); s.width = Math.round(w); s.height = Math.round(h);
    const c = s.getContext("2d", { willReadFrequently: true }); c.fillStyle = PAPER; c.fillRect(0, 0, s.width, s.height); c.drawImage(im, (im.width - a) / 2, (im.height - b) * .35, a, b, 0, 0, s.width, s.height); mix(c, s.width, s.height);
    this.c.save(); this.c.beginPath(); this.c.roundRect(x, y, w, h, r); this.c.clip(); this.c.drawImage(s, Math.round(x), Math.round(y)); this.c.restore();
  }
  hit(x, y, w, h, does) { this.hits.push({ x, y, w, h, does }); }
  // Code 39, the plain bar code: letters, figures and the dash
  bars(text, x, y, width, h) {
    const code = `*${text.toUpperCase().replace(/[^0-9A-Z-]/g, "").slice(0, 14)}*`, units = code.length * 16 - 1, u = Math.max(1, Math.floor(width / units)); let at = Math.round(x + (width - units * u) / 2);
    for (const ch of code) { [...C39[ch]].forEach((k, i) => { const w = (k === "w" ? 3 : 1) * u; if (i % 2 === 0) this.box(at, y, w, h); at += w; }); at += u; }
  }
}
export const C39 = { 0: "nnnwwnwnn", 1: "wnnwnnnnw", 2: "nnwwnnnnw", 3: "wnwwnnnnn", 4: "nnnwwnnnw", 5: "wnnwwnnnn", 6: "nnwwwnnnn", 7: "nnnwnnwnw", 8: "wnnwnnwnn", 9: "nnwwnnwnn", A: "wnnnnwnnw", B: "nnwnnwnnw", C: "wnwnnwnnn", D: "nnnnwwnnw", E: "wnnnwwnnn", F: "nnwnwwnnn", G: "nnnnnwwnw", H: "wnnnnwwnn", I: "nnwnnwwnn", J: "nnnnwwwnn", K: "wnnnnnnww", L: "nnwnnnnww", M: "wnwnnnnwn", N: "nnnnwnnww", O: "wnnnwnnwn", P: "nnwnwnnwn", Q: "nnnnnnwww", R: "wnnnnnwwn", S: "nnwnnnwwn", T: "nnnnwnwwn", U: "wwnnnnnnw", V: "nwwnnnnnw", W: "wwwnnnnnn", X: "nwnnwnnnw", Y: "wwnnwnnnn", Z: "nwwnwnnnn", "-": "nwnnnnwnw", "*": "nwnnwnwnn" };

const LOTS = [["Great luck", "The door you were going to knock on is already open.", "Say yes before noon."], ["Great luck", "What you built slowly will now move fast.", "Show it to somebody."], ["Great luck", "An old message brings good news.", "Answer it today."], ["Great luck", "Two roads turn out to be the same road.", "Stop comparing. Walk."],
  ["Good luck", "The missing piece is in a drawer you know well.", "Tidy one shelf."], ["Good luck", "Someone speaks well of you where you cannot hear it.", "Return the favour."], ["Good luck", "A short delay saves you a long repair.", "Let the slow one go first."], ["Good luck", "The next chapter is better than this one.", "Read ten more pages."], ["Good luck", "Your second idea is the good one.", "Write both down."],
  ["Some luck", "Rain first, then the clear evening.", "Take the coat."], ["Some luck", "You will find it when you look for something else.", "Look for something else."], ["Some luck", "Half of the worry belongs to somebody else.", "Hand it back kindly."], ["Some luck", "A small sum comes back to you.", "Check the pockets."],
  ["Luck to come", "The seed is fine. It is only winter.", "Water it anyway."], ["Luck to come", "The answer needs one more night.", "Sleep before deciding."], ["Luck to come", "The battery is low, not broken.", "Rest, then try again."],
  ["Careful", "Fast fingers, wrong button.", "Read it twice."], ["Careful", "A loud promise, a quiet excuse.", "Ask for a date."], ["Careful", "You are right, and it will not help.", "Let this one pass."], ["Careful", "The shortcut has been closed.", "Take the long way."]];
const TYPES = { INTJ: ["The long plan", "Sees the end first, then works back to today."], INTP: ["The open question", "Takes ideas apart to see what makes them tick."], ENTJ: ["The first step", "Turns a room full of talk into a list."], ENTP: ["The other side", "Argues for fun and finds the better idea on the way."], INFJ: ["The quiet compass", "Knows where it should go, and who should come along."], INFP: ["The inner page", "Feels first, writes it down, means every word."], ENFJ: ["The warm voice", "Brings people together and remembers their names."], ENFP: ["The bright spark", "Starts ten things because all ten are wonderful."],
  ISTJ: ["The steady hand", "Says it once, does it, and files it."], ISFJ: ["The kept promise", "Notices what you need before you ask."], ESTJ: ["The clear order", "Knows the rules, the time and the way."], ESFJ: ["The full table", "Nobody leaves hungry or unheard."], ISTP: ["The right tool", "Fixes it first, explains it later, maybe."], ISFP: ["The soft colour", "Lives in the moment and makes it beautiful."], ESTP: ["The quick start", "Already doing it while others decide."], ESFP: ["The open window", "Makes an ordinary day feel like a good one."] };

let today = new Date(); const year = today.getFullYear(), inYear = `${year + (today.getMonth() > 5 ? 1 : 0)}-06-01`;
export const setToday = d => { today = d; }, getToday = () => today;
const PHOTO = { k: "photo", label: "Photo", type: "photo" };
function month(p, y, m, x, top, w, o = {}) {  // one month as a grid; gives back where it ends
  const first = (new Date(y, m, 1).getDay() - (o.monday ? 1 : 0) + 7) % 7, n = new Date(y, m + 1, 0).getDate(), cell = w / 7, high = o.high || cell, size = o.size || cell * .46;
  if (o.names) for (let i = 0; i < 7; i++) p.put(DAYS[(i + (o.monday ? 1 : 0)) % 7].slice(0, o.names), x + cell * (i + .5), top - size * 1.7, size * .72, { align: "center", weight: 600, color: DARK });
  for (let d = 1; d <= n; d++) { const k = first + d - 1, cx = x + cell * (k % 7 + .5), cy = top + high * Math.floor(k / 7), now = o.mark && y === year && m === today.getMonth() && d === today.getDate(); if (now) p.disc(cx, cy + size * .52, size * .95); p.put(String(d), cx, cy, size, { align: "center", weight: now ? 600 : 400, color: now ? PAPER : o.color }); }
  return top + high * Math.ceil((first + n) / 7);
}

const BOOSTS = ["Start badly. Then keep going.", "One page is still reading.", "Small steps count double on slow days.", "You have done harder things tired.", "Do it before you feel ready.", "Less noise. More of this.", "Today only needs one good hour.", "Go outside. Come back new.", "Finish one thing.", "Nobody is keeping score but you.", "Slow is a speed.", "Be kind first. Be right later.", "Rest is part of the work.", "The first line is the heavy one.", "Ask the question.", "It gets lighter once you lift it."];
// A stroke of the brush: x, y and how wide, over and over. A dry brush lets the paper through, more the longer it runs.
export function ink(p, s, color, from = 0) {
  const r = { Thin: 5, Medium: 13, Thick: 24 }[s.s] || 13, q = s.p, n = q.length / 3; let far = 0; if (n === 1) return p.disc(q[0], q[1], r * Math.max(.7, q[2]), color);
  for (let i = 1; i < n; i++) {
    const [x, y, w, x2, y2, w2] = q.slice(i * 3 - 3, i * 3 + 3), d = Math.hypot(x2 - x, y2 - y) || .01, steps = Math.ceil(d / 1.5), nx = (y - y2) / d, ny = (x2 - x) / d;
    if (i >= from) for (let k = 0; k <= steps; k++) {
      const a = k / steps, cx = x + (x2 - x) * a, cy = y + (y2 - y) * a, now = r * (w + (w2 - w) * a); if (s.b !== "Dry") { p.disc(cx, cy, now, color); continue; }
      const dry = Math.min(.72, .12 + (far + d * a) / 800); for (let j = -5; j <= 5; j++) { const h = Math.sin((j + 9) * 127.1 + Math.floor((far + d * a) / 22) * 311.7) * 43758.5; if (h - Math.floor(h) > dry * (.5 + Math.abs(j) / 7)) p.disc(cx + nx * j * now / 5, cy + ny * j * now / 5, now / 9 + .5, color); }
    }
    far += d;
  }
}

export const TOOLS = [
  { id: "lyric", name: "Lyric Poster", group: "Delight", about: "The lines you cannot get out of your head.", fields: [{ k: "lines", label: "Lines", type: "area", value: "Paste the lines you love here" }, { k: "song", label: "Song", value: "Song" }, { k: "artist", label: "Artist", value: "Artist" }, PHOTO],
    draw(p, v, m) {
      let top = 56, room = 520; if (m.photo) { p.photo(m.photo, 0, 0, W, 360); top = 396; room = 236; } else p.put("“", 34, 30, 150, { face: "serif", weight: 700 }), top = 150, room = 430;
      const s = p.size(v.lines, W - 80, room, 52, 18, { face: "serif", weight: 700, lead: 1.22 }); p.put(v.lines, 40, top, s, { face: "serif", weight: 700, width: W - 80, lead: 1.22, max: Math.floor(room / s / 1.22) });
      p.line(40, 672, 440, 672, 3); p.put(v.song, 40, 692, 28, { weight: 600, width: 400, max: 1 }); p.put(v.artist, 40, 730, 22, { width: 400, max: 1, color: DARK });
    } },
  { id: "badge", name: "Work Badge", group: "Delight", about: "Your Xteink on a lanyard.", fields: [{ k: "company", label: "Company", value: "Company" }, { k: "name", label: "Name", value: "Your Name" }, { k: "role", label: "Role", value: "Night Reader" }, { k: "no", label: "Number", value: "0042" }, PHOTO],
    draw(p, v, m) {
      p.box(0, 0, W, 172); p.box(190, 26, 100, 20, PAPER, 10); p.put(v.company, 30, 84, p.size(v.company, 420, 50, 40, 18, { weight: 600 }), { weight: 600, color: PAPER, align: "center", width: 420, max: 1 });
      if (m.photo) p.photo(m.photo, 120, 204, 240, 280, 14); else { p.box(120, 204, 240, 280, GREY, 14); p.disc(240, 312, 48, PAPER); p.c.save(); p.c.beginPath(); p.c.roundRect(120, 204, 240, 280, 14); p.c.clip(); p.disc(240, 482, 96, PAPER); p.c.restore(); }
      const s = p.size(v.name, 420, 56, 48, 22, { weight: 600 }), y = p.put(v.name, 30, 512, s, { weight: 600, align: "center", width: 420, max: 1 }); p.put(v.role, 30, y + 4, 26, { align: "center", width: 420, max: 1, color: DARK }); p.bars(v.no || "0", 60, 676, 360, 64); p.put(v.no, 240, 750, 20, { align: "center", face: "mono", weight: 700 });
    } },
  { id: "card", name: "Personal Card", group: "Delight", about: "A visiting card that does not run out.", fields: [{ k: "name", label: "Name", value: "Your Name" }, { k: "does", label: "What you do", value: "What you do" }, { k: "lines", label: "How to reach you", type: "area", value: "mail@example.com\nexample.com" }, PHOTO],
    draw(p, v, m) {
      p.edge(22, 22, 436, 756, 3, 18); if (m.photo) p.photo(m.photo, 50, 50, 132, 132, 66); const s = p.size(v.name, 380, 190, 76, 28, { weight: 600, lead: 1.02 }), y = p.put(v.name, 50, 236, s, { weight: 600, width: 380, lead: 1.02, max: 3 }); p.put(v.does, 50, y + 14, 27, { width: 380, max: 2, color: DARK });
      const l = rows(v.lines).slice(0, 5); p.line(50, 716 - l.length * 40, 430, 716 - l.length * 40, 2); l.forEach((t, i) => p.put(t, 50, 736 - (l.length - i) * 40, p.size(t, 380, 32, 24, 14), { width: 380, max: 1 }));
    } },
  { id: "lot", name: "Draw a Lot", group: "Delight", about: "Ask, then draw a lot. For fun.", fields: [{ k: "ask", label: "Your question", value: "Will it be a good day?" }], action: { label: "Draw a lot", does: v => { let n; do n = Math.floor(Math.random() * LOTS.length); while (n === v.lot); v.lot = n; } },
    draw(p, v) {
      p.edge(30, 30, 420, 740, 4, 0); p.edge(42, 42, 396, 716, 1); p.put(v.ask, 70, 72, 24, { face: "serif", italic: true, align: "center", width: 340, max: 3 }); const l = LOTS[v.lot];
      if (!l) { for (let i = 0; i < 7; i++) { const x = 156 + i * 28, up = i === 3 ? 60 : (i * 37 % 26); p.box(x - 7, 300 - up, 14, 200, i % 2 ? DARK : INK, 4); } p.box(130, 400, 220, 250, INK, 14); p.box(146, 470, 188, 90, PAPER, 6); p.put("LOTS", 240, 490, 44, { align: "center", weight: 600 }); return; }
      p.put(`No. ${v.lot + 1}`, 240, 206, 24, { align: "center", color: DARK }); const s = p.size(l[0], 350, 70, 60, 30, { weight: 600 }); p.put(l[0], 240, 250, s, { align: "center", weight: 600 }); p.line(200, 356, 280, 356, 3); p.put(l[1], 70, 392, 32, { face: "serif", align: "center", width: 340, lead: 1.35 }); p.box(70, 650, 340, 64); p.put(l[2], 70, 667, p.size(l[2], 320, 34, 25, 16, { weight: 500 }), { weight: 500, color: PAPER, align: "center", width: 340, max: 1 });
    } },
  { id: "coin", name: "Decision Coin", group: "Delight", about: "Two answers, one coin.", fields: [{ k: "ask", label: "To decide", value: "Tonight" }, { k: "a", label: "One side", value: "Read" }, { k: "b", label: "Other side", value: "Sleep" }], action: { label: "Flip the coin", does: v => { v.side = crypto.getRandomValues(new Uint8Array(1))[0] & 1 ? "a" : "b"; }, turn: true },
    draw(p, v, m) {
      p.put(v.ask, 40, 70, 34, { align: "center", width: 400, max: 2, weight: 500 }); const wide = Math.max(.04, Math.abs(m.turn ?? 1)), c = p.c, said = v.side ? v[v.side] : "?"; c.save(); c.translate(240, 400); c.scale(wide, 1); p.disc(0, 0, 190); p.ring(0, 0, 172, 3, 1, PAPER); for (let i = 0; i < 60; i++) { c.save(); c.rotate(i * Math.PI / 30); p.box(-1.5, -186, 3, 9, PAPER); c.restore(); }
      const s = p.size(said, 290, 200, 88, 24, { weight: 600, lead: 1.05 }); p.font(s, { weight: 600 }); const n = Math.min(3, p.wrap(said, 290).length); p.put(said, -145, -n * s * .525, s, { weight: 600, align: "center", width: 290, lead: 1.05, max: 3, color: PAPER }); c.restore();
      p.put(v.side ? "The coin has spoken" : `${v.a} or ${v.b}`, 40, 660, 26, { align: "center", width: 400, max: 2, color: DARK });
    } },
  { id: "mbti", name: "MBTI Identity", group: "Delight", about: "Your four letters, large.", fields: [{ k: "type", label: "Type", type: "pick", options: Object.keys(TYPES), value: "INFP" }, { k: "name", label: "Name", value: "" }],
    draw(p, v) {
      const [name, words] = TYPES[v.type] || TYPES.INFP; [...v.type].forEach((l, i) => { const x = i % 2 * 240, y = Math.floor(i / 2) * 240, dark = i === 0 || i === 3; if (dark) p.box(x, y, 240, 240); p.put(l, x + 120, y + 34, 190, { align: "center", weight: 600, color: dark ? PAPER : INK }); }); p.line(0, 480, W, 480, 3);
      const y = p.put(name, 36, 520, 44, { weight: 600, width: 408, lead: 1.1 }); p.put(words, 36, y + 12, 27, { width: 408, lead: 1.35, color: DARK }); p.put(v.name, 36, 740, 22, { width: 408, max: 1 });
    } },
  { id: "receipt", name: "Receipt", group: "Creation", about: "A receipt for your day.", fields: [{ k: "shop", label: "Shop", value: "Sunday" }, { k: "items", label: "What and how much, one a line", type: "area", value: "Coffee 2\nPages read 48\nMessages ignored 7\nNap 1" }, { k: "unit", label: "Sign in front of the numbers", value: "" }, { k: "end", label: "Last line", value: "Thank you, come again" }],
    draw(p, v) {
      const m = { face: "mono", weight: 700 }; let y = p.put(v.shop, 40, 48, p.size(v.shop, 400, 60, 50, 22, m), { ...m, align: "center", width: 400, max: 1 }); y = p.put(`${iso(today)}   ${two(new Date().getHours())}:${two(new Date().getMinutes())}`, 240, y + 4, 21, { ...m, align: "center" }) + 18; p.line(40, y, 440, y, 3, INK, [9, 7]); y += 22; let sum = 0, any = false;
      for (const r of rows(v.items).slice(0, 11)) { const f = r.match(/^(.*?)[\s]+(-?\d+(?:[.,]\d+)?)$/); if (f) { sum += Number(f[2].replace(",", ".")); any = true; } p.put(f ? f[1] : r, 40, y, 23, { ...m, width: f ? 270 : 400, max: 1 }); if (f) p.put(v.unit + f[2], 440, y, 23, { ...m, align: "right" }); y += 38; }
      p.line(40, y + 6, 440, y + 6, 3, INK, [9, 7]); if (any) { p.put("TOTAL", 40, y + 28, 32, m); p.put(v.unit + (Number.isInteger(sum) ? sum : sum.toFixed(2)), 440, y + 28, 32, { ...m, align: "right" }); }
      p.bars(iso(today), 40, 662, 400, 60); p.put(v.end, 40, 738, 21, { ...m, align: "center", width: 400, max: 1 });
    } },
  { id: "cover", name: "Create Book Cover", group: "Creation", about: "For a book that came without one.", fields: [{ k: "title", label: "Title", type: "area", value: "The Title" }, { k: "by", label: "Author", value: "Author" }, { k: "look", label: "Look", type: "pick", options: ["Band", "Rings", "Night", "Plain", "See-through"], value: "Rings" }, PHOTO], note: "See-through: the page you were reading stays visible behind it while the Xteink sleeps. A PNG photo keeps its own see-through parts.", clear: v => v.look === "See-through",
    draw(p, v, m) {
      if (v.look === "See-through") {
        p.c.clearRect(0, 0, W, H); if (m.photo) { const k = Math.min(W / m.photo.width, H / m.photo.height), w = m.photo.width * k, h = m.photo.height * k; p.c.filter = "grayscale(1)"; p.c.drawImage(m.photo, (W - w) / 2, (H - h) / 2, w, h); p.c.filter = "none"; return; }
        p.edge(12, 12, 456, 776, 24, 0); p.edge(33, 33, 414, 734, 3, 0); p.box(12, 560, 456, 228); p.disc(240, 560, 58); p.ring(240, 560, 44, 3, 1, PAPER); p.box(222, 540, 36, 44, PAPER, 3); p.line(240, 540, 240, 584, 3); const s = p.size(v.title, 380, 96, 50, 20, { face: "serif", weight: 700, lead: 1.1 }), y = p.put(v.title, 50, 630, s, { face: "serif", weight: 700, lead: 1.1, width: 380, align: "center", color: PAPER, max: Math.floor(96 / s / 1.1) }); p.put(v.by, 50, y + 8, 23, { face: "serif", width: 380, align: "center", max: 1, color: PAPER }); return;
      }
      const night = v.look === "Night", o = { face: "serif", weight: 700, lead: 1.1 }, ink = night ? PAPER : INK; if (night) p.box(0, 0, W, H); if (m.photo) p.photo(m.photo, 0, 0, W, 470);
      else if (v.look === "Rings") for (let r = 30; r < 430; r += 26) p.ring(240, 235, r, r % 52 ? 5 : 11, 1); else if (night) { p.disc(330, 170, 78, PAPER); p.disc(300, 152, 70, INK); for (let i = 0; i < 46; i++) p.disc((i * 197) % 470 + 5, (i * 131) % 430 + 12, i % 5 ? 1.6 : 3, PAPER); } else if (v.look === "Band") { p.box(0, 0, 118, H); }
      const x = v.look === "Band" && !m.photo ? 146 : 36, w = W - x - 32, low = v.look === "Plain" || v.look === "Band" && !m.photo; if (!low) p.box(0, 470, W, 330, night ? INK : PAPER); const top = low ? 110 : 500, room = low ? 420 : 190, s = p.size(v.title, w, room, 74, 24, o), y = p.put(v.title, x, top, s, { ...o, width: w, max: Math.floor(room / s / 1.1), color: ink });
      p.line(x, y + 16, x + 70, y + 16, 4, ink); p.put(v.by, x, 728, 27, { face: "serif", width: w, max: 1, color: ink });
    } },
  { id: "todo", name: "Todo List", group: "Creation", about: "What today is for. Tap a line to tick it off.", note: "Start a line with ! when it matters most.", fields: [{ k: "list", label: "One a line", type: "area", value: "! Finish the chapter\nCall the shop\nWater the plants\nEarly night" }], action: { label: "Untick all", does: v => { v.done = {}; } },
    draw(p, v) {
      const list = rows(v.list).slice(0, 10).map(t => ({ t: t.replace(/^!\s*/, ""), hot: t[0] === "!" })), done = v.done ||= {}, high = Math.min(66, 560 / Math.max(1, list.length)), n = String(today.getDate()); p.put(n, 28, 22, 116, { weight: 600 }); const x = 44 + p.c.measureText(n).width; p.put(DAYS[today.getDay()], x, 40, 34, { weight: 600 }); p.put(MONTHS[today.getMonth()], x, 82, 26, { color: DARK });
      p.put(`${list.filter(i => done[i.t]).length} of ${list.length}`, 452, 86, 24, { align: "right", color: DARK }); p.line(28, 150, 452, 150, 4);
      list.forEach(({ t, hot }, i) => { const y = 178 + i * high, off = done[t]; if (hot && !off) p.box(28, y - 9, 424, Math.min(52, high - 6), INK, 8); const ink = hot && !off ? PAPER : off ? GREY : INK; p.edge(42, y + 3, 26, 26, 3, 13, ink); if (off) p.tick(47, y + 5, 17, 4, GREY); p.put(t, 86, y, 28, { width: 350, max: 1, weight: hot ? 600 : 400, color: ink }); if (off) { p.font(28, { weight: hot ? 600 : 400 }); p.line(84, y + 17, 90 + Math.min(350, p.c.measureText(t).width), y + 17, 2, GREY); } p.hit(20, y - 12, 440, high, () => { if (off) delete done[t]; else done[t] = 1; }); });
    } },
  { id: "boost", name: "Motivation Boost", group: "Creation", about: "A short push for the day.", fields: [{ k: "own", label: "Your own words, or leave it empty", value: "" }, { k: "look", label: "Look", type: "pick", options: ["Night", "Paper", "Rays"], value: "Rays" }], action: { label: "Another one", does: v => { let n; do n = Math.floor(Math.random() * BOOSTS.length); while (n === (v.n ?? 0)); v.n = n; v.own = ""; } },
    draw(p, v) {
      const night = v.look === "Night", rays = v.look === "Rays", text = v.own || BOOSTS[v.n ?? 0], c = p.c; if (night) p.box(0, 0, W, H);
      if (rays) { c.save(); c.beginPath(); c.rect(0, 0, W, 330); c.clip(); c.fillStyle = INK; for (let i = 0; i < 18; i++) { const a = Math.PI + i * Math.PI / 18, b = a + Math.PI / 36; c.beginPath(); c.moveTo(240, 330); c.lineTo(240 + 700 * Math.cos(a), 330 + 700 * Math.sin(a)); c.lineTo(240 + 700 * Math.cos(b), 330 + 700 * Math.sin(b)); c.fill(); } p.disc(240, 330, 118, PAPER); p.disc(240, 330, 96); c.restore(); p.box(0, 326, W, 8); }
      const top = rays ? 376 : 60, room = rays ? 380 : 660, o = { weight: 600, lead: 1.04 }, s = p.size(text, 416, room, rays ? 92 : 124, 26, o); p.font(s, o); p.put(text, 32, rays ? top : Math.max(60, 750 - p.wrap(text, 416).length * s * 1.04), s, { ...o, width: 416, max: Math.floor(room / s / 1.04), color: night ? PAPER : INK });
    } },
  { id: "brush", name: "Brush Calligraphy", group: "Creation", about: "Write on the screen with your finger.", strokes: true, fields: [{ k: "brush", label: "Brush", type: "pick", options: ["Soft", "Firm", "Dry"], value: "Soft" }, { k: "size", label: "Size", type: "pick", options: ["Thin", "Medium", "Thick"], value: "Medium" }, { k: "paper", label: "Paper", type: "pick", options: ["Plain", "Squares", "Lines", "Night"], value: "Plain" }],
    action: [{ label: "Undo", does: v => { v.strokes = (v.strokes || []).slice(0, -1); } }, { label: "Clear", does: v => { v.strokes = []; } }],
    draw(p, v) {
      if (v.paper === "Night") p.box(0, 0, W, H); if (v.paper === "Lines") for (let y = 100; y < H; y += 100) p.line(30, y, 450, y, 1, GREY);
      if (v.paper === "Squares") for (let i = 0; i < 6; i++) { const x = 20 + i % 2 * 220, y = 70 + Math.floor(i / 2) * 220; p.edge(x, y, 220, 220, 2, 0, GREY); for (const l of [[0, 0, 220, 220], [220, 0, 0, 220], [110, 0, 110, 220], [0, 110, 220, 110]]) p.line(x + l[0], y + l[1], x + l[2], y + l[3], 1, GREY, [6, 8]); }
      for (const s of v.strokes || []) ink(p, s, v.paper === "Night" ? PAPER : INK);
    } },
  { id: "convert", name: "Book Conversion", group: "Tool", about: "Word, PDF, web pages, FictionBook and text become books for the Xteink." },
  { id: "font", name: "XTEINK Font Builder", group: "Tool", about: "Put your own font on the Xteink." },
  { id: "nano", name: "My Xteink Nano", group: "Tool", about: "Your Xteink, small, on this screen. Tap it to use it." },
  { id: "month", name: "Calendar Poster", group: "Calendar", about: "This month, large.", fields: [{ k: "month", label: "Month", type: "month", value: iso(today).slice(0, 7) }, { k: "monday", label: "The week starts on", type: "pick", options: ["Monday", "Sunday"], value: "Sunday" }, { k: "note", label: "A line below", value: "" }, PHOTO],
    draw(p, v, m) { const [y, n] = v.month.split("-").map(Number); if (!y || !n) return; let top = 40; if (m.photo) { p.photo(m.photo, 0, 0, W, 300); top = 318; } const s = m.photo ? 50 : p.size(MONTHS[n - 1], 326, 100, 76, 40, { weight: 600 }); p.put(MONTHS[n - 1], 28, top, s, { weight: 600 }); p.put(String(y), 452, top + (s - 34) * .82, 34, { align: "right", color: DARK }); const from = top + (m.photo ? 118 : 200); month(p, y, n - 1, 14, from, 452, { names: 3, size: 30, high: m.photo ? 52 : 74, mark: true, monday: v.monday === "Monday" }); p.put(v.note, 28, 752, 23, { width: 424, max: 1 }); } },
  { id: "count", name: "Countdown", group: "Calendar", about: "Days until the day.", note: "It counts from today. Send it again for a new number.", fields: [{ k: "what", label: "Until", value: "The holidays" }, { k: "when", label: "Day", type: "date", value: inYear }, PHOTO],
    draw(p, v, m) { const d = day(v.when); if (!d) return; const n = apart(today, d); if (m.photo) p.photo(m.photo, 0, 0, W, 330); const y = m.photo ? 356 : 210, s = p.size(String(Math.abs(n)), 430, 300, 260, 90, { weight: 600, lead: 1 }); p.put(n < 0 ? "Since" : n ? "Until" : "Today", 28, y - (m.photo ? 0 : 130), 28, { color: DARK }); p.put(v.what, 28, y - (m.photo ? -32 : 94), 40, { weight: 600, width: 424, max: 2, lead: 1.1 }); p.put(String(Math.abs(n)), 22, m.photo ? 460 : 290, Math.min(s, m.photo ? 220 : 260), { weight: 600, lead: 1 }); p.put(Math.abs(n) === 1 ? "day" : "days", 28, 676, 40, { weight: 500 }); p.put(spoken(d), 28, 744, 23, { color: DARK }); } },
  { id: "year", name: "Year Calendar", group: "Calendar", about: "The whole year, and how much of it is gone.", note: "It shows the year as it is today.", fields: [{ k: "year", label: "Year", type: "number", value: String(year) }, { k: "look", label: "Look", type: "pick", options: ["Dots", "Months"], value: "Dots" }, { k: "monday", label: "The week starts on", type: "pick", options: ["Monday", "Sunday"], value: "Sunday" }],
    draw(p, v) {
      const y = Math.min(9999, Math.max(1900, Number(v.year) || year)), n = apart(new Date(y, 0, 1), new Date(y + 1, 0, 1)), gone = Math.min(n, Math.max(0, apart(new Date(y, 0, 1), today) + 1)); p.put(String(y), 28, 28, 72, { weight: 600 });
      if (v.look === "Months") { for (let m = 0; m < 12; m++) { const x = 24 + m % 3 * 148, t = 136 + Math.floor(m / 3) * 164; p.put(MONTHS[m], x + 4, t, 19, { weight: 600 }); month(p, y, m, x, t + 32, 136, { size: 13.5, high: 20, mark: true, monday: v.monday === "Monday" }); } return; }
      p.put(gone < n ? `${n - gone} ${n - gone === 1 ? "day" : "days"} left` : "All gone", 452, 56, 27, { align: "right" }); for (let i = 0; i < n; i++) { const x = 38 + i % 17 * 25.25, t = 150 + Math.floor(i / 17) * 26.8; if (i === gone - 1) { p.ring(x, t, 8.5, 4); } else if (i < gone) p.disc(x, t, 8.5); else p.ring(x, t, 7, 2, 1, GREY); } p.put(`${Math.floor(100 * gone / n)} %`, 28, 750, 24, { weight: 600 });
    } },
  { id: "life", name: "Life Calendar", group: "Calendar", about: "Your life in weeks. A row is a year.", fields: [{ k: "born", label: "Born on", type: "date", value: "1995-01-01" }, { k: "years", label: "Years to show", type: "number", value: "90" }],
    draw(p, v) { const b = day(v.born); if (!b) return; const n = Math.min(110, Math.max(20, Number(v.years) || 90)), lived = Math.max(0, apart(b, today)), age = lived / 365.2425, high = 640 / n, wide = 412 / 52, r = Math.min(high, wide) * .74; p.put("Life in weeks", 28, 24, 38, { weight: 600 }); p.put(`${Math.floor(lived / 7).toLocaleString("en")} weeks so far`, 28, 72, 22, { color: DARK }); for (let y = 0; y < n; y++) { if (y % 10 === 0) p.put(String(y), 32, 118 + y * high - 3, 13, { align: "right", color: DARK }); for (let w = 0; w < 52; w++) { const x = 42 + w * wide, t = 118 + y * high; if (y + w / 52 < age) p.box(x, t, r, r); else p.edge(x + .5, t + .5, r - 1, r - 1, 1, 0, GREY); } } } },
  { id: "review", name: "Highlight Review", pick: true, group: "Reading & Habits", about: "Your reading highlights back, one a day.", mine: true, action: { label: "Another one", does: v => { v.n = (v.n || 0) + 1; } }, fields: [], draw(p, v, m) { const all = m.mine?.highlights || []; if (!all.length) return empty(p, "No highlights yet", "Mark a sentence in a book on your Xteink, then get them here."); const h = all[(apart(new Date(2026, 0, 1), today) + (v.n || 0)) % all.length]; quote(p, h.text, h.book); } },
  { id: "quest", name: "The Reading Quest", pick: true, group: "Reading & Habits", about: "Your reading goal and how close you are.", mine: true, fields: [{ k: "goal", label: "Minutes a day", type: "number", value: "20" }],
    draw(p, v, m) {
      const days = m.mine?.reading?.days || {}, goal = Math.max(1, Number(v.goal) || 20), at = i => { const d = new Date(today); d.setDate(d.getDate() - i); return d; }, min = d => Math.round((days[iso(d)] || 0) / 60), now = min(today); let run = 0; for (let i = min(today) >= goal ? 0 : 1; min(at(i)) >= goal; i++) run++;
      p.put("The Reading Quest", 240, 40, 34, { align: "center", weight: 600 }); p.ring(240, 272, 140, 8, 1, GREY); if (now) p.ring(240, 272, 140, 26, Math.min(.9999, now / goal)); p.put(String(now), 240, 206, 100, { align: "center", weight: 600 }); p.put(`of ${goal} minutes today`, 240, 318, 22, { align: "center" }); const top = Math.max(goal, ...[...Array(7).keys()].map(i => min(at(i))));
      for (let i = 6; i >= 0; i--) { const x = 48 + (6 - i) * 58, n = min(at(i)), h = Math.max(3, 150 * n / top); p.box(x, 640 - h, 36, h, n >= goal ? INK : GREY, 3); p.put(DAYS[at(i).getDay()][0], x + 18, 652, 21, { align: "center", weight: 600 }); } p.line(36, 640 - 150 * goal / top, 444, 640 - 150 * goal / top, 2, INK, [5, 6]); p.put(run ? `${run} ${run === 1 ? "day" : "days"} in a row` : "A new row starts today", 240, 716, 30, { align: "center", weight: 500 });
    } },
  { id: "journal", name: "Life Journal", pick: true, group: "Reading & Habits", about: "A simple habit tracker. Tap a day to tick it.", fields: [{ k: "habits", label: "Habits, one a line", type: "area", value: "Read\nWalk\nWater\nSleep before 12" }],
    draw(p, v) {
      const y = today.getFullYear(), m = today.getMonth(), n = new Date(y, m + 1, 0).getDate(), list = rows(v.habits).slice(0, 5), done = v.done ||= {}, part = 660 / Math.max(1, list.length); p.put(MONTHS[m], 28, 26, 46, { weight: 600 }); p.put(String(y), 452, 44, 26, { align: "right", color: DARK });
      list.forEach((h, k) => { const t = 108 + k * part, cell = 424 / 16, r = Math.min(10.5, part / 7), step = Math.min(34, part * .28); let count = 0; for (let d = 1; d <= n; d++) { const key = `${iso(new Date(y, m, d))} ${h}`, x = 28 + cell * ((d - 1) % 16 + .5), cy = t + 58 + Math.floor((d - 1) / 16) * step; if (done[key]) { p.disc(x, cy, r); count++; } else p.ring(x, cy, r - 1, d === today.getDate() ? 4 : 1.5, 1, d > today.getDate() ? GREY : INK); if (d <= today.getDate()) p.hit(x - cell / 2, cy - step / 2, cell, step, () => { if (done[key]) delete done[key]; else done[key] = 1; }); } p.put(h, 28, t, 27, { weight: 500, width: 330, max: 1 }); p.put(`${count} of ${n}`, 452, t + 5, 20, { align: "right", color: DARK }); });
    } },
  { id: "check", name: "Checklister", pick: true, group: "Reading & Habits", about: "A checklist for the sleep screen. Tap a line to tick it.", fields: [{ k: "title", label: "Title", value: "Today" }, { k: "list", label: "One a line", type: "area", value: "Water the plants\nReturn the book\nCall home" }], action: { label: "Start again", does: v => { v.done = {}; } },
    draw(p, v) { const list = rows(v.list).slice(0, 12), done = v.done ||= {}, high = Math.min(74, 610 / Math.max(1, list.length)), left = list.filter(t => !done[t]).length; p.put(v.title, 32, 34, 50, { weight: 600, width: 416, max: 1 }); p.put(list.length ? left ? `${left} to go` : "All done" : "", 32, 98, 24, { color: DARK }); list.forEach((t, i) => { const y = 150 + i * high; p.edge(34, y + 4, 30, 30, 3, 6); if (done[t]) p.tick(39, y + 5, 24, 5); p.put(t, 84, y + 3, 28, { width: 364, max: 1, color: done[t] ? GREY : INK }); p.hit(20, y - 8, 440, high, () => { if (done[t]) delete done[t]; else done[t] = 1; }); }); } },
  { id: "fonts", name: "Free Fonts", group: "Resources", about: "Free fonts for your books." }, { id: "words", name: "Word Bank", group: "Resources", about: "The words you looked up while reading." }, { id: "sites", name: "Custom book sites", group: "Resources", about: "Add a library or shop with an OPDS address. It then stands in the Book Store." },
];
export function quote(p, text, from) { const o = { face: "serif", lead: 1.32 }, s = p.size(text, 392, 500, 54, 19, o); p.put("“", 34, 44, 170, { face: "serif", weight: 700 }); const y = p.put(text, 44, 172, s, { ...o, width: 392, max: Math.floor(500 / s / 1.32) }); if (from) { p.line(44, Math.max(y + 18, 690), 104, Math.max(y + 18, 690), 4); p.put(from, 44, 712, 23, { width: 392, max: 2, weight: 500 }); } }
export function empty(p, head, words) { p.edge(40, 250, 400, 300, 3, 16); p.put(head, 60, 316, 34, { align: "center", width: 360, weight: 600 }); p.put(words, 70, 386, 24, { align: "center", width: 340, lead: 1.35, color: DARK }); }

// The icons: one path each, in a gradient of grey
export const ICONS = {
  lyric: '<path fill-rule="evenodd" d="M6 1h12a5 5 0 0 1 5 5v7.500c-4-3-7-1-10 1S5 17 1 14V6a5 5 0 0 1 5-5Zm0 5v1.600h6.500V6Zm0 3.800v1.600h4V9.800Z"/><path d="M1 16.500c4 2 8 1 11.500-1.200S19 13 23 16v2a5 5 0 0 1-5 5H6a5 5 0 0 1-5-5Z"/>',
  badge: '<path fill-rule="evenodd" d="M4 0h16a1.500 1.500 0 0 1 1.500 1.500v21A1.500 1.500 0 0 1 20 24H4a1.500 1.500 0 0 1-1.500-1.500v-21A1.500 1.500 0 0 1 4 0Zm4 2v1.800h8V2Zm4 7a3.200 3.200 0 1 0 0 6.400A3.200 3.200 0 0 0 12 9Zm-6 13h12c-.4-3.400-2.800-5-6-5s-5.600 1.600-6 5Z"/>',
  card: '<path fill-rule="evenodd" d="M1 3h22a1 1 0 0 1 1 1v16a1 1 0 0 1-1 1H1a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1Zm7 4a3 3 0 1 0 0 6 3 3 0 0 0 0-6Zm-5 11h10c-.3-2.800-2.200-4-5-4s-4.700 1.200-5 4ZM14 8v2h7V8Zm0 4v2h5v-2Z"/>',
  lot: '<path fill-rule="evenodd" d="M4 0h16a3 3 0 0 0 3 3v18a3 3 0 0 0-3 3H4a3 3 0 0 0-3-3V3a3 3 0 0 0 3-3Zm7 5v3H7v2h4v2H6v2h12v-2h-5v-2h4V8h-4V5Zm-3.500 11L6 19.500h2L9.200 16Zm3.600 0v3.500h1.800V16Zm3.700 0 1.200 3.500h2L16.500 16Z"/>',
  coin: '<path fill-rule="evenodd" d="M12 0a12 12 0 1 1 0 24 12 12 0 0 1 0-24ZM7 5l3.300 5H7v2h4v1.500H7v2h4V19h2v-3.500h4v-2h-4V12h4v-2h-3.300L17 5h-2.400L12 9 9.400 5Z"/>',
  mbti: '<path fill-rule="evenodd" d="M12 0a12 12 0 0 1 11.800 10C17 9.500 12.500 14.500 12.600 24A12 12 0 0 1 12 0ZM7.500 7a1.700 1.700 0 1 0 0 3.400 1.700 1.700 0 0 0 0-3.400Zm8 0a1.700 1.700 0 1 0 0 3.400 1.700 1.700 0 0 0 0-3.400ZM5 13c.8 3 2.800 4.600 5.800 5l.6-1.900c-2.200-.3-3.600-1.400-4.400-3.400Z"/><path d="M23.900 12.500C18.500 12.500 15 16.500 15 23.500c4.800-1.300 8.300-5.500 8.900-11Z"/>',
  receipt: '<path d="m3 2 3 2.500L9 2l3 2.500L15 2l3 2.500L21 2v13H5v5H3Z"/><path d="M7 17h16v2.500a3 3 0 0 1-3 3H5.500c1-.7 1.500-1.600 1.500-3Z"/>',
  cover: '<path d="M5 0h18v16H5c-1.500 0-2.800.5-3.800 1.400V4A4 4 0 0 1 5 0Z"/><path fill-rule="evenodd" d="M5 17.500h18V24H5a3.200 3.200 0 0 1 0-6.500Zm0 1.800a1.400 1.400 0 0 0 0 2.900h16.500v-2.900Z"/>',
  todo: '<path fill-rule="evenodd" d="M4 0h16a4 4 0 0 1 4 4v16a4 4 0 0 1-4 4H4a4 4 0 0 1-4-4V4a4 4 0 0 1 4-4Zm.8 6.200L3.500 7.600 6.600 10.500l4.400-4.300-1.400-1.400-3 3ZM13 6.500v2.200h7.500V6.500Zm-8.200 8.700-1.300 1.400 3.100 2.900 4.400-4.300-1.400-1.400-3 3ZM13 15.500v2.200h7.500v-2.200Z"/>',
  boost: '<path d="M14 0 3 13.500h7L8.500 24 21 9.500h-7.500Z"/>',
  brush: '<path d="M20.500.500c1.700-1 3.700 1 2.700 2.700L13.500 15.500 8.500 10.500Z"/><path d="M7 12l5 5c.4 4-3.500 7-12 6.500C3 21.500 1 13 7 12Z"/>',
  convert: '<path fill-rule="evenodd" d="M2 0h14l6 6v18H2Zm10 7a6 6 0 0 0-5.800 4.500l2 .5A4 4 0 0 1 14 10l-1.500 1.500H18V6l-2 2a6 6 0 0 0-4-1Zm-6 6.500V19l2-2a6 6 0 0 0 9.800-3.500l-2-.5A4 4 0 0 1 10 15l1.500-1.500Z"/>',
  font: '<path d="M0 5.500 5.500 0 10 4.500 8 6.500l1.500 1.500 2-2 1.500 1.500-3 3 1.500 1.500 2-2L15 11.500l-3 3 1.500 1.500 2-2 8.500 8.500V24h-5.500ZM17 1l6 6-4.500 4.500-6-6ZM5.500 12.500l6 6L6 24H0v-6Z"/>',
  nano: '<path fill-rule="evenodd" d="M5 0h14a5 5 0 0 1 5 5v14a5 5 0 0 1-5 5H5a5 5 0 0 1-5-5V5a5 5 0 0 1 5-5Zm2 6v12h10V6Z"/>',
  month: '<path d="M5 0h2.500v2h9V0H19v2h3a2 2 0 0 1 2 2v5H0V4a2 2 0 0 1 2-2h3ZM0 11h24v11a2 2 0 0 1-2 2H2a2 2 0 0 1-2-2Z"/>',
  count: '<path d="M7 0h10v2.500H7Z"/><path fill-rule="evenodd" d="M12 4c2.200 0 4.200.6 5.900 1.700l1.600-1.600 1.700 1.700-1.500 1.600A10 10 0 1 1 12 4Zm-1.200 4v7h2.400V8Z"/>',
  year: '<path fill-rule="evenodd" d="M12 0a12 12 0 1 1 0 24 12 12 0 0 1 0-24Zm0 4v8l5.600 5.700A8 8 0 0 0 12 4Z"/>',
  life: '<path fill-rule="evenodd" d="M2 0h20v2.500h-2C20 8 17.500 10 14.500 12c3 2 5.500 4 5.500 9.500h2V24H2v-2.500h2C4 16 6.500 14 9.500 12 6.500 10 4 8 4 2.500H2Zm4.500 2.500c0 1.700.3 3 .9 4h9.200c.6-1 .9-2.300.9-4ZM12 14l-4 4.500h8Z"/>',
  fonts: '<path d="M1 0h22v7h-2.500C20 4.500 18.500 3.500 16 3.500h-1.500V19c0 1.600 1 2.200 3 2.300V24h-11v-2.700c2-.1 3-.7 3-2.300V3.500H8C5.500 3.500 4 4.500 3.500 7H1Z"/>',
  words: '<path fill-rule="evenodd" d="M4 1h13a4 4 0 0 1 4 4v14a4 4 0 0 1-4 4H4a4 4 0 0 1-4-4V5a4 4 0 0 1 4-4Zm2.500 7L3 17h2.200l.6-1.700h3l.6 1.700h2.200L8 8Zm.8 2.600.9 2.900H6.400ZM12.500 8v9h3.600c1.900 0 3-1 3-2.600 0-1-.5-1.800-1.400-2.100.6-.4 1-1 1-1.900 0-1.500-1-2.400-2.900-2.400Zm2 1.600h1c.8 0 1.200.3 1.200.9s-.4 1-1.200 1h-1Zm0 3.500h1.300c.9 0 1.300.4 1.300 1.100s-.4 1.100-1.300 1.100h-1.300Z"/><path d="M21 2.500a5 5 0 0 1 2.500 4v11a5 5 0 0 1-2.500 4Z"/>',
  sites: '<path d="M1 4h6.500a3 3 0 1 1 6 0H21v7a3.200 3.200 0 1 0 0 6.300V24H1Z"/>',
  review: '<path d="M2 8c0-4 2-6.300 6-7l.4 1.600C6.600 3.200 5.700 4 5.500 5.300H8V11H2ZM11 8c0-4 2-6.300 6-7l.4 1.600c-1.800.6-2.700 1.400-2.900 2.700H17V11h-6ZM2 14h20v2H2ZM2 18h20v2H2ZM2 22h13v2H2Z"/>',
  quest: '<path fill-rule="evenodd" d="M12 0a12 12 0 1 1 0 24 12 12 0 0 1 0-24Zm0 3.500a8.500 8.500 0 1 0 0 17 8.500 8.500 0 0 0 0-17Z"/><path d="M12 7a5 5 0 1 1 0 10 5 5 0 0 1 0-10Z"/>',
  journal: '<path fill-rule="evenodd" d="M4 1h2.500v2h11V1H20v2h2a2 2 0 0 1 2 2v16a2 2 0 0 1-2 2H2a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h2ZM0 8v1.800h24V8Zm7 6-1.600 1.600L11 21l8-7.600-1.600-1.600L11 17.800Z"/>',
  check: '<path fill-rule="evenodd" d="M8 0h8v2h4a2 2 0 0 1 2 2v18a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h4ZM5 8v4h4V8Zm6 1v2h8V9Zm-6 6v4h4v-4Zm6 1v2h8v-2Z"/>',
};
