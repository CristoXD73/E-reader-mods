// Makes German.cards, the one file the game on the real reader needs: every card face, the bought pictures and the
// letters, as black and white dots. Only for tools/make_reader_game.py, which opens this page and stores what it sends.
//
// All numbers little-endian. Pictures are kept standing on their side (one run of bytes per column, left to right,
// top dot in the highest bit), because that is how the reader's panel is wired; 1 = black.
//   0   "GCRD", u32 version, u32 words, u32 where the faces start, u16 card width, u16 card height, u32 size of the start part
//   32  64 pictures:  u32 where, u16 width, u16 height, u32 1 = a second layer follows that says which dots belong to it
//   800 4 letter sizes: u32 where, u16 height, u16 letters
//   then per word one byte: m, f, n, p or 0; then the start part's pictures and letters, the pictures loaded when needed, the faces
import { face } from './x4face.js';
import { W, H, words, snapshot, load } from './bake.js';
import { TROUPE, SAD } from './sprites.js';

const $ = q => document.querySelector(q), COL = H / 8;
const sheets = Object.fromEntries(await Promise.all(['jokers', 'packs', 'decks', 'tarots'].map(async n => [n, await load(`art/${n}.png`)])));
const BACKS = [[0, 0], [2, 0], [2, 2], [2, 1], [2, 5], [3, 1], [2, 3]], PACKS = [[8, 0], [6, 1], [6, 2], [6, 3], [6, 0], [8, 1], [8, 2]];
export const ID = { table: 0, troupe: 1, sad: 7, bigJoker: 8, bigRocket: 9, corner: 10, start: 11, packs: 11, backs: 18, tarots: 25, end: 47 };

const g2 = document.createElement('canvas').getContext('2d', { willReadFrequently: true });
const stand = (w, h, dot) => {                                         // dots to bytes, on its side
  const s = Math.ceil(h / 8), b = new Uint8Array(w * s);
  for (let x = 0; x < w; x++) for (let y = 0; y < h; y++) if (dot(x, y)) b[x * s + (y >> 3)] |= 128 >> (y & 7);
  return b;
};
const tone = (v, x, y) => v > 205 ? 0 : v > 140 ? x % 2 === 0 && y % 2 === 0 : v > 100 ? (x + y) % 2 : v > 82 ? !(x % 2 === 0 && y % 2 === 0) : 1;
function sprite(sheet, [row, col], w, h, edge = 0, dim = 1) {                // one of the bought pictures, every dot w/71 times as large, with a black edge
  const c = g2.canvas; c.width = w; c.height = h;
  g2.imageSmoothingEnabled = false;
  g2.drawImage(sheets[sheet], col * 71, row * 95, 71, 95, 0, 0, w, h);
  const d = g2.getImageData(0, 0, w, h).data, at = (x, y) => (y * w + x) * 4, on = (x, y) => x >= 0 && y >= 0 && x < w && y < h && d[at(x, y) + 3] > 127;
  const rim = (x, y) => edge && !(on(x - edge, y) && on(x + edge, y) && on(x, y - edge) && on(x, y + edge));
  return { w, h, ink: stand(w, h, (x, y) => on(x, y) && (rim(x, y) || tone((d[at(x, y)] * .3 + d[at(x, y) + 1] * .59 + d[at(x, y) + 2] * .11) * dim, x, y))), mask: stand(w, h, on) };
}
// The table: the swirling paint, in light dots so the cards stand out.
function table() {
  const B = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5], w = 480, h = 800;
  const paint = (px, py) => {
    let x = (px - w / 2) / 420, y = (py - h / 2) / 420; const r = Math.hypot(x, y), a = Math.atan2(y, x) + 2.6 * Math.exp(-r * 1.1) - r * .9;
    x = r * Math.cos(a) * 3.2; y = r * Math.sin(a) * 3.2;
    let p = x + y, q = x - y;
    for (let i = 0; i < 5; i++) { p += Math.sin(Math.max(x, y)) + x; q += Math.sin(Math.min(x, y)) * .6; x += .5 * Math.cos(5.1 + .35 * q + i * .7); y += .5 * Math.sin(p * .55 - i * .3); x -= Math.cos(x + y) * .45; y -= Math.sin(x * .7 - y) * .45; }
    return .5 + .5 * Math.sin(Math.hypot(x, y) * 1.7 + p * .12);
  };
  return { w, h, ink: stand(w, h, (x, y) => { const v = paint(x - x % 3, y - y % 3); return (v > .72 ? 7 : v > .45 ? 3 : v > .25 ? 1 : 0) > B[(y & 3) * 4 + (x & 3)]; }) };
}
function letters(size) {
  const chars = [...Array(95).keys()].map(i => String.fromCharCode(32 + i)).concat([...'ÄÖÜäöüß×·–']), h = Math.ceil(size * .92 / 8) * 8, c = g2.canvas, out = [];
  for (const ch of chars) {
    g2.font = `${size}px Jersey`;
    const w = Math.max(1, Math.round(g2.measureText(ch).width));
    c.width = w; c.height = h;
    g2.font = `${size}px Jersey`; g2.fillStyle = '#000'; g2.textBaseline = 'alphabetic';
    g2.fillText(ch, 0, Math.round(size * .72));
    const d = g2.getImageData(0, 0, w, h).data;
    out.push({ code: ch.codePointAt(0), w, bits: stand(w, h, (x, y) => d[(y * w + x) * 4 + 3] > 110) });
  }
  return { h, out };
}
export const SIZES = [28, 44, 84, 128];

export function start() {
  const pics = [];
  pics[ID.table] = table();
  TROUPE.forEach((j, i) => { pics[ID.troupe + i] = sprite('jokers', j.at, 71, 95, 2); });
  pics[ID.sad] = sprite('jokers', SAD, 213, 285, 4);
  pics[ID.bigJoker] = sprite('jokers', [0, 0], 213, 285, 4);
  pics[ID.bigRocket] = sprite('jokers', [12, 8], 213, 285, 4);
  const c = g2.canvas; c.width = W; c.height = H; g2.beginPath(); g2.roundRect(0, 0, W, H, 26); g2.fill();
  const m = g2.getImageData(0, 0, W, H).data, on = stand(W, H, (x, y) => m[(y * W + x) * 4 + 3] > 127);
  pics[ID.corner] = { w: W, h: H, ink: on };
  PACKS.forEach((p, i) => { pics[ID.packs + i] = sprite('packs', p, 284, 380, 4, .85); });
  const inside = (x, y) => x > 4 && y > 4 && x < W - 5 && y < H - 5 && on[(x - 4) * COL + (y >> 3)] & 128 >> (y & 7) && on[(x + 4) * COL + (y >> 3)] & 128 >> (y & 7) && on[x * COL + (y - 4 >> 3)] & 128 >> (y - 4 & 7) && on[x * COL + (y + 4 >> 3)] & 128 >> (y + 4 & 7);
  const frame = stand(W, H, (x, y) => !inside(x, y));
  BACKS.forEach((p, i) => { const s = sprite('decks', p, W, H); pics[ID.backs + i] = { w: W, h: H, ink: s.ink.map((v, k) => (v | frame[k]) & on[k]) }; });
  for (let i = 0; i < 22; i++) pics[ID.tarots + i] = sprite('tarots', [Math.floor(i / 10), i % 10], 213, 285, 4);
  return { pics, fonts: SIZES.map(letters) };
}
function pack({ pics, fonts }) {
  const fixed = 32 + 64 * 12 + 4 * 8, genders = new Uint8Array(words.length);
  words.forEach((w, i) => { if (w.n !== i + 1) throw new Error('words out of order'); genders[i] = w.g ? w.g.charCodeAt(0) : 0; });
  const head = new Uint8Array(fixed), v = new DataView(head.buffer), parts = [head, genders];
  let at = fixed + genders.length;
  const add = b => { const from = at; parts.push(b); at += b.length; if (at % 4) { parts.push(new Uint8Array(4 - at % 4)); at += 4 - at % 4; } return from; };
  add(new Uint8Array(0));
  const picture = (p, i) => { const o = 32 + i * 12; v.setUint32(o, add(p.ink), true); if (p.mask) { if (p.ink.length % 4) throw new Error('size'); add(p.mask); } v.setUint16(o + 4, p.w, true); v.setUint16(o + 6, p.h, true); v.setUint32(o + 8, p.mask ? 1 : 0, true); };
  pics.slice(0, ID.start).forEach(picture);
  fonts.forEach((f, i) => {                                            // per letter: u16 code, u16 width, u32 where
    const list = new Uint8Array(f.out.length * 8), l = new DataView(list.buffer), from = at, o = 800 + i * 8;
    parts.push(list); at += list.length;
    f.out.forEach((c, k) => { l.setUint16(k * 8, c.code, true); l.setUint16(k * 8 + 2, c.w, true); l.setUint32(k * 8 + 4, add(c.bits), true); });
    v.setUint32(o, from, true); v.setUint16(o + 4, f.h, true); v.setUint16(o + 6, f.out.length, true);
  });
  const startPart = at;
  pics.slice(ID.start).forEach((p, i) => picture(p, i + ID.start));
  head.set(new TextEncoder().encode('GCRD'));
  [1, words.length, at].forEach((n, i) => v.setUint32(4 + i * 4, n, true)); v.setUint16(16, W, true); v.setUint16(18, H, true); v.setUint32(20, startPart, true);
  return new Blob(parts);
}
export async function dots(w, open) { const g = await snapshot(face(w, false, open)); return stand(W, H, (x, y) => g[y * W + x]); }
export function look(p, k = 1) {                                       // shows a picture on this page, to check it
  const c = $('#look'), s = Math.ceil(p.h / 8), g = (c.width = p.w, c.height = p.h, c.getContext('2d')), d = g.createImageData(p.w, p.h);
  c.style.width = p.w * k + 'px';
  for (let y = 0; y < p.h; y++) for (let x = 0; x < p.w; x++) { const b = x * s + (y >> 3), t = 128 >> (y & 7), i = (y * p.w + x) * 4; d.data[i] = d.data[i + 1] = d.data[i + 2] = p.ink[b] & t ? 0 : 255; d.data[i + 3] = !p.mask || p.mask[b] & t ? 255 : 0; }
  g.putImageData(d, 0, 0);
}
const send = async (first, body) => { const r = await fetch('/game?first=' + (first ? 1 : 0), { method: 'POST', body }); if (!r.ok) throw new Error('not saved'); };
export async function make() {
  await send(true, pack(start()));
  for (let i = 0; i < words.length; i += 25) {
    const b = [];
    for (const w of words.slice(i, i + 25)) for (const open of [false, true]) b.push(await dots(w, open));
    await send(false, new Blob(b));
    $('#state').textContent = `${Math.min(i + 25, words.length)} of ${words.length}`;
  }
  $('#state').textContent = 'Finished';
}
await dots(words[0], false);                                           // the first one only warms up the font
$('#state').textContent = 'Ready';
window.bake = { start, look, dots, words, make, ID, W, H };
if (new URLSearchParams(location.search).has('make')) await make();
