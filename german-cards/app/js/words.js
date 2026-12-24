// All words: search, filters, and a card for each.
import { compartment, BOX } from './deck.js';
import { spr, MATERIAL } from './sprites.js';
import { esc, full, POS, shape, card } from './faces.js';

const filter = { q: '', pos: '', lv: '', box: '' };
const plain = s => s.toLowerCase().replace(/ß/g, 'ss').normalize('NFD').replace(/[\u0300-\u036f]/g, '');

export function wordList({ words, byN, store, view, detail }, query) {
  if (query.get('box') !== null) Object.assign(filter, { q: '', pos: '', lv: '', box: query.get('box') });
  const place = w => compartment(store.state.cards[w.n]), $ = q => view.querySelector(q);
  const pickOne = (id, label, first, list) => `<select id="${id}" aria-label="${label}"><option value="">${first}</option>${list.map(([v, l]) =>
    `<option value="${v}" ${String(filter[id]) === String(v) ? 'selected' : ''}>${l}</option>`).join('')}</select>`;
  view.innerHTML = `<section class="page"><p class="eyebrow" id="found" aria-live="polite"></p><h1>words</h1>
    <div class="filters"><input type="search" id="q" placeholder="Search German or English" aria-label="Search German or English" value="${esc(filter.q)}">
      ${pickOne('pos', 'Kind of word', 'All kinds', Object.entries(POS).map(([v, l]) => [v, l[0].toUpperCase() + l.slice(1) + 's']))}
      ${pickOne('lv', 'Level', 'All levels', ['A1', 'A2', 'B1'].map(x => [x, x]))}
      ${pickOne('box', 'Place in the box', 'Whole box', BOX.map((x, i) => [i, x]))}</div>
    <ul class="list" id="list"></ul></section>`;
  const text = new Map(words.map(w => [w, plain(`${full(w)} | ${w.en}`)]));
  const draw = () => {
    const q = plain(filter.q.trim());
    const hits = words.filter(w => (!filter.pos || w.pos === filter.pos) && (!filter.lv || w.lv === filter.lv) &&
      (filter.box === '' || place(w) === +filter.box) && text.get(w).includes(q));
    $('#found').textContent = hits.length ? `${hits.length.toLocaleString('en')} ${hits.length === 1 ? 'word' : 'words'}` : 'No words match. Try fewer filters.';
    $('#list').innerHTML = hits.map(w => `<li><button data-n="${w.n}"><span class="no">${String(w.n).padStart(3, '0')}</span>
      <span class="pic">${w.g ? shape(w.g, 'g-' + w.g) : ''}</span><b lang="de">${esc(full(w))}</b><span class="en">${esc(w.en)}</span><span class="where">${BOX[place(w)]}${spr('decks', MATERIAL[place(w)])}</span></button></li>`).join('');
  };
  for (const id of ['q', 'pos', 'lv', 'box']) $('#' + id).addEventListener('input', e => { filter[id] = e.target.value; draw(); });
  $('#list').addEventListener('click', e => {
    const b = e.target.closest('[data-n]');
    if (!b) return;
    detail.querySelector('#glass') && document.body.append(detail.querySelector('#glass'));
    detail.innerHTML = card(byN.get(+b.dataset.n), { box: place(byN.get(+b.dataset.n)) }) + '<form method="dialog"><button class="btn" autofocus>Close</button></form>';
    detail.showModal();
  });
  draw();
}
