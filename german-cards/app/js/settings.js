import { counts } from './deck.js';
import { esc } from './faces.js';
import { spr } from './sprites.js';

export function settings({ words, store, view, applySound }) {
  const s = store.state.settings;                                      // for drawing only: another window may replace it
  const row = (name, list) => `<div class="switch">${list.map(([v, l]) =>
    `<label><input type="radio" name="${name}" value="${v}" ${String(s[name]) === String(v) ? 'checked' : ''}><span>${esc(l)}</span></label>`).join('')}</div>`;
  const onOff = [[true, 'On'], [false, 'Off']];
  view.innerHTML = `<section class="page narrow"><p class="eyebrow">Saved by itself</p><h1>settings</h1>
    <section class="module">${spr('vouchers', [0, 0])}<h2>New words per day</h2>${row('perDay', [5, 10, 15, 20, 30, 50].map(n => [n, n]))}<p class="small" id="pace"></p></section>
    <section class="module">${spr('vouchers', [2, 0])}<h2>Card direction</h2>${row('direction', [['de', 'German first'], ['en', 'English first'], ['mixed', 'Mixed']])}<p class="small" id="way"></p></section>
    <section class="module">${spr('vouchers', [2, 4])}<h2>Speak words and sentences by themselves</h2>${row('sound', onOff)}</section>
    <section class="module">${spr('vouchers', [0, 5])}<h2>Card sounds and honks</h2>${row('fx', onOff)}</section>
    <section class="module">${spr('vouchers', [2, 2])}<h2>Old television screen</h2>${row('crt', onOff)}<p class="small">Turn it off if the lines make reading hard.</p></section>
    <section class="module">${spr('vouchers', [2, 6])}<h2>Music: False Memory</h2>${row('music', onOff)}<p class="small">It starts muffled and opens up as you remember more words in a row.</p></section></section>`;
  const notes = () => {
    const s = store.state.settings, left = counts(words, store.state, Date.now()).unseen;
    view.querySelector('#pace').textContent = left ? `At this pace you meet the remaining ${left.toLocaleString('en')} words in ${Math.ceil(left / s.perDay)} days.` : 'You have met every word.';
    view.querySelector('#way').textContent = { de: 'You see the German word and say what it means.', en: 'You see the English word and say the German one.', mixed: 'German first; once you know a word, it is asked both ways.' }[s.direction];
  };
  const change = e => {
    const { name, value } = e.target;
    store.state.settings[name] = name === 'perDay' ? +value : name === 'direction' ? value : value === 'true';
    applySound();
    store.save();
    notes();
  };
  view.addEventListener('change', change);
  notes();
  return () => view.removeEventListener('change', change);
}
