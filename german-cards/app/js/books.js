// Draws every card as a page for the real reader and packs them as .xtc books (1 bit: pages turn fastest).
// Only for tools/make_xteink_books.py, which opens this page and stores what it sends.
import { face } from './x4face.js';
import { W, H, words, snapshot } from './bake.js';

const PER_BOOK = 100, $ = q => document.querySelector(q);
const ROW = W / 8, SIZE = ROW * H, HEAD = 22;
function page(g) {
  const b = new Uint8Array(HEAD + SIZE), v = new DataView(b.buffer);
  v.setUint32(0, 0x00475458, true); v.setUint16(4, W, true); v.setUint16(6, H, true); v.setUint32(10, SIZE, true);
  for (let i = 0; i < g.length; i++) if (!g[i]) b[HEAD + (i >> 3)] |= 128 >> (i & 7);   // 1 = white
  return b;
}
function book(title, pages, chapters) {
  const enc = new TextEncoder(), META = 0x38, CH = 256, TABLE = CH + chapters.length * 96, DATA = TABLE + pages.length * 16, len = HEAD + SIZE;
  const b = new Uint8Array(DATA + pages.length * len), v = new DataView(b.buffer), big = (o, n) => v.setBigUint64(o, BigInt(n), true);
  v.setUint32(0, 0x00435458, true); b[4] = 1; v.setUint16(6, pages.length, true); b[9] = 1; b[11] = 1; v.setUint32(12, 1, true);
  big(0x10, META); big(0x18, TABLE); big(0x20, DATA); v.setUint32(0x30, CH, true);
  b.set(enc.encode(title), 0x38); b.set(enc.encode('Karteikasten'), 0xB8);
  chapters.forEach((c, i) => { const name = enc.encode(c.name).slice(0, 78); b.set(name, CH + i * 96); v.setUint16(CH + i * 96 + 0x50, c.from, true); v.setUint16(CH + i * 96 + 0x52, c.to, true); });
  pages.forEach((p, i) => { big(TABLE + i * 16, DATA + i * len); v.setUint32(TABLE + i * 16 + 8, len, true); v.setUint16(TABLE + i * 16 + 12, W, true); v.setUint16(TABLE + i * 16 + 14, H, true); b.set(p, DATA + i * len); });
  return b;
}
const COVERS = [[0, 0], [3, 9], [3, 8], [11, 2], [0, 8], [7, 5], [1, 4], [12, 6], [10, 3], [12, 2]];
const no = n => String(n).padStart(3, '0');
export async function one(n, open) { return snapshot(face(words[n - 1], false, open)); }   // for looking at a single page
export async function make(i) {
  const list = words.slice(i * PER_BOOK, (i + 1) * PER_BOOK), title = `Deutsch ${no(list[0].n)}-${no(list.at(-1).n)}`, chapters = [], pages = [];
  pages.push(page(await snapshot(`<p class="title">deutsch</p><p class="range">${no(list[0].n)}–${no(list.at(-1).n)}</p><canvas class="cover" width="71" height="95" data-at="${COVERS[i]}"></canvas><p class="how">Next page: turn the card</p>`)));
  for (const [k, w] of list.entries()) {
    if (k % 10 === 0) chapters.push({ name: `${no(w.n)}  ${list.slice(k, k + 4).map(x => x.w).join(', ')} …`, from: pages.length + 1, to: pages.length + 20 });
    for (const open of [false, true]) pages.push(page(await snapshot(face(w, false, open))));
    $('#state').textContent = `${title}: ${k + 1} of ${list.length}`;
  }
  const r = await fetch('/book?name=' + encodeURIComponent(title), { method: 'POST', body: book(title, pages, chapters) });
  if (!r.ok) throw new Error('not saved');
}
await snapshot(face(words[0], false, false));                                           // the first one only warms up the font
const want = new URLSearchParams(location.search).get('make');
if (want) {
  for (const i of want === 'all' ? Array.from({ length: Math.ceil(words.length / PER_BOOK) }, (_, k) => k) : [+want]) await make(i);
  $('#state').textContent = 'Finished';
} else $('#state').textContent = 'Ready';
