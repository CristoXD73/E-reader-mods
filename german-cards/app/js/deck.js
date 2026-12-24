// The rules of the card box. Nothing in here touches the page, the network or the clock.
import { answer } from './srs.js';
import { award } from './score.js';

export const BOX = ['New', 'Learning', 'Days', 'Weeks', 'Months'];
const NO_DAY = { fresh: 0, done: 0, right: 0, extra: 0, points: 0, best: 0 };

export function complete(s) {
  return { cards: {}, days: {}, ...s, settings: { perDay: 15, direction: 'de', sound: true, fx: true, music: false, crt: true, ...(s && s.settings) } };
}
export function dayKey(t) {
  const d = new Date(t);
  return `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, '0')}-${String(d.getDate()).padStart(2, '0')}`;
}
export const day = (state, now) => ({ ...NO_DAY, ...state.days[dayKey(now)] });

export function addMore(state, now, n = 10) {                         // "Learn 10 more words"
  const t = day(state, now);
  state.days[dayKey(now)] = { ...t, extra: t.extra + n };
}
// "Mixed": a word is met in German first, then asked both ways once it is known. True: asked from English.
export function asksGerman(state, n, chance = Math.random()) {
  const dir = state.settings.direction;
  return dir === 'en' || (dir === 'mixed' && state.cards[n]?.st === 'review' && chance < .5);
}

export function counts(words, state, now) {
  let learning = 0, review = 0;
  for (const c of Object.values(state.cards)) {
    if (c.st !== 'review') learning++;
    else if (c.due <= now) review++;
  }
  const unseen = words.length - Object.keys(state.cards).length, t = day(state, now);
  const fresh = Math.min(unseen, Math.max(0, state.settings.perDay + t.extra - t.fresh));
  return { learning, review, fresh, unseen, left: learning + review + fresh };
}

export function compartment(card) {
  if (!card) return 0;
  if (card.st !== 'review') return 1;
  return card.s < 7 ? 2 : card.s < 30 ? 3 : 4;
}
export function boxes(words, state) {
  const b = [0, 0, 0, 0, 0];
  for (const w of words) b[compartment(state.cards[w.n])]++;
  return b;
}

export function daysInARow(state, now) {
  const d = new Date(now);
  d.setHours(12, 0, 0, 0);
  const did = () => state.days[dayKey(d)]?.done;
  if (!did()) d.setDate(d.getDate() - 1);
  let n = 0;
  while (did()) { n++; d.setDate(d.getDate() - 1); }
  return n;
}
export const totalPoints = state => Object.values(state.days).reduce((sum, d) => sum + (d.points || 0), 0);

// Which card is next: learning cards that are ready, then reviews, then new words, then learning cards early.
export function pick(words, state, last, now) {
  const list = Object.entries(state.cards).map(([n, c]) => ({ n: +n, st: c.st, due: c.due })).sort((a, b) => a.due - b.due);
  const learning = list.filter(x => x.st !== 'review');
  const ready = learning.find(x => x.due <= now && x.n !== last);
  if (ready) return ready.n;
  const review = list.find(x => x.st === 'review' && x.due <= now);
  if (review) return review.n;
  if (counts(words, state, now).fresh) return words.find(w => !state.cards[w.n]).n;
  return (learning.find(x => x.n !== last) || learning[0])?.n;
}

// Writes one answer into the state. Returns what was earned, and how to take it back.
export function record(state, n, rating, row, now, gender) {
  const before = state.cards[n], key = dayKey(now), dayBefore = state.days[key], t = day(state, now);
  const won = award(rating, !before, row, gender);
  state.cards[n] = answer(before, rating, now);
  state.days[key] = {
    ...t, fresh: t.fresh + (before ? 0 : 1), done: t.done + 1, right: t.right + (rating > 1 ? 1 : 0),
    points: t.points + won.points, best: Math.max(t.best, won.row),
  };
  return { ...won, undo() {
    if (before) state.cards[n] = before; else delete state.cards[n];
    if (dayBefore) state.days[key] = dayBefore; else delete state.days[key];
  } };
}

// Two open windows (the Mac and the Xteink page) both saved: keep the newest answer for every card.
export function merge(mine, theirs) {
  const out = { ...theirs, ...mine, cards: { ...theirs.cards }, days: { ...theirs.days } };
  for (const [n, c] of Object.entries(mine.cards)) if (!out.cards[n] || c.at >= out.cards[n].at) out.cards[n] = c;
  for (const [k, d] of Object.entries(mine.days)) {
    const o = { ...NO_DAY, ...out.days[k] };
    out.days[k] = Object.fromEntries(Object.keys(NO_DAY).map(f => [f, Math.max(o[f], d[f] || 0)]));
  }
  return out;
}
