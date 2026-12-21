// Chess.com tuned for the Kobo's e-ink screen: nothing moves or fades (every frame costs the Kobo's processor a full redraw), no background
// paintings, the light look, a plain high-contrast board with Chess.com's standard pieces. Added to every page when it shows and when it has
// loaded; safe to run twice. Chess.com rebuilds parts of its page after loading (and drops what it did not make), so a check once a second
// puts the tuning back.
(() => {
  if (document.__eink) return; document.__eink = 1; window.__eink = 1;
  const css = `
    /* near-instant rather than none: Chess.com waits for "animation/transition finished" signals (the bot does not move without them) */
    *, *::before, *::after { animation-duration: 1ms !important; animation-delay: 0s !important; transition-duration: 1ms !important; transition-delay: 0s !important; scroll-behavior: auto !important; }
    html body, html body.theme-background, .theme-background { background-image: none !important; background-color: #fff !important; }
    html body wc-chess-board, html body .board, html body chess-board {
      background: repeating-conic-gradient(#9a9a9a 0 25%, #f4f4f4 0 50%) 0 0 / 25% 25% !important; --move-animation-duration: 1ms !important; }
    /* the whole game on one screen: the board leaves room for the two player rows, the site's top bar and the buttons fixed at the bottom */
    html body wc-chess-board { width: min(calc(100vw - 16px), calc(100vh - 286px)) !important; height: min(calc(100vw - 16px), calc(100vh - 286px)) !important;
      margin-left: auto !important; margin-right: auto !important; }
    /* names and clocks made for the dark look: black on white */
    .cc-user-username-white, .cc-user-block-white, .cc-user-block-white * { color: #000 !important; text-shadow: none !important; }
    html body .piece, html body .promotion-piece { will-change: auto !important; }
    ${['wp','wn','wb','wr','wq','wk','bp','bn','bb','br','bq','bk'].map(p =>
      `html body .piece.${p}, html body .promotion-piece.${p} { background-image: url(https://images.chesscomfiles.com/chess-themes/pieces/neo/150/${p}.png) !important; }`).join('\n')}
  `;
  const fix = () => {
    const h = document.documentElement; if (!h) return;
    if (!document.getElementById('eink-style')) { const s = document.createElement('style'); s.id = 'eink-style'; s.textContent = css; h.appendChild(s); }
    else if (h.lastElementChild && h.lastElementChild.id !== 'eink-style' && h.lastElementChild.nodeName === 'STYLE') h.appendChild(document.getElementById('eink-style'));   // stay last: last wins
    // Chess.com's light look (black on white) instead of its dark one, which turns to grey mush on e-ink
    if (h.classList.contains('dark-mode')) h.classList.remove('dark-mode');
    if (!h.classList.contains('light-mode')) h.classList.add('light-mode');
  };
  fix(); document.addEventListener('DOMContentLoaded', fix); addEventListener('load', fix); setInterval(fix, 1000);
  new MutationObserver(fix).observe(document.documentElement, { attributes: true, attributeFilter: ['class'] });
  // animations started from scripts (piece slides): make them finish at once
  if (!Element.prototype.animate.__eink) { const animate = Element.prototype.animate;
    Element.prototype.animate = function (k, o) { o = typeof o === 'number' ? { duration: 1 } : Object.assign({}, o, { duration: 1, delay: 0 }); return animate.call(this, k, o); };
    Element.prototype.animate.__eink = 1; }
})();
