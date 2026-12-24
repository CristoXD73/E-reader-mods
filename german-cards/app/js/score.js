// The light touch of game: points for an answer. No losing, no shop; forgetting never takes points away.
// Order never changes: 1. the Joker, 2. the article's joker, 3. the new-word egg, 4. the rocket multiplies the sum.
// Hard, Good and Easy pay the same, so there is no reason to press anything but the honest one.
export const BASE = 10, ARTICLE = 3, FRESH = 5, TRY = 2, ROW_FULL = 10;

export const multiplier = row => 1 + Math.min(Math.max(row - 1, 0), ROW_FULL) / 10;   // 1st: x1, 2nd: x1.1 ... x2

export function award(rating, fresh, row, gender) {
  if (rating === 1) return { points: TRY, row: 0, events: [{ by: 'sad', add: TRY }] };
  const events = [{ by: 'joker', add: BASE }], m = multiplier(row + 1);
  if (gender) events.push({ by: gender === 'p' ? 'f' : gender, add: ARTICLE });      // plural-only words use die
  if (fresh) events.push({ by: 'new', add: FRESH });
  const sum = events.reduce((n, e) => n + e.add, 0);
  if (m > 1) events.push({ by: 'row', times: m });
  return { points: Math.round(sum * m), row: row + 1, events };
}
