// The words and shapes on a card, shared by the desk version and the Xteink version.
import { spr, portrait, MATERIAL } from './sprites.js';
export const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
export const POS = { noun: 'noun', verb: 'verb', adj: 'adjective', adv: 'adverb', pron: 'pronoun', prep: 'preposition',
  conj: 'conjunction', part: 'particle', num: 'number', art: 'article' };
const GENDER = { m: 'masculine', f: 'feminine', n: 'neuter', p: 'plural only' };
export const PEOPLE = ['ich', 'du', 'er/sie/es', 'wir', 'ihr', 'sie/Sie'];
export const RATINGS = ['Again', 'Hard', 'Good', 'Easy'];

// der = square, die = circle, das = triangle; words that only exist in plural get two circles.
const SHAPES = {
  m: '<rect x="8" y="8" width="84" height="84"/>', f: '<circle cx="50" cy="50" r="45"/>',
  n: '<path d="M50 7 96 90H4z"/>', p: '<circle cx="32" cy="50" r="28"/><circle cx="70" cy="50" r="26"/>',
};
export const shape = (g, cls = '') => `<svg class="shape ${cls}" viewBox="0 0 100 100" fill="currentColor" aria-hidden="true">${SHAPES[g]}</svg>`;
export const allShapes = () => ['m', 'f', 'n'].map(g => shape(g, 'g-' + g)).join('');

export const full = w => (w.art ? w.art + ' ' : '') + w.w;
export const kind = w => `${POS[w.pos] || w.pos}${w.g ? ', ' + GENDER[w.g] : ''}`;
// Width of the longest unbreakable piece, in letter heights (Helvetica Bold): decides how large a word can be set.
const letter = c => 'mM'.includes(c) ? .87 : 'wW'.includes(c) ? .86 : 'iljI.,;:()\''.includes(c) ? .3 : 'tfr-'.includes(c) ? .39 : c !== c.toLowerCase() ? .74 : .6;
export const len = text => Math.max(2, ...text.split(/\s+/).map(x => [...x].reduce((sum, c) => sum + letter(c), 0))).toFixed(2);

const speaker = (file, label) => `<button class="speak" data-play="${file}" aria-label="${esc(label)}" title="${esc(label)}"><svg viewBox="0 0 20 20" aria-hidden="true"><path d="M3 7.5v5h3l4 3.5V4L6 7.5zM13 7a4 4 0 0 1 0 6M15.2 4.8a7.3 7.3 0 0 1 0 10.4" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round" stroke-linecap="round"/></svg></button>`;

export function german(w, sound = true) {
  return `<div class="german">${w.art ? `<span class="article g-${w.g}" lang="de">${shape(w.g)}${w.art}</span>` : ''}
    <p class="word" lang="de" style="--len:${len(w.w)}">${esc(w.w)}</p>
    <p class="ipa">[${esc(w.ipa)}]${sound ? speaker(w.a, 'Play word') : ''}</p></div>`;
}
export const english = w => `<p class="meaning" style="--len:${len(w.en)}">${esc(w.en)}</p>`;
export const sentence = (s, sound = true) => `<div class="sentence">${sound ? speaker(s.a, 'Play sentence') : ''}
  <p><span lang="de">${esc(s.de)}</span><br><span class="soft">${esc(s.en)}</span></p></div>`;

export function facts(w) {
  const rows = [];
  if (w.pl) rows.push(['Plural', 'die ' + w.pl, 'de']);
  if (w.past) rows.push(['Past', `${w.past}, ${w.perf}`, 'de']);
  if (w.conj?.length === 1) rows.push(['Present', 'es ' + w.conj[0], 'de']);
  if (w.also) rows.push(['Note', w.also]);
  if (w.more?.length) rows.push(['Can also mean', w.more.join('; ')]);
  return rows.length ? `<dl class="facts">${rows.map(([k, v, l]) => `<div><dt>${k}</dt><dd ${l ? `lang="${l}"` : ''}>${esc(v)}</dd></div>`).join('')}</dl>` : '';
}
export const verbTable = w => w.conj?.length === 6 ? `<dl class="verb" lang="de">${[0, 3, 1, 4, 2, 5].map(i =>
  `<div><dt>${PEOPLE[i]}</dt><dd>${esc(w.conj[i])}</dd></div>`).join('')}</dl>` : '';
const polaroid = w => w.img ? `<figure class="polaroid"><img src="media/${w.img}" alt=""><figcaption lang="de">${esc(full(w))}</figcaption></figure>` : '';

// A whole desk card. toGerman: asked from English. open: turned over.
export function card(w, { toGerman = false, open = true, isNew = false, box = null } = {}) {
  const show = open || !toGerman, no = String(w.n).padStart(3, '0');
  const pip = `${no}${show && w.g ? shape(w.g, 'g-' + w.g) : ''}`;
  return `<article class="card" lang="en">
    <span class="pip">${pip}</span><span class="pip foot" aria-hidden="true">${pip}</span>
    <p class="kind">${show ? kind(w) : POS[w.pos] || w.pos}<span>${w.lv}</span>${isNew ? '<i class="sticker">New</i>' : box ? `<em class="mat">${spr('decks', MATERIAL[box])}${['', 'Stone', 'Paper', 'Steel', 'Gold'][box]}</em>` : ''}</p>
    ${!open && !toGerman ? `<div class="poster ${w.w.includes(' ') ? 'small' : ''}">${spr(...portrait(w))}</div>` : ''}
    ${toGerman ? `<div class="ask">${english(w)}</div>` : german(w)}
    ${!open && toGerman ? `<p class="context">${esc(w.s[0].en)}</p>${w.g ? `<div class="guess">${allShapes()}<span class="hand">der, die or das?</span></div>` : ''}` : ''}
    ${open ? `<div class="back"><div class="cols"><div>${toGerman ? german(w) : english(w)}${w.s.map(s => sentence(s)).join('')}</div>${polaroid(w)}</div>${facts(w)}${verbTable(w)}</div>` : ''}
  </article>`;
}
