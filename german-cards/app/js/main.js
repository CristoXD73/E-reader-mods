// Starts everything and switches between pages.
import { openStore } from './store.js';
import { Crt } from './crt.js';
import { setSound, speak, hush, fx } from './sound.js';
import { dayKey } from './deck.js';
import { home } from './home.js';
import { study } from './study.js';
import { wordList } from './words.js';
import { settings } from './settings.js';

const $ = q => document.querySelector(q);
Crt.start();
const warn = text => { $('#warning').textContent = text; $('#warning').hidden = !text; };
const [words, store] = await Promise.all([fetch('words.json').then(r => r.json()), openStore(warn)]);
const app = { words, byN: new Map(words.map(w => [w.n, w])), store, view: $('#view'), detail: $('#detail'), go: h => { location.hash = h; } };
const PAGES = { learn: home, study, words: wordList, settings };
let leave = null, shownOn = '';

const route = () => { const r = location.hash.slice(1).split('?')[0]; return PAGES[r] ? r : 'learn'; };
function show() {
  const page = route();
  hush();
  leave?.();
  if (app.detail.open) app.detail.close();
  document.querySelectorAll('nav a').forEach(a =>
    a.hash === '#' + (page === 'study' ? 'learn' : page) ? a.setAttribute('aria-current', 'page') : a.removeAttribute('aria-current'));
  document.body.dataset.page = page;
  Crt.mood({ learn: 'home' }[page] || page);
  scrollTo(0, 0);
  shownOn = dayKey(Date.now());
  leave = PAGES[page](app, new URLSearchParams(location.hash.split('?')[1])) || null;
}

app.applySound = () => {
  const s = store.state.settings;
  setSound({ fx: s.fx, music: s.music });
  Crt.show(s.crt);
  $('#music').textContent = s.music ? 'Music: on' : 'Music: off';
  $('#music').setAttribute('aria-pressed', s.music);
  document.querySelectorAll('input[name=music]').forEach(i => { i.checked = i.value === String(s.music); });   // the same switch, on the settings page
};
$('#music').addEventListener('click', () => {
  store.state.settings.music = !store.state.settings.music;
  app.applySound();
  store.save();
});
document.addEventListener('click', e => {
  const b = e.target.closest('[data-play]');
  if (b) speak(b.dataset.play);
  else if (e.target.closest('button, nav a')) fx('press');
}, true);
// The glass lies in front of everything, also of an open card.
new MutationObserver(() => (app.detail.open ? app.detail : document.body).append($('#glass'))).observe(app.detail, { attributes: true, attributeFilter: ['open'] });
app.detail.addEventListener('click', e => { if (e.target === app.detail) app.detail.close(); });
addEventListener('hashchange', show);
// Back in this window: show what another window saved meanwhile, or the new day.
addEventListener('focus', async () => {
  if (route() === 'study') return;
  const changed = await store.refresh();
  if (changed) app.applySound();
  if (app.opening || !(changed || shownOn !== dayKey(Date.now())) || !['learn', 'settings'].includes(route())) return;
  const y = scrollY;
  show();
  scrollTo(0, y);
});
app.applySound();
show();
