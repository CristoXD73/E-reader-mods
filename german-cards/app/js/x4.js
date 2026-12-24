// The Xteink version: same words, same rules, same progress; drawn for a slow black-and-white screen.
import { openStore } from './store.js';
import { counts, day, addMore, asksGerman, daysInARow, boxes, pick, record, BOX } from './deck.js';
import { answer, wait } from './srs.js';
import { esc, RATINGS } from './faces.js';
import { TROUPE } from './sprites.js';
import { face, pic, joker, dither } from './x4face.js';

const screen = document.querySelector('#screen'), $ = q => screen.querySelector(q);
let problem = '';
const [words, store] = await Promise.all([fetch('words.json').then(r => r.json()), openStore(t => { problem = t; })]), byN = new Map(words.map(w => [w.n, w]));
store.onSaved = ok => { if (!ok && !$('.warn')) $('.bar')?.insertAdjacentHTML('afterend', `<p class="warn">${esc(problem)}</p>`); };
let s = null;                                                          // the session, or null on the start page

function paint(html, clean) {
  screen.innerHTML = html;
  screen.querySelectorAll('canvas[data-at]').forEach(joker);
  if (!clean) return;
  screen.classList.add('flash');                                       // a full refresh, as the real panel does to clear old ink
  setTimeout(() => screen.classList.remove('flash'), 90);
}

function home() {
  s = null;
  const now = Date.now(), c = counts(words, store.state, now), t = day(store.state, now), b = boxes(words, store.state);
  const metric = (k, v) => `<div class="metric">${k}<b>${v}</b></div>`;
  paint(`<div class="bar"><span>karteikasten</span></div>${problem ? `<p class="warn">${esc(problem)}</p>` : ''}
    <p class="title">${c.left ? 'learn' : 'done'}</p>
    <div class="metrics">${metric('New', c.fresh)}${metric('To review', c.review + c.learning)}${metric('Days in a row', daysInARow(store.state, now))}${metric('Points today', t.points)}</div>
    <div class="box">${BOX.map((name, i) => `<div>${name}<span><i style="width:${b[i] / words.length * 100}%"></i></span><b>${b[i]}</b></div>`).join('')}</div>
    <div id="jokers">${['joker', 'm', 'f', 'n'].map(id => pic(['jokers', TROUPE.find(j => j.id === id).at])).join('')}</div>
    <div class="keys">${c.left ? `<button class="solid" data-do="start">Deal ${c.left} ${c.left === 1 ? 'card' : 'cards'}</button>` : c.unseen ? '<button data-do="more">Learn 10 more words</button>' : ''}</div>`, true);
}

function next() {
  const n = pick(words, store.state, s.last, Date.now());
  if (!n) return home();
  s.now = { n, open: false, toGerman: asksGerman(store.state, n) };
  draw(s.done % 6 === 0);
}

function draw(clean) {
  const { n, toGerman, open } = s.now, w = byN.get(n), now = Date.now(), left = counts(words, store.state, now).left, at = Math.round(s.done / (s.done + left) * 24);
  paint(`<div class="bar"><button data-do="home">Home</button>${s.undo.length ? '<button data-do="undo">Undo</button>' : ''}<span class="ticks">${Array.from({ length: 24 }, (_, i) => `<i class="${i < at ? 'on' : ''}"></i>`).join('')}</span>
      <span>${s.row > 1 ? `${s.row} in a row` : `${left} left`}</span></div>
    ${face(w, toGerman, open)}
    <div class="keys">${open ? RATINGS.map((r, i) => `<button class="${i === 2 ? 'solid' : ''}" data-rate="${i + 1}">${r}<small>${wait(answer(store.state.cards[n], i + 1, now), now)}</small></button>`).join('')
    : '<button class="solid" data-do="turn">Turn the card</button>'}</div>`, clean);
  const c = $('canvas[data-img]');
  if (c) dither(c);
}

function rate(r) {
  const won = record(store.state, s.now.n, r, s.row, Date.now(), byN.get(s.now.n).g);
  s.undo.push({ row: s.row, last: s.last, now: s.now, take: won.undo });
  Object.assign(s, { row: won.row, last: s.now.n, done: s.done + 1 });
  store.save();
  next();
}
const start = () => { s = { done: 0, row: 0, last: null, undo: [], now: null }; next(); };
const turn = () => { s.now.open = true; draw(false); };
const ACTIONS = {
  start, turn, home: async () => { await store.refresh(); home(); },
  more() { addMore(store.state, Date.now()); store.save(); start(); },
  undo() { const u = s?.undo.pop(); if (!u) return; u.take(); Object.assign(s, { row: u.row, last: u.last, now: u.now, done: s.done - 1 }); store.save(); draw(false); },
};
screen.addEventListener('click', e => {
  const b = e.target.closest('[data-do], [data-rate]');
  if (e.detail > 1 && b?.dataset.do !== 'undo') return;                // a double tap must not also press the button that appears there
  if (b) b.dataset.rate ? rate(+b.dataset.rate) : ACTIONS[b.dataset.do]();
  else if (s && !s.now.open && e.target.closest('.face')) turn();
});
addEventListener('keydown', e => {
  if (e.metaKey || e.ctrlKey || e.altKey || e.repeat) return;
  const k = e.key, forward = k === 'ArrowRight' || k === 'PageDown' || k === ' ', back = k === 'ArrowLeft' || k === 'PageUp';
  if (forward || back) e.preventDefault();
  if (!s) { if (forward) $('.keys button')?.click(); return; }
  if (!s.now.open) { if (forward) turn(); }
  else if (forward) rate(3);
  else if (back) rate(1);
  else if (k >= '1' && k <= '4') rate(+k);
  if (k.toLowerCase() === 'h') ACTIONS.home();
  if (k.toLowerCase() === 'u') ACTIONS.undo();
});
addEventListener('focus', async () => { if (!s && await store.refresh()) home(); });
home();
