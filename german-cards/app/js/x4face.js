// What an Xteink card looks like: used by the page (x4.js) and by the books for the real reader (books.js).
import { german, english, sentence, facts, verbTable, kind, POS, esc, shape, allShapes } from './faces.js';
import { portrait } from './sprites.js';

const sheet = new Image();
sheet.src = 'art/jokers.png';
const ready = new Promise(r => { sheet.onload = sheet.onerror = r; }); // the page never waits for it: jokers appear when it is there

export const pic = ([, at]) => `<canvas width="71" height="95" data-at="${at}"></canvas>`;
// A joker in the reader's four greys: flat colours stay flat, so the pixel drawing stays crisp.
export async function joker(canvas) {
  if (!sheet.complete) await ready;
  const [row, col] = canvas.dataset.at.split(',').map(Number), g = canvas.getContext('2d');
  if (!sheet.naturalWidth) return;
  g.fillStyle = '#fff';
  g.fillRect(0, 0, 71, 95);
  g.drawImage(sheet, col * 71, row * 95, 71, 95, 0, 0, 71, 95);
  const d = g.getImageData(0, 0, 71, 95);
  for (let i = 0; i < d.data.length; i += 4) {
    const v = d.data[i] * .3 + d.data[i + 1] * .59 + d.data[i + 2] * .11;
    d.data[i] = d.data[i + 1] = d.data[i + 2] = v > 205 ? 255 : v > 140 ? 170 : v > 88 ? 85 : 0;
  }
  g.putImageData(d, 0, 0);
}

export function face(w, toGerman, open) {
  const show = open || !toGerman;
  const poster = toGerman ? (w.g ? `<div class="poster three">${allShapes()}</div>` : '') : `<div class="poster">${w.g ? shape(w.g) : ''}${pic(portrait(w))}</div>`;
  return `<div class="face ${open ? 'open' : ''}"><p class="meta"><span>${show ? kind(w) : POS[w.pos] || w.pos}</span><span>${String(w.n).padStart(3, '0')} ${w.lv}</span></p>
    ${toGerman ? `<div class="ask">${english(w)}</div>` : german(w, false)}
    ${open ? `<div class="line"></div>${toGerman ? german(w, false) : english(w)}
      <div class="cut"><div>${sentence(w.s[0], false)}</div>${w.img ? `<canvas width="160" height="160" data-img="${w.img}"></canvas>` : ''}</div>${facts(w)}${verbTable(w)}`
    : `${toGerman ? `<p class="context">${esc(w.s[0].en)}</p>` : ''}${poster}`}</div>`;
}

// Four greys with scattered dots (Floyd-Steinberg), the way photos look best on this screen.
export function dither(canvas) {
  const img = new Image(), g = canvas.getContext('2d', { willReadFrequently: true }), W = canvas.width, H = canvas.height;
  img.onload = () => {
    const k = Math.max(W / img.width, H / img.height), w = img.width * k, h = img.height * k;
    g.drawImage(img, (W - w) / 2, (H - h) / 2, w, h);
    const d = g.getImageData(0, 0, W, H), v = new Float32Array(W * H);
    for (let i = 0; i < v.length; i++) v[i] = Math.min(255, Math.max(0, ((d.data[i * 4] * .3 + d.data[i * 4 + 1] * .59 + d.data[i * 4 + 2] * .11) - 128) * 1.15 + 140));
    for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
      const i = y * W + x, q = Math.min(3, Math.max(0, Math.round(v[i] / 85))) * 85, e = v[i] - q;
      d.data[i * 4] = d.data[i * 4 + 1] = d.data[i * 4 + 2] = q;
      if (x + 1 < W) v[i + 1] += e * 7 / 16;
      if (y + 1 < H) { if (x) v[i + W - 1] += e * 3 / 16; v[i + W] += e * 5 / 16; if (x + 1 < W) v[i + W + 1] += e / 16; }
    }
    g.putImageData(d, 0, 0);
  };
  img.src = 'media/' + canvas.dataset.img;
}

