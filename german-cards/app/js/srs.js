// When does a card come back? This is the FSRS memory model, ported to plain JavaScript from
// https://github.com/AustinShelby/simple-ts-fsrs (MIT License, see LICENSES.md).
// A card: { st: 'learn' | 'review' | 'relearn', s: stability in days, d: difficulty 1-10, at: last answer, due }
const W = [0.4072, 1.1829, 3.1262, 15.4722, 7.2102, 0.5316, 1.0651, 0.0234, 1.616, 0.1544, 1.0824, 1.9813,
  0.0953, 0.2975, 2.2042, 0.2407, 2.9466, 0.5034, 0.6567];
const MIN = 60e3, DAY = 864e5;
export const AGAIN = 1, HARD = 2, GOOD = 3, EASY = 4;

const clamp = (v, lo, hi) => Math.min(Math.max(v, lo), hi);
const startDifficulty = r => clamp(W[4] - Math.exp(W[5] * (r - 1)) + 1, 1, 10);
const nextDifficulty = (d, r) =>
  clamp(W[7] * startDifficulty(EASY) + (1 - W[7]) * (d - W[6] * (r - 3)), 1, 10);

// Whole days, so "in 4 days" means that day from the morning on. With 90 % recall, days = stability.
function inDays(now, stability) {
  const day = new Date(now);
  day.setHours(0, 0, 0, 0);
  day.setDate(day.getDate() + clamp(Math.round(stability), 1, 3650));
  return day.getTime();
}

export function answer(card, r, now) {
  if (!card) {
    const s = W[r - 1];
    return { s, d: startDifficulty(r), at: now, st: r === EASY ? 'review' : 'learn',
      due: r === EASY ? inDays(now, s) : now + [1, 5, 10][r - 1] * MIN };
  }
  const d = nextDifficulty(card.d, r);
  if (card.st !== 'review') {
    const s = card.s * Math.exp(W[17] * (r - 3 + W[18]));
    return r < GOOD
      ? { s, d, at: now, st: card.st, due: now + (r === AGAIN ? 5 : 10) * MIN }
      : { s, d, at: now, st: 'review', due: inDays(now, s) };
  }
  const recall = Math.pow(1 + (19 / 81) * ((now - card.at) / DAY / card.s), -0.5);
  if (r === AGAIN) {
    const s = Math.min(card.s, W[11] * Math.pow(card.d, -W[12]) * (Math.pow(card.s + 1, W[13]) - 1) *
      Math.exp(W[14] * (1 - recall)));
    return { s, d, at: now, st: 'relearn', due: now + 5 * MIN };
  }
  const s = card.s * (1 + Math.exp(W[8]) * (11 - card.d) * Math.pow(card.s, -W[9]) *
    (Math.exp((1 - recall) * W[10]) - 1) * (r === HARD ? W[15] : r === EASY ? W[16] : 1));
  return { s, d, at: now, st: 'review', due: inDays(now, s) };
}

export function wait(card, now) {
  const ms = card.due - now;
  if (card.st !== 'review') return `${Math.max(1, Math.round(ms / MIN))} min`;
  const days = Math.max(1, Math.ceil(ms / DAY));
  if (days < 31) return days === 1 ? '1 day' : `${days} days`;
  if (days < 365) return `${Math.round(days / 30.4)} mo`;
  return `${(days / 365).toFixed(1)} yr`;
}
