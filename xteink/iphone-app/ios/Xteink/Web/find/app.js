import * as M from './vendor/maplibre-gl.mjs';
M.setWorkerUrl(new URL('./vendor/maplibre-gl-worker.mjs', import.meta.url).href);
const $ = id => document.getElementById(id), app = $('app'), sheet = $('sheet'), calm = matchMedia('(prefers-reduced-motion: reduce)'), wide = matchMedia('(min-width: 820px) and (min-height: 480px)');
const css = name => getComputedStyle(document.documentElement).getPropertyValue(name).trim();
let stays = [], seen = [], now = 0, got = 0, chosen = 0, pin, shape, dots = [], drawing = 0, trailOn = false, ready = false;

/* Map */
function stubMap() {
  const source = { setData() {} };
  return {
    touchZoomRotate: { disableRotation() {} }, keyboard: { disableRotation() {} },
    on(name, fn) { if (name === 'style.load') setTimeout(fn, 0); },
    addSource() {}, addLayer() {}, getSource() { return source; }, getPadding() { return { top: 0, bottom: 0, left: 0, right: 0 }; },
    flyTo() {}, easeTo() {}, fitBounds() {}
  };
}
function makeMap() {
  const canvas = document.createElement('canvas');
  const webgl = canvas.getContext('webgl') || canvas.getContext('webgl2');
  if (window.XTEINK_SIMPLE_MAP || !webgl) {
    const host = document.getElementById('map');
    host.innerHTML = '<div class="fallback-map"></div>';
    return stubMap();
  }
  try {
    return new M.Map({ container: 'map', style: 'map-night.json', center: [-74, 45.5], zoom: 4, attributionControl: false, dragRotate: false, pitchWithRotate: false, fadeDuration: 150 });
  } catch (e) {
    document.getElementById('map').innerHTML = '<div class="fallback-map"></div>';
    return stubMap();
  }
}
const map = makeMap();
map.touchZoomRotate.disableRotation(); map.keyboard.disableRotation();
const none = { type: 'FeatureCollection', features: [] };
map.on('style.load', () => {
  map.addSource('near', { type: 'geojson', data: none }); map.addSource('trail', { type: 'geojson', data: none });
  map.addLayer({ id: 'near', type: 'fill', source: 'near', paint: { 'fill-color': css('--blue'), 'fill-opacity': .1 } }); map.addLayer({ id: 'near-edge', type: 'line', source: 'near', paint: { 'line-color': css('--blue'), 'line-opacity': .45, 'line-width': 1.2, 'line-dasharray': [2, 3] } });
  map.addLayer({ id: 'trail', type: 'line', source: 'trail', layout: { 'line-cap': 'round', 'line-join': 'round' }, paint: { 'line-color': css('--violet'), 'line-width': 2, 'line-opacity': .9 } });
  ready = true; if (stays.length) { near(stays[chosen]); if (trailOn) trail(false); }
});
function near(s) {
  if (!ready) return; const ring = []; for (let i = 0; i <= 64; i++) { const a = i / 64 * 2 * Math.PI; ring.push([s.lon + s.acc * Math.cos(a) / (111320 * Math.cos(s.lat * Math.PI / 180)), s.lat + s.acc * Math.sin(a) / 111320]); }
  map.getSource('near').setData({ type: 'Feature', properties: {}, geometry: { type: 'Polygon', coordinates: [ring] } });
}
const shown = () => sheet.offsetHeight - stops[stop], room = () => wide.matches ? { top: 170, bottom: 60, left: 60, right: 480 } : { top: 190, bottom: Math.min(shown(), app.clientHeight * .62) + 20, left: 40, right: 40 }, middle = () => wide.matches ? { top: 110, bottom: 0, left: 0, right: 420 } : { ...room(), left: 0, right: 0 };
function fly(s, zoom = 16.2) { map.flyTo({ center: [s.lon, s.lat], zoom, padding: middle(), duration: calm.matches ? 0 : 1500, curve: 1.3, essential: false }); }

/* Pin */
const DEVICE = '<svg class="xteink" viewBox="-6 0 702 1114"><rect x="-6" y="257" width="702" height="152" rx="4" fill="#0a0a0a"/><rect x="600" y="101" width="96" height="71" rx="4" fill="#0a0a0a"/><rect width="690" height="1114" rx="41" fill="#0a0a0a"/><rect x="13" y="7" width="664" height="1098" rx="33" fill="#29292b"/><rect class="screen" x="63" y="56" width="563" height="926" rx="10" fill="#f0efea"/><g fill="#77746b"><rect x="130" y="150" width="250" height="52"/><rect x="130" y="290" width="430" height="24"/><rect x="130" y="370" width="430" height="24"/><rect x="130" y="450" width="430" height="24"/><rect x="130" y="530" width="430" height="24"/><rect x="130" y="610" width="270" height="24"/></g><circle cx="345" cy="1045" r="40" fill="#4a4a4e"/></svg>', DIAL = '<svg class="dial" viewBox="-110 -110 220 220">' + Array.from({ length: 60 }, (_, i) => `<g transform="rotate(${i * 6}) translate(0 -70)"><line y2="-9" style="--i:${i}"/></g>`).join('') + '</svg>';
function place(s, drop) {
  if (window.XTEINK_SIMPLE_MAP) return;
  if (!pin) { shape = document.createElement('div'); shape.className = 'pin'; shape.innerHTML = `${DIAL}<div class="spot"></div><div class="bubble">${DEVICE}</div>`; pin = new M.Marker({ element: shape, anchor: 'top-left' }).setLngLat([s.lon, s.lat]).addTo(map); }
  pin.setLngLat([s.lon, s.lat]); if (drop) { shape.classList.remove('drop'); void shape.offsetWidth; shape.classList.add('drop'); }
}

/* Words */
const clock = t => new Date(t * 1000).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' }), midnight = d => new Date(d.getFullYear(), d.getMonth(), d.getDate());
function day(t) { const d = new Date(t * 1000), n = Math.round((midnight(new Date()) - midnight(d)) / 864e5); return n === 0 ? 'Today' : n === 1 ? 'Yesterday' : d.toLocaleDateString([], { weekday: 'short', month: 'short', day: 'numeric' }); }
const old = t => now + Date.now() / 1000 - got - t;
function ago(t) { const m = Math.max(0, Math.floor(old(t) / 60)), h = Math.floor(m / 60), d = Math.floor(h / 24), many = (n, w) => `${n} ${w}${n > 1 ? 's' : ''} ago`; return m < 1 ? 'Now' : h < 1 ? many(m, 'minute') : d < 1 ? many(h, 'hour') : many(d, 'day'); }
let hush; function toast(text, stay) { clearTimeout(hush); $('toast').textContent = text; $('toast').classList.toggle('on', !!text); if (text && !stay) hush = setTimeout(() => $('toast').classList.remove('on'), 4200); }

/* Panel: three heights, thrown or dragged */
let stops = [0, 0, 0], stop = 1, held = null;
function measure() { const whole = sheet.offsetHeight, cards = document.querySelector('.row'); stops = [0, Math.max(0, whole - Math.min(cards.offsetTop + cards.offsetHeight + 18, app.clientHeight * .7)), whole - $('pull').offsetHeight]; }
function settle(to, move = true) { stop = to; measure(); app.style.setProperty('--down', stops[stop] + 'px'); $('body').style.overflowY = stop === 0 || wide.matches ? 'auto' : 'hidden'; if (stop && !wide.matches) $('body').scrollTop = 0; if (move && stop && stays[chosen]) trailOn ? frame() : map.easeTo({ padding: middle(), duration: 500 }); }
function hold(area) {
  area.addEventListener('pointerdown', e => { if (wide.matches || e.button || (area === $('body') && stop === 0)) return; held = { y: e.clientY, last: e.clientY, t: e.timeStamp, v: 0, on: false, area }; });
}
hold($('pull')); hold($('body'));
addEventListener('pointermove', e => { if (!held) return; const m = e.clientY - held.y; if (!held.on && Math.abs(m) < 7) return; if (!held.on) { held.on = true; sheet.classList.add('held'); } held.v = .7 * (e.clientY - held.last) / Math.max(1, e.timeStamp - held.t) + .3 * held.v; held.last = e.clientY; held.t = e.timeStamp; let y = stops[stop] + m; if (y < 0) y /= 4; app.style.setProperty('--down', Math.min(stops[2], y) + 'px'); held.at = y; });
let dragged = 0; for (const end of ['pointerup', 'pointercancel']) addEventListener(end, () => { if (!held) return; const h = held; held = null; if (!h.on) return; dragged = Date.now(); sheet.classList.remove('held'); const aim = h.at + h.v * 220; settle([0, 1, 2].reduce((a, b) => Math.abs(stops[b] - aim) < Math.abs(stops[a] - aim) ? b : a)); });
addEventListener('click', e => { if (Date.now() - dragged < 250) { e.stopPropagation(); e.preventDefault(); } }, true);
$('body').style.touchAction = 'pan-y'; $('grip').onclick = () => settle(stop === 1 ? 0 : 1);

/* One location */
function tell() {
  const s = stays[chosen]; if (!s) return; $('where').textContent = s.name || 'Place without a name';
  $('when').textContent = chosen ? `${day(s.to)}, ${clock(s.to)}` : old(s.to) < 60 ? 'Seen just now' : `Seen ${ago(s.to)}`; $('metres').textContent = s.acc; $('near').hidden = false; $('count').textContent = stays.length; if ($('times').hidden) { $('times').hidden = false; settle(stop, false); } $('lastnote').textContent = ago(stays[0].to);
}
function show(i, drop, go = true) {
  chosen = i; const s = stays[i]; place(s, drop); near(s); tell(); $('go').href = `https://maps.apple.com/?daddr=${s.lat},${s.lon}`; $('go').classList.remove('off'); if (go) fly(s);
}
function list() {
  $('list').replaceChildren(...stays.map((s, n) => { const li = document.createElement('li'), b = document.createElement('button'), e = document.createElement('em'), d = document.createElement('div'), t = document.createElement('b'), w = document.createElement('small'); e.textContent = n + 1; t.textContent = s.name || 'Place without a name'; w.textContent = `${day(s.to)}, ` + (clock(s.from) === clock(s.to) ? clock(s.to) : `${clock(s.from)} to ${clock(s.to)}`); d.append(t, w); b.append(e, d); b.onclick = () => { settle(1, false); show(n, true); }; li.append(b); return li; }));
}

/* Trail: the last 10 places, or the single sightings while there is only one place */
const points = () => stays.length > 1 ? stays.map(s => ({ ...s, t: s.to })) : seen;
function frame() { if (window.XTEINK_SIMPLE_MAP) return; const p = points(); if (!p.length) return; const b = new M.LngLatBounds(); p.forEach(s => b.extend([s.lon, s.lat])); const r = room(), has = map.getPadding(); map.fitBounds(b, { padding: { top: r.top + 20 - has.top, bottom: r.bottom + 14 - has.bottom, left: r.left - has.left, right: r.right - has.right }, maxZoom: 17.5, duration: calm.matches ? 0 : 1200 }); }
function clear() { if (window.XTEINK_SIMPLE_MAP) return; shape?.classList.remove('small'); cancelAnimationFrame(drawing); dots.forEach(d => d.remove()); dots = []; if (ready) map.getSource('trail').setData(none); }
function trail(animate) {
  if (window.XTEINK_SIMPLE_MAP) return;
  clear(); const p = points().slice().reverse(); if (!p.length || !ready) return; shape.classList.add('small');
  const dot = i => { const n = p.length - i; if (n === 1) return; const b = document.createElement('button'), s = document.createElement('span'); b.className = 'dot'; s.textContent = n; b.append(s); const when = `${day(p[i].t)}, ${clock(p[i].t)}`; b.setAttribute('aria-label', `Location ${n}, ${when}`); b.onclick = () => stays.length > 1 ? show(n - 1, true) : toast(`Seen ${when}`); dots.push(new M.Marker({ element: b }).setLngLat([p[i].lon, p[i].lat]).addTo(map)); };
  const line = c => map.getSource('trail').setData(c.length > 1 ? { type: 'Feature', properties: {}, geometry: { type: 'LineString', coordinates: c } } : none), all = p.map(s => [s.lon, s.lat]);
  if (!animate || calm.matches) { all.forEach((_, i) => dot(i)); line(all); return; }
  let first, done = -1; const each = Math.min(420, 2600 / p.length);
  const step = t => { first ??= t; const at = Math.max(0, (t - first - 700) / each), i = Math.min(p.length - 1, Math.floor(at)), f = at - i; while (done < i && t - first >= 700) dot(++done); if (i >= p.length - 1) { line(all); return; } line([...all.slice(0, i + 1), [all[i][0] + (all[i + 1][0] - all[i][0]) * f, all[i][1] + (all[i + 1][1] - all[i][1]) * f]]); drawing = requestAnimationFrame(step); };
  drawing = requestAnimationFrame(step);
}
$('trail').onchange = () => { trailOn = $('trail').checked; if (!trailOn) { clear(); if (stays.length) show(0, false); return; } if (!stays.length) return; show(0, false, false); if (stop === 0) settle(1, false); frame(); trail(true); };

/* Asking */
async function known() { try { const r = await fetch('data?kept', { cache: 'no-store' }), d = await r.json(); if (r.ok && d.stays.length && !stays.length) take(d); } catch { } }  // the places from before, while Apple is asked
async function look(fresh) {
  $('again').classList.add('looking');
  try {
    if (!stays.length) await known();
    const r = await fetch('data' + (fresh ? '?fresh' : ''), { cache: 'no-store' }); if (!r.ok) throw 0; take(await r.json(), fresh);
  } catch { $('problem').hidden = false; $('problem').textContent = 'Find cannot look just now. Try again.'; if (!stays.length) { $('where').textContent = 'No connection'; settle(1, false); } }
  $('again').classList.remove('looking');
}
function take(d, fresh) {
  const before = stays[0]?.to, first = !stays.length; stays = d.stays; seen = d.seen; now = d.now; got = Date.now() / 1000; $('problem').hidden = !d.problem; $('problem').textContent = d.problem; list();
  if (!stays.length) { $('where').textContent = 'No location yet'; $('when').textContent = 'A place is saved when this device can reach the reader or hear it nearby.'; $('go').classList.add('off'); }
  else if (first || before !== stays[0].to) { if (first) settle(1, false); trailOn ? (show(0, true, false), frame(), trail(true)) : show(0, true); if (!first) toast('New location'); } else { tell(); if (fresh) toast('No newer location yet'); }
  if (first && !stays.length) settle(1, false);
}
let awake = false; async function power() { try { const d = await (await fetch('reader', { cache: 'no-store' })).json(); awake = d.awake; notes(); if (d.battery == null) return; $('percent').textContent = d.battery; $('battery').title = `Measured ${day(d.at)}, ${clock(d.at)}`; if ($('battery').hidden) { $('battery').hidden = false; settle(stop, false); } } catch { } }

/* Ping and wake */
let job = { what: '', step: '' }, follow; const busy = () => ['waiting', 'found', 'flashing'].includes(job.step);
function notes() {
  const on = busy(), ping = job.what === 'ping' && on, wake = job.what === 'wake' && on;
  $('ping').classList.toggle('busy', ping); $('wake').classList.toggle('busy', wake); $('ping').classList.toggle('off', wake); $('wake').classList.toggle('off', ping);
  $('pingnote').textContent = ping ? (job.step === 'flashing' ? 'Flashing. Tap to stop' : 'Waiting. Tap to cancel') : 'Flash its light'; $('wakenote').textContent = wake ? 'Waiting. Tap to cancel' : awake ? 'Awake now' : 'Keep on for 10 min';
  shape?.classList.toggle('waiting', on && job.step !== 'flashing'); shape?.classList.toggle('flashing', job.step === 'flashing');
}
function news(next) {
  const was = job; job = next; if (was.step !== job.step && was.what) {
    if (job.step === 'found') toast('Found it. Waking it up'); if (job.step === 'flashing') toast('Flashing its light now', true); if (job.step === 'done') { toast(job.what === 'ping' ? 'Ping finished' : 'Awake for 10 minutes'); awake = job.what === 'wake'; } if (job.step === 'stopped') toast('Stopped'); if (job.step === 'failed') toast('No answer. It may be away from home Wi-Fi');
  }
  notes(); clearTimeout(follow); if (busy()) follow = setTimeout(async () => { try { news(await (await fetch('job', { cache: 'no-store' })).json()); } catch { follow = setTimeout(() => news(job), 3000); } }, 900);
}
async function send(what) {
  try { const r = await fetch(busy() ? 'stop' : what, { method: 'POST', headers: { 'X-Xteink': '1' } }); if (!r.ok) throw 0; const starting = !busy(), d = await r.json(); if (starting) { job = d; if (stays.length) { trailOn = $('trail').checked = false; clear(); show(0, false); } if (!awake) toast('Asleep. It listens about every 30 minutes'); } news(d); } catch { toast('The Xteink does not answer'); }
}
$('ping').onclick = () => send('ping'); $('wake').onclick = () => send('wake');
$('last').onclick = $('center').onclick = () => { if (!stays.length) return; trailOn = $('trail').checked = false; clear(); if (stop === 0) settle(1, false); show(0, true); };
$('again').onclick = () => { look(true); power(); }; $('go').classList.add('off');
document.addEventListener('visibilitychange', () => { if (!document.hidden) { look(); power(); } }); addEventListener('resize', () => settle(stop)); setInterval(tell, 15000); setInterval(() => { if (!document.hidden) look(); }, 300000);
settle(2, false); look(); power(); fetch('job').then(r => r.json()).then(news).catch(() => { });