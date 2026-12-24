// The owner's bought card pictures (art/, private) and which one stands for what in German.
const SHEETS = { jokers: [10, 16], packs: [4, 9], decks: [7, 5], tarots: [10, 6], vouchers: [9, 4] };   // columns, rows
export const spr = (sheet, [row, col], cls = '') => {
  const [cols, rows] = SHEETS[sheet];
  return `<i class="spr ${sheet} ${cls}" aria-hidden="true" style="background-position:${col / (cols - 1) * 100}% ${row / (rows - 1) * 100}%;background-size:${cols * 100}% ${rows * 100}%"></i>`;
};
export const coin = (row, cls = '') => `<i class="coin ${cls}" aria-hidden="true" style="background-position-y:${row / 30 * 100}%"></i>`;   // spins: 21 frames
export const COIN = { points: 27 };

// The jokers on the table. Each one shows a rule of the points; none of them can be lost or bought.
export const TROUPE = [
  { id: 'joker', at: [0, 0], tag: 'Joker', says: '+10 for every word you remember' },
  { id: 'm', at: [3, 9], tag: 'der', says: '+3 for a der word' },
  { id: 'f', at: [3, 8], tag: 'die', says: '+3 for a die word' },
  { id: 'n', at: [11, 2], tag: 'das', says: '+3 for a das word' },
  { id: 'new', at: [10, 0], tag: 'New', says: '+5 for a brand new word' },
  { id: 'row', at: [12, 8], tag: 'Row', says: 'multiplies as your row grows' },
];
export const troupe = () => TROUPE.map(j => `<span class="joker" data-joker="${j.id}" data-says="${j.says}" role="img" aria-label="${j.tag}: ${j.says}">${spr('jokers', j.at)}<b>${j.tag}</b></span>`).join('');
export const SAD = [12, 5];

// The big picture on the front of a card. Nouns: always the joker of their article, so the picture teaches the article.
const KIND = { verb: ['jokers', [10, 3]], adj: ['jokers', [7, 5]], adv: ['jokers', [8, 9]], pron: ['jokers', [1, 4]], prep: ['jokers', [5, 8]],
  conj: ['jokers', [10, 5]], part: ['jokers', [8, 0]], num: ['jokers', [12, 7]], art: ['jokers', [0, 0]], noun: ['jokers', [3, 9]] };
export const portrait = w => w.g ? ['jokers', TROUPE.find(j => j.id === (w.g === 'p' ? 'f' : w.g)).at] : KIND[w.pos] || KIND.art;

// How well a word is known, as card material: white, stone, paper, steel, gold.
export const MATERIAL = [[0, 1], [0, 5], [1, 4], [1, 6], [0, 6]];
const BACKS = [[0, 0], [2, 0], [2, 2], [2, 1], [2, 5], [3, 1], [2, 3]], PACKS = [[8, 0], [6, 1], [6, 2], [6, 3], [6, 0], [8, 1], [8, 2]];
export const today = now => { const d = new Date(now).getDay(); return { back: BACKS[d], pack: PACKS[d] }; };

const NAMES = ['Der Narr|the fool', 'Der Magier|the magician', 'Die Hohepriesterin|the high priestess', 'Die Herrscherin|the empress', 'Der Herrscher|the emperor', 'Der Hierophant|the hierophant',
  'Die Liebenden|the lovers', 'Der Wagen|the chariot', 'Die Gerechtigkeit|justice', 'Der Eremit|the hermit', 'Das Glücksrad|the wheel of fortune', 'Die Kraft|strength', 'Der Gehängte|the hanged man',
  'Der Tod|death', 'Die Mäßigkeit|temperance', 'Der Teufel|the devil', 'Der Turm|the tower', 'Der Stern|the star', 'Der Mond|the moon', 'Die Sonne|the sun', 'Das Gericht|judgement', 'Die Welt|the world'];
export function tarot(now) {                                          // one a day, all 22 before any repeats
  const d = new Date(now), i = Math.floor(Date.UTC(d.getFullYear(), d.getMonth(), d.getDate()) / 864e5) * 7 % 22, [de, en] = NAMES[i].split('|');
  return { de, en, at: [Math.floor(i / 10), i % 10], g: { Der: 'm', Die: 'f', Das: 'n' }[de.slice(0, 3)] };
}
