// Run: tests/run.sh   (uses the JavaScript engine that comes with macOS)
import { answer, wait } from '../app/js/srs.js';
import { award, multiplier } from '../app/js/score.js';
import { complete, counts, pick, record, merge, daysInARow, compartment, dayKey, totalPoints, addMore, asksGerman, day } from '../app/js/deck.js';
let bad = 0, n = 0;
const same = (name, got, want) => { n++; const a = JSON.stringify(got), b = JSON.stringify(want); if (a !== b) { bad++; print(`FAIL ${name}: got ${a}, want ${b}`); } };
const T = new Date(2026, 11, 22, 10).getTime(), DAY = 864e5, words = Array.from({ length: 40 }, (_, i) => ({ n: i + 1 }));

same('again', award(1, true, 7), { points: 2, row: 0, events: [{ by: 'sad', add: 2 }] });
same('first new', award(3, true, 0), { points: 15, row: 1, events: [{ by: 'joker', add: 10 }, { by: 'new', add: 5 }] });
same('row adds after bonus', award(3, true, 3).points, Math.round(15 * 1.3));
same('all good answers pay the same', [2, 3, 4].map(r => award(r, false, 4).points), [14, 14, 14]);
same('order: joker, article, new, then the row', award(3, true, 2, 'n'), { points: Math.round(18 * 1.2), row: 3, events: [{ by: 'joker', add: 10 }, { by: 'n', add: 3 }, { by: 'new', add: 5 }, { by: 'row', times: 1.2 }] });
same('plural-only words pay through die', award(3, false, 0, 'p').events[1].by, 'f');
same('row tops out', [multiplier(1), multiplier(11), multiplier(500)], [1, 2, 2]);

let c, t = T; const gaps = [];
for (const r of [3, 3, 3, 3]) { c = answer(c, r, t); gaps.push(wait(c, t)); t = c.due; }
same('spacing grows', gaps, ['10 min', '4 days', '14 days', '1 mo']);
same('forgotten card returns in minutes', wait(answer(c, 1, t), t), '5 min');

let s = complete(null), row = 0, last = null, steps = 0, seen = new Set(), now = T, repeat = 0;
while (pick(words, s, last, now) && steps < 300) {
  const k = pick(words, s, last, now); if (k === last) repeat++;
  const r = record(s, k, steps % 5 === 0 ? 1 : 3, row, now); row = r.row; last = k; seen.add(k); steps++; now += 5000;
}
same('a day: 15 new words, all finished', [seen.size, counts(words, s, now).left], [15, 0]);
same('no card twice in a row (except the very last one)', repeat <= 2, true);
same('day totals', [s.days[dayKey(T)].done, s.days[dayKey(T)].fresh], [steps, 15]);
addMore(s, T); same('ten more words', [counts(words, s, now).left, day(s, T).done], [10, steps]);
same('direction', ['de', 'en', 'mixed'].map(d => { const x = { settings: { direction: d }, cards: { 1: { st: 'review' }, 2: { st: 'learn' } } }; return [asksGerman(x, 1, .2), asksGerman(x, 1, .8), asksGerman(x, 2, .2)]; }), [[false, false, false], [true, true, true], [true, false, false]]);
same('points add up', totalPoints(s), s.days[dayKey(T)].points);
same('extra words', (s.days[dayKey(T)].extra = 10, counts(words, s, now).fresh), 10);
same('more reviews later', counts(words, s, T + 5 * DAY).review > 0, true);

const before = JSON.stringify(s), u = record(s, 3, 1, 4, now); u.undo();
same('undo restores everything', JSON.stringify(s), before);
const f = complete(null), u2 = record(f, 1, 3, 0, T); u2.undo(); same('undo of a first answer', [f.cards, f.days], [{}, {}]);

const a = complete(null), b = complete(null); record(a, 1, 3, 0, T); record(b, 1, 1, 0, T + 9); record(b, 2, 3, 0, T + 10);
const m = merge(a, b); same('merge keeps newest and loses nothing', [m.cards[1].at, Object.keys(m.cards), m.days[dayKey(T)].done], [T + 9, ['1', '2'], 2]);
same('old save without points still loads', [totalPoints(complete({ cards: {}, days: { x: { done: 3 } } })), complete({ settings: { perDay: 5 } }).settings.perDay], [0, 5]);
const st = { days: {} }; for (const i of [1, 2, 3, 5]) st.days[dayKey(T - i * DAY)] = { done: 1 };
same('days in a row', daysInARow(st, T), 3);
same('compartments', [compartment(), compartment({ st: 'learn', s: 90 }), ...[3, 7, 30].map(x => compartment({ st: 'review', s: x }))], [0, 1, 2, 3, 4]);
print(bad ? `${bad} of ${n} FAILED` : `all ${n} rules pass`);
if (bad) quit(1);
