import { counts, pick, record, day, daysInARow, complete, dayKey } from '../../app/js/deck.js';
import { wait } from '../../app/js/srs.js';
const { genders, steps } = JSON.parse(read('out/rules.json')), words = genders.map((g, i) => ({ n: i + 1, g: g ? String.fromCharCode(g) : undefined }));
const state = complete({}), ST = { learn: 1, review: 2, relearn: 3 }; let last = null, row = 0, bad = 0;
steps.forEach(([t, extra, n, r, rw, le, re, fr, dir, , ...x], i) => {
  const d = day(state, t); if (d.extra !== extra) state.days[dayKey(t)] = { ...d, extra };
  const c = counts(words, state, t), p = pick(words, state, last, t) || 0, a = [p, row, c.learning, c.review, c.fresh, daysInARow(state, t)], b = [n, rw, le, re, fr, dir];
  let ok = String(a) === String(b);
  if (n && ok) {
    const w = record(state, n, r, row, t, words[n - 1].g), k = state.cards[n], e = day(state, t);
    const near = (u, v) => Math.abs(u - v) <= 1e-6 * Math.max(1, Math.abs(v));
    ok = w.points === x[0] && w.row === x[1] && near(k.s, x[2]) && near(k.d, x[3]) && k.due === x[4] && ST[k.st] === x[5] && wait(k, t) === x[6] && String([e.fresh, e.done, e.right, e.best]) === String(x.slice(7, 11));
    if (!ok && bad < 5) print(i, JSON.stringify([w.points, w.row, k, wait(k, t), e]), JSON.stringify(x));
    if (x[11]) { w.undo(); last = null; } else { row = w.row; last = n; }
  } else if (!ok && bad < 5) print(i, String(a), 'reader says', String(b));
  if (!ok) bad++;
});
print(bad ? `${bad} of ${steps.length} differ` : `all ${steps.length} steps the same as the desk app`);
if (bad) throw new Error('rules differ');
