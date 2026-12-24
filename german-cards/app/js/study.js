// A session. The rules answer at once; every animation is a copy laid on top, so quick typing never waits.
import { counts, pick, record, day, compartment, asksGerman } from './deck.js';
import { answer, wait } from './srs.js';
import { multiplier, ROW_FULL } from './score.js';
import { card, RATINGS } from './faces.js';
import { troupe, spr, coin, COIN, SAD } from './sprites.js';
import { Crt } from './crt.js';
import { fx, speak, mood } from './sound.js';

const calm = matchMedia('(prefers-reduced-motion: reduce)'), hover = matchMedia('(hover: hover)');
const sleep = ms => new Promise(r => setTimeout(r, ms));

export function study(app) {
  const { store, words, byN, view } = app, s = { done: 0, row: 0, last: null, undo: [], now: null, count: 0 };
  const $ = q => view.querySelector(q), prefs = () => store.state.settings;
  view.innerHTML = `<div class="layout study">
    <section class="bench"><div class="troupe">${troupe()}</div>
      <div class="table" id="table"><i class="under"></i><i class="under"></i><div id="slot"></div></div>
      <div class="controls" id="controls"></div></section>
    <aside class="rack">
      <section class="module score"><h2>${coin(COIN.points)}Points today</h2><b class="total" id="points"></b>
        <p class="sum"><b id="chips">0</b><i>×</i><b id="mult">1</b></p></section>
      <section class="module rowbox"><h2>In a row<span id="times"></span></h2><div class="ticks" id="row">${'<i></i>'.repeat(ROW_FULL + 1)}</div></section>
      <section class="module left"><h2>This pack<span id="left"></span></h2><div class="ticks run" id="run"></div>
        <button class="btn wide" id="undo">Undo</button></section>
      <section class="module keys"><p><kbd>Space</kbd> turn <kbd>1</kbd> to <kbd>4</kbd> answer <kbd>R</kbd> hear <kbd>U</kbd> undo</p></section>
    </aside></div>`;
  let shown = day(store.state, Date.now()).points;

  function rack() {
    const c = counts(words, store.state, Date.now()), total = Math.min(48, s.done + c.left), at = Math.round(s.done / (s.done + c.left) * total);
    $('#left').textContent = `${c.left} left`;
    $('#run').innerHTML = Array.from({ length: total }, (_, i) => `<i class="${i < at ? 'on' : i === at ? 'head' : ''}"></i>`).join('');
    [...$('#row').children].forEach((t, i) => t.classList.toggle('on', i < s.row));
    $('#row').classList.toggle('full', s.row > ROW_FULL);
    $('#times').textContent = s.row > 1 ? `×${multiplier(s.row).toFixed(1)}` : '';
    view.querySelector('[data-joker="row"]').classList.toggle('hot', s.row > ROW_FULL);
    $('#undo').disabled = !s.undo.length;
    $('#table').dataset.under = Math.min(2, c.left - 1);
    mood(s.row);
  }
  const points = v => { shown = v; $('#points').textContent = v.toLocaleString('en'); };
  const sum = (chips, times) => { $('#chips').textContent = chips; $('#mult').textContent = times.toFixed(times % 1 ? 1 : 0); };

  // One after the other the jokers jump and pay in; then both boxes are multiplied into the total.
  function jump(id, text) {
    const el = $(`[data-joker="${id}"]`);
    if (!el) return;
    el.getAnimations().forEach(a => a.cancel());
    el.animate([{ transform: 'none' }, { transform: 'translateY(-16px) rotate(-9deg) scale(1.16)', offset: .3 }, { transform: 'translateY(0) rotate(7deg) scale(1.05)', offset: .6 }, { transform: 'none' }], { duration: 330, easing: 'ease-out' });
    el.insertAdjacentHTML('beforeend', `<span class="pay ${text[0] === '×' ? 'red' : ''}">${text}</span>`);
    const pay = el.lastElementChild;
    setTimeout(() => pay.remove(), 800);
  }
  const thump = el => el.animate([{ transform: 'scale(1.22) rotate(-3deg)' }, { transform: 'none' }], { duration: 170, easing: 'cubic-bezier(.2,.9,.3,1.6)' });
  async function tally(events, to) {
    const run = ++s.count, from = shown, gone = () => run !== s.count || !$('#chips'), row = s.row;
    let chips = 0, times = 1;
    points(from);
    if (calm.matches) { for (const e of events) { chips += e.add || 0; times = e.times || times; } sum(chips, times); return points(to); }
    sum(0, 1);
    for (const [i, e] of events.entries()) {
      await sleep(i ? 135 : 80);
      if (gone()) return;
      if (e.times) times = e.times; else chips += e.add;
      sum(chips, times);
      thump(e.times ? $('#mult') : $('#chips'));
      jump(e.by, e.times ? `×${e.times.toFixed(1)}` : `+${e.add}`);
      if (e.by !== 'sad') { fx('score', Math.min(row - 1, 7) + i); if (i) fx('honk', i * 2); }
    }
    await sleep(120);
    for (let i = 1; i <= 6; i++) {
      if (gone()) return;
      points(Math.round(from + (to - from) * i / 6));
      await sleep(26);
    }
    if (!gone()) thump($('#points'));
  }

  function next() {
    const n = pick(words, store.state, s.last, Date.now());
    if (!n) { s.now = null; app.finished = true; app.go('#learn'); return; }   // null: more keys count for nothing
    const toGerman = asksGerman(store.state, n);
    s.now = { n, toGerman, open: false };
    draw('deal');
    if (!toGerman && prefs().sound) speak(byN.get(n).a);
  }

  function draw(how) {
    const { n, toGerman, open } = s.now, old = store.state.cards[n], now = Date.now();
    $('#slot').innerHTML = card(byN.get(n), { toGerman, open, isNew: !old, box: compartment(old) });
    Crt.mood((open || !toGerman) && byN.get(n).g?.replace('p', 'f') || 'x', s.row);   // the paint takes the article's colour
    const el = $('.card');
    $('#controls').innerHTML = open
      ? RATINGS.map((name, i) => `<button class="rate r${i + 1}" data-rate="${i + 1}"><kbd>${i + 1}</kbd><b>${name}</b><span>${wait(answer(old, i + 1, now), now)}</span></button>`).join('')
      : `<button class="btn go" id="flip">Turn the card</button>`;
    rack();
    fit(el);
    if (calm.matches || !how) return;
    if (how === 'deal') {
      fx('deal');
      el.animate([{ transform: 'translate(24%, 34px) rotate(7deg) scale(.86)', opacity: 0 }, { transform: 'none', opacity: 1 }], { duration: 260, easing: 'cubic-bezier(.2,.9,.3,1.15)' });
    } else {
      el.animate([{ transform: 'perspective(1400px) translateY(-16px) scale(1.03) rotateY(-90deg)', easing: 'cubic-bezier(.15,.7,.3,1)' }, { transform: 'perspective(1400px) translateY(-6px) scale(1.015) rotateY(6deg)', offset: .68, easing: 'ease-in-out' }, { transform: 'perspective(1400px) translateY(0) scale(1) rotateY(0)' }], { duration: 290, delay: 110, fill: 'backwards' });
    }
  }

  // A long card shrinks a little, so card and answer buttons are on the screen together.
  function fit(el) {
    const room = innerHeight - 40 - $('#table').getBoundingClientRect().top - scrollY - $('#controls').offsetHeight - 24;
    el.style.zoom = 1;
    for (let z = .95; el.offsetHeight * el.style.zoom > room && z > .76; z -= .05) el.style.zoom = z.toFixed(2);
  }

  // A copy of the card as it is now, laid exactly over it.
  function ghost() {
    const el = $('.card');
    el.getAnimations().forEach(a => a.finish());                       // measured flat, even if it is still turning
    const r = el.getBoundingClientRect(), g = el.cloneNode(true), z = +el.style.zoom || 1;
    document.querySelectorAll('.ghost').forEach((old, i, all) => { if (i < all.length - 2) old.remove(); });
    g.classList.add('ghost');
    g.setAttribute('aria-hidden', 'true');
    g.style.cssText = `zoom:${z};left:${r.left / z}px;top:${r.top / z}px;width:${r.width / z}px;height:${r.height / z}px`;
    document.body.append(g);
    return g;
  }
  const play = (g, frames, options) => { g.animate(frames, { fill: 'forwards', ...options }).finished.catch(() => {}).then(() => g.remove()); };

  function flip() {
    const w = byN.get(s.now.n);
    fx('flip');
    if (!calm.matches) play(ghost(), [{ transform: 'perspective(1400px) translateY(0) scale(1) rotateY(0)' }, { transform: 'perspective(1400px) translateY(-16px) scale(1.03) rotateY(90deg)' }], { duration: 110, easing: 'cubic-bezier(.5,0,.9,.6)' });
    s.now.open = true;
    draw('flip');
    scrollTo({ top: 0 });
    if (prefs().sound) speak(s.now.toGerman ? w.a : w.s[0].a);
  }

  function rate(r) {
    const { n } = s.now;
    if (!calm.matches) {
      const g = ghost(), away = r === 1 ? 'translate(-4%, 60px) rotate(-5deg) scale(.9)' : `translate(${34 + r * 12}vw, -${8 + r * 5}vh) rotate(${6 + r * 4}deg)`;
      g.insertAdjacentHTML('beforeend', r === 1 ? `<span class="sadclown">${spr('jokers', SAD)}</span>` : `<i class="stamp r${r}">${RATINGS[r - 1]}</i>`);
      play(g, [{ transform: 'none', opacity: 1, offset: 0 }, { transform: 'scale(.975) rotate(-.8deg)', opacity: 1, offset: .15 }, { transform: 'none', opacity: 1, offset: .36, easing: 'ease-in-out' }, { transform: r === 1 ? 'translateY(-6px)' : 'translate(-14px, 5px) rotate(-1.5deg)', opacity: 1, offset: .5, easing: 'cubic-bezier(.5,0,.9,.55)' }, { transform: away, opacity: r === 1 ? 0 : 1, offset: 1 }],
        { duration: r === 1 ? 780 : 560 });
    }
    fx('stamp');
    if (r === 1) fx('sad');
    const before = { row: s.row, last: s.last, now: s.now, points: shownNow() };
    const won = record(store.state, n, r, s.row, Date.now(), byN.get(n).g);
    s.undo.push({ ...before, take: won.undo });
    s.row = won.row;
    s.last = n;
    s.done++;
    store.save();
    tally(won.events, shownNow());
    next();
  }
  const shownNow = () => day(store.state, Date.now()).points;

  function undo() {
    const u = s.undo.pop();
    if (!u) return;
    u.take();
    Object.assign(s, { row: u.row, last: u.last, now: { ...u.now, open: true }, done: s.done - 1, count: s.count + 1 });
    sum(0, 1);
    points(shownNow());
    store.save();
    draw('deal');
  }

  function onKey(e) {
    if (!s.now || e.metaKey || e.ctrlKey || e.altKey || e.repeat || app.detail.open) return;
    const { open, toGerman, n } = s.now, k = e.key.toLowerCase();
    if (k === ' ' || (k === 'enter' && !e.target.closest('button, a'))) { if (k === ' ') e.preventDefault(); if (!open) flip(); }
    else if (open && k >= '1' && k <= '4') rate(+k);
    else if (k === 'r' && (open || !toGerman)) speak(byN.get(n).a);  // not before the answer: it would give it away
    else if (k === 'u') undo();
  }
  const onKeyUp = e => { if (e.key === ' ' && e.target.closest?.('button')) e.preventDefault(); };   // Space means "turn", also on a focused button
  function onClick(e) {
    const b = e.target.closest('[data-rate], #flip, #undo');
    if (!s.now || (e.detail > 1 && b?.id !== 'undo')) return;          // a double click must not also press the button that appears there
    if (b) return b.id === 'flip' ? flip() : b.id === 'undo' ? undo() : rate(+b.dataset.rate);
    if (!s.now.open && e.target.closest('.card') && !e.target.closest('button')) flip();
  }
  function onMove(e) {                                                 // the card leans toward the pointer
    const el = $('#slot .card');
    if (!el || calm.matches || !hover.matches) return;
    const r = el.getBoundingClientRect(), x = (e.clientX - r.left) / r.width - .5, y = (e.clientY - r.top) / r.height - .5, over = Math.abs(x) < .5 && Math.abs(y) < .5;
    el.style.setProperty('--rx', over ? `${(-y * 3.5).toFixed(2)}deg` : '0deg');
    el.style.setProperty('--ry', over ? `${(x * 4.5).toFixed(2)}deg` : '0deg');
    el.classList.toggle('up', over);
  }
  addEventListener('keydown', onKey);
  addEventListener('keyup', onKeyUp);
  view.addEventListener('click', onClick);
  view.addEventListener('pointermove', onMove);
  points(shown);
  next();
  return () => {
    s.count++;
    removeEventListener('keydown', onKey);
    removeEventListener('keyup', onKeyUp);
    view.removeEventListener('click', onClick);
    view.removeEventListener('pointermove', onMove);
    mood(0);
  };
}
