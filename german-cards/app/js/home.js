// The start page: today's pack, the jokers and the card box. At the end of a day also the receipt and a tarot card.
import { counts, day, addMore, daysInARow, boxes, totalPoints, BOX } from './deck.js';
import { spr, coin, COIN, TROUPE, MATERIAL, today, tarot } from './sprites.js';
import { shape } from './faces.js';
import { fx } from './sound.js';
import { Crt } from './crt.js';

const DATE = { weekday: 'long', day: 'numeric', month: 'long' }, calm = matchMedia('(prefers-reduced-motion: reduce)');
const wavy = word => `<h1 aria-label="${word}">${[...word].map((c, i) => `<span aria-hidden="true" style="--i:${i}">${c}</span>`).join('')}</h1>`;

function receipt(t) {
  const line = (k, v) => `<div><dt>${k}</dt><dd>${v}</dd></div>`;
  return `<div class="sheet"><p class="sheet-head">karteikasten<span>receipt</span></p>
    <dl>${line('Answers', t.done)}${line('Remembered', t.right)}${line('New words', t.fresh)}${line('Best row', t.best)}</dl>
    <p class="sheet-total"><span>Points</span><b>${t.points.toLocaleString('en')}</b></p></div>`;
}
function daily(now) {
  const c = tarot(now);
  return `<figure class="tarot">${spr('tarots', c.at)}<figcaption>Your card today<b lang="de" class="g-${c.g || 'x'}">${c.g ? shape(c.g) : ''}${c.de}</b>${c.en}</figcaption></figure>`;
}

export function home(app) {
  const { store, words, view } = app, now = Date.now(), c = counts(words, store.state, now), t = day(store.state, now), look = today(now);
  const b = boxes(words, store.state), days = daysInARow(store.state, now), finished = app.finished;
  app.finished = app.opening = false;
  const metric = (k, v, note, cls = '') => `<div class="metric ${cls}"><span>${k}</span><b>${v}</b><small>${note}</small></div>`;
  const fan = `<div class="fan">${TROUPE.map((j, i) => `<span class="joker" style="--i:${i - (TROUPE.length - 1) / 2}" data-says="${j.says}" role="img" aria-label="${j.tag}: ${j.says}">${spr('jokers', j.at)}</span>`).join('')}</div>`;
  const pack = c.left ? { at: look.pack, label: `Open ${c.left} ${c.left === 1 ? 'card' : 'cards'}` } : c.unseen ? { at: [7, 0], label: 'Learn 10 more words' } : null;
  view.innerHTML = `<div class="layout home">
    <section class="bench">
      <p class="eyebrow">${new Date(now).toLocaleDateString('en-GB', DATE)}</p>
      ${wavy(c.left || !t.done ? 'learn' : 'done')}
      <div class="stage">${!c.left && t.done ? `<div class="prize">${receipt(t)}${daily(now)}</div>` : fan}
        ${pack && c.left ? `<button class="pack" id="pack" aria-label="${pack.label}">${spr('packs', pack.at)}</button>` : ''}</div>
    </section>
    <aside class="rack">
      <section class="module"><h2>Today</h2>
        <div class="metrics">${metric('New', c.fresh, 'words', 'blue')}${metric('To review', c.review + c.learning, c.learning ? `${c.learning} still learning` : 'cards', 'red')}
          ${metric('Days', days, 'in a row', 'gold')}${metric(`${coin(COIN.points)}Points`, t.points.toLocaleString('en'), `${totalPoints(store.state).toLocaleString('en')} in all`, 'gold')}</div>
        ${pack ? `<button class="btn go" id="start">${pack.label}</button>` : '<p class="small">Nothing is due today.</p>'}</section>
      <section class="module"><h2>Card box<span>${(words.length - b[0]).toLocaleString('en')} of ${words.length.toLocaleString('en')} met</span></h2>
        <div class="box">${BOX.map((name, i) => `<a href="#words?box=${i}">${spr('decks', MATERIAL[i])}<span>${name}</span>
          <span class="bar"><i style="width:${b[i] ? Math.max(1.5, b[i] / words.length * 100) : 0}%"></i></span><b>${b[i].toLocaleString('en')}</b></a>`).join('')}</div>
        <p class="small">The longer you remember a word, the better its card: stone, paper, steel, then gold.</p></section>
      <section class="module"><h2>How points work</h2>
        <ul class="rules">${TROUPE.map(j => `<li>${spr('jokers', j.at)}<b class="${'mfn'.includes(j.id) ? 'g-' + j.id : ''}">${'mfn'.includes(j.id) ? shape(j.id) : ''}${j.tag}</b><span>${j.says}</span></li>`).join('')}</ul>
        <p class="small">You cannot lose points. Forgetting a word only starts a new row.</p></section>
    </aside></div>`;
  if (!c.left && t.done) Crt.mood('done');
  if (finished && t.done) {
    view.querySelector('.sheet')?.classList.add('printing');
    view.querySelector('.tarot')?.classList.add('drawn');
    fx('print');
    setTimeout(() => { fx('done'); if (location.hash === '#learn') Crt.mood('done', 6); }, 750);
  }

  async function open() {
    if (app.opening) return;
    app.opening = true;
    if (!c.left) { addMore(store.state, Date.now()); store.save(); }
    const p = view.querySelector('#pack');
    if (p && !calm.matches) {                                         // shake, burst, cards fly out
      fx('press');
      await p.animate([0, -5, 6, -7, 7, -4, 0].map((r, i) => ({ transform: `rotate(${r}deg) scale(${1 + i * .02})` })), { duration: 300 }).finished;
      fx('rip');
      const r = p.getBoundingClientRect();
      for (let i = 0; i < 7; i++) {
        const card = document.createElement('div'), a = (i - 3) * 24;
        card.className = 'burst';
        card.style.cssText = `left:${r.left + r.width / 2}px;top:${r.top + r.height / 2}px`;
        card.innerHTML = spr('decks', look.back);
        document.body.append(card);
        card.animate([{ transform: 'translate(-50%,-50%) scale(.5)', opacity: 1 }, { transform: `translate(-50%,-50%) rotate(${a}deg) translateY(-${46 + i % 3 * 8}vh) scale(1.15)`, opacity: 1, offset: .8 }, { transform: `translate(-50%,-50%) rotate(${a * 1.3}deg) translateY(-90vh)`, opacity: 0 }],
          { duration: 620, easing: 'cubic-bezier(.1,.7,.4,1)' }).finished.finally(() => card.remove());
      }
      await p.animate([{ transform: 'scale(1.12)', filter: 'brightness(1)' }, { transform: 'scale(1.5)', filter: 'brightness(3)', opacity: 0 }], { duration: 230, fill: 'forwards' }).finished;
    }
    app.opening = false;
    if (view.contains(p) || !p) app.go('#study');
  }
  view.querySelector('#pack')?.addEventListener('click', open);
  view.querySelector('#start')?.addEventListener('click', open);
}
