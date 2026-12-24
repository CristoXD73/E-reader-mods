// Draws a card's HTML into plain black and white dots. Used by books.js (.xtc books) and gamefile.js (the game on the reader).

const $ = q => document.querySelector(q);
export const out0 = $('#out'), W = out0.width, H = out0.height;
const screen = $('#screen'), out = out0.getContext('2d', { willReadFrequently: true });
export const load = async u => { const i = new Image(); i.src = u; await i.decode(); return i; };
const text = async u => (await fetch(u)).text();
const dataUrl = async u => { const b = await (await fetch(u)).blob(); return new Promise(r => { const f = new FileReader(); f.onload = () => r(f.result); f.readAsDataURL(b); }); };
export const words = await (await fetch('words.json')).json(), jokers = await load('art/jokers.png');
const css = (await text('x4.css')).replace('url(fonts/jersey10.ttf)', `url(${await dataUrl('fonts/jersey10.ttf')})`);
await document.fonts.load('40px Jersey');

// The back of a card is set as large as the page allows.
export function set(html) {
  screen.innerHTML = html;
  const f = screen.querySelector('.face.open');
  const word = screen.querySelector('.face:not(.open) .word'), poster = screen.querySelector('.poster canvas');
  for (let px = 100; screen.classList.contains('game') && word && poster && px > 50 && screen.querySelector('.ipa').getBoundingClientRect().bottom > poster.getBoundingClientRect().top - 8; px -= 6) word.style.fontSize = px + 'px';
  for (let z = 1.5, least = screen.classList.contains('game') ? .65 : .9; f && z >= least; z -= .05) {
    f.style.cssText = `zoom:${z.toFixed(2)};--z:${z.toFixed(2)}`;
    const end = f.getBoundingClientRect().bottom, wide = [...f.querySelectorAll('.word, .meaning, dd, dt')].some(e => e.scrollWidth > e.clientWidth + 1) || (z > 1.05 && [...f.querySelectorAll('.verb dd')].some(e => e.offsetHeight > 45));
    if (!wide && Math.max(...[...f.children].map(e => e.getBoundingClientRect().bottom)) <= end) break;
  }
}
export async function snapshot(html) {
  set(html);
  const at = screen.getBoundingClientRect(), pics = [...screen.querySelectorAll('canvas')].map(c => { const r = c.getBoundingClientRect(), b = c.clientLeft; return { ...c.dataset, x: Math.round(r.left - at.left) + b, y: Math.round(r.top - at.top) + b, w: Math.round(r.width) - 2 * b, h: Math.round(r.height) - 2 * b }; });
  const copy = screen.cloneNode(true), real = [...screen.querySelectorAll('canvas')].map(c => [c.offsetWidth, c.offsetHeight]);
  copy.querySelectorAll('canvas').forEach((c, i) => { const d = document.createElement('div'); d.className = 'hole'; d.style.cssText = `width:${real[i][0]}px;height:${real[i][1]}px;${c.dataset.img ? '' : 'border:0;'}`; for (const k of ['img', 'at']) if (c.dataset[k]) d.dataset[k] = 1; c.replaceWith(d); });
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="${W}" height="${H}"><foreignObject width="${W}" height="${H}"><div xmlns="http://www.w3.org/1999/xhtml"><style>${css.replace(/&/g, '&amp;').replace(/</g, '&lt;')} body{all:unset}</style>${new XMLSerializer().serializeToString(copy)}</div></foreignObject></svg>`;
  const img = await load('data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svg));
  out.fillStyle = '#fff';
  out.fillRect(0, 0, W, H);
  out.drawImage(img, 0, 0);
  const d = out.getImageData(0, 0, W, H), g = new Uint8Array(W * H);                // 1 = black
  for (let i = 0; i < g.length; i++) g[i] = d.data[i * 4] * .3 + d.data[i * 4 + 1] * .59 + d.data[i * 4 + 2] * .11 < 140 ? 1 : 0;
  for (const p of pics) p.at ? joker(g, p) : await photo(g, p);
  for (let i = 0; i < g.length; i++) d.data[i * 4] = d.data[i * 4 + 1] = d.data[i * 4 + 2] = g[i] ? 0 : 255, d.data[i * 4 + 3] = 255;
  out.putImageData(d, 0, 0);
  return g;
}
const tmp = document.createElement('canvas').getContext('2d', { willReadFrequently: true });
function grey(img, sx, sy, sw, sh, w, h) {
  tmp.canvas.width = w; tmp.canvas.height = h;
  tmp.fillStyle = '#fff'; tmp.fillRect(0, 0, w, h);
  tmp.imageSmoothingEnabled = w < sw;
  tmp.drawImage(img, sx, sy, sw, sh, 0, 0, w, h);
  const d = tmp.getImageData(0, 0, w, h).data, v = new Float32Array(w * h);
  for (let i = 0; i < v.length; i++) v[i] = d[i * 4] * .3 + d[i * 4 + 1] * .59 + d[i * 4 + 2] * .11;
  return v;
}
// Flat colours become even dot patterns, so the drawing stays clean pixel art.
function joker(g, { at, x, y, w, h }) {
  const [row, col] = at.split(',').map(Number), v = grey(jokers, col * 71, row * 95, 71, 95, w, h);
  for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
    const k = v[j * w + i], a = x + i, b = y + j;
    g[b * W + a] = k > 205 ? 0 : k > 140 ? (a % 2 === 0 && b % 2 === 0) | 0 : k > 100 ? (a + b) % 2 : k > 82 ? 1 - ((a % 2 === 0 && b % 2 === 0) | 0) : 1;
  }
}
async function photo(g, { img, x, y, w, h }) {
  const i = await load('media/' + img), k = Math.max(w / i.width, h / i.height), sw = w / k, sh = h / k, v = grey(i, (i.width - sw) / 2, (i.height - sh) / 2, sw, sh, w, h);
  for (let n = 0; n < v.length; n++) v[n] = (v[n] - 128) * 1.25 + 145;
  for (let b = 0; b < h; b++) for (let a = 0; a < w; a++) {
    const n = b * w + a, q = v[n] < 128 ? 0 : 255, e = (v[n] - q) / 8;               // Atkinson: keeps whites clean on e-ink
    g[(y + b) * W + x + a] = q ? 0 : 1;
    if (a + 1 < w) v[n + 1] += e; if (a + 2 < w) v[n + 2] += e;
    if (b + 1 < h) { if (a) v[n + w - 1] += e; v[n + w] += e; if (a + 1 < w) v[n + w + 1] += e; }
    if (b + 2 < h) v[n + 2 * w] += e;
  }
}

