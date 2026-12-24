// All sound. Effects are made here from tones and noise; the music is the user's own False Memory loop.
let ctx, out, music, opened = false;
const prefs = { fx: true, music: false };
const voice = new Audio();

function open() {
  if (!ctx) {
    const C = window.AudioContext || window.webkitAudioContext;
    if (!C) return null;
    ctx = new C();
    out = ctx.createGain();
    out.gain.value = 0.5;
    out.connect(ctx.destination);
  }
  if (ctx.state === 'suspended') ctx.resume();
  return ctx;
}
function tone(f0, f1, len, vol, type = 'sine', at = 0) {
  const t = ctx.currentTime + at, o = ctx.createOscillator(), g = ctx.createGain();
  o.type = type;
  o.frequency.setValueAtTime(f0, t);
  o.frequency.exponentialRampToValueAtTime(f1, t + len);
  g.gain.setValueAtTime(0.0001, t);
  g.gain.exponentialRampToValueAtTime(vol, t + 0.004);
  g.gain.exponentialRampToValueAtTime(0.0001, t + len);
  o.connect(g).connect(out);
  o.start(t);
  o.stop(t + len + 0.02);
}
let hiss;
function noise(f0, f1, len, vol, q = 1, at = 0) {
  if (!hiss) {
    hiss = ctx.createBuffer(1, ctx.sampleRate * 0.5, ctx.sampleRate);
    const d = hiss.getChannelData(0);
    for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1;
  }
  const t = ctx.currentTime + at, s = ctx.createBufferSource(), b = ctx.createBiquadFilter(), g = ctx.createGain();
  s.buffer = hiss;
  b.type = 'bandpass';
  b.Q.value = q;
  b.frequency.setValueAtTime(f0, t);
  b.frequency.exponentialRampToValueAtTime(f1, t + len);
  g.gain.setValueAtTime(vol, t);
  g.gain.exponentialRampToValueAtTime(0.0001, t + len);
  s.connect(b).connect(g).connect(out);
  s.start(t, Math.random() * 0.2, len + 0.02);
}
const SCALE = [0, 3, 5, 7, 10, 12, 15, 17, 19, 22, 24];              // minor pentatonic: rises with your row
const note = i => 262 * 2 ** (SCALE[Math.min(i, SCALE.length - 1)] / 12);
const EFFECTS = {
  press: () => noise(2600, 1400, 0.025, 0.25, 2),
  deal: () => noise(900, 3800, 0.11, 0.4, 0.8),
  flip: () => { noise(3200, 900, 0.09, 0.45, 0.7); noise(1800, 1500, 0.02, 0.5, 3, 0.09); },
  stamp: () => { tone(130, 46, 0.14, 0.7); noise(700, 240, 0.05, 0.6, 0.8); },
  score: i => { tone(note(i), note(i), 0.12, 0.13, 'triangle'); tone(note(i) * 2, note(i) * 2, 0.05, 0.03, 'square'); },
  honk: i => { const f = 210 * 2 ** (i / 7); tone(f, f * 1.25, 0.07, 0.10, 'sawtooth'); tone(f * 1.26, f * 0.9, 0.11, 0.11, 'sawtooth', 0.06); },
  sad: () => [[233, 228], [220, 215], [208, 202], [196, 165]].forEach(([a, b], i) => tone(a, b, i === 3 ? 0.42 : 0.13, 0.09, 'sawtooth', i * 0.13)),
  rip: () => { noise(1400, 5200, 0.28, 0.6, 0.6); noise(4200, 2400, 0.12, 0.5, 1.4, 0.2); [0, 2, 4, 6].forEach((n, i) => tone(note(n), note(n), 0.16, 0.09, 'triangle', 0.22 + i * 0.05)); },
  print: () => { for (let i = 0; i < 9; i++) noise(2200, 1700, 0.03, 0.16, 5, i * 0.075); },
  done: () => [0, 2, 3, 5].forEach((n, i) => tone(note(n), note(n), 0.3, 0.12, 'triangle', i * 0.11)),
};
export function fx(name, arg) {
  if (prefs.fx && opened && open()) EFFECTS[name](arg);
}

/* False Memory: muffled at first, it opens up as your row of remembered words grows. */
async function startMusic() {
  if (music || !open()) return;
  music = { gain: ctx.createGain(), filter: ctx.createBiquadFilter() };
  const m = music;
  m.filter.type = 'lowpass';
  m.filter.frequency.value = 900;
  m.gain.gain.value = 0;
  m.filter.connect(m.gain).connect(ctx.destination);
  try {
    const r = await fetch('sound/false-memory-loop.flac');
    if (!r.ok) throw new Error('music');
    const buffer = await ctx.decodeAudioData(await r.arrayBuffer());
    if (music !== m) return;
    m.source = ctx.createBufferSource();
    m.source.buffer = buffer;
    m.source.loop = true;
    m.source.connect(m.filter);
    m.source.start();
    m.gain.gain.linearRampToValueAtTime(MUSIC, ctx.currentTime + 1.5);
  } catch { if (music === m) music = null; }
}
const MUSIC = 1.6;                                                   // the loop itself is mastered very quietly
function stopMusic() {
  const m = music;
  music = null;
  if (!m) return;
  m.gain.gain.setTargetAtTime(0, ctx.currentTime, 0.15);
  setTimeout(() => { m.source?.stop(); m.gain.disconnect(); }, 900);
}
export function mood(row) {
  if (music) music.filter.frequency.setTargetAtTime(900 * 2 ** (Math.min(row, 10) / 2.6), ctx.currentTime, 0.8);
}
const duck = v => { if (music) music.gain.gain.setTargetAtTime(v, ctx.currentTime, 0.12); };
voice.addEventListener('playing', () => duck(MUSIC * 0.35));
for (const e of ['ended', 'pause', 'error']) voice.addEventListener(e, () => duck(MUSIC));

export function speak(file) {
  voice.src = 'media/' + file;
  voice.play().catch(() => {});                                      // blocked until the first click: fine
}
export const hush = () => voice.pause();
export function setSound(s) {
  Object.assign(prefs, s);
  if (opened) prefs.music ? startMusic() : stopMusic();
}
// Browsers only allow sound after a click or a key.
for (const e of ['pointerdown', 'keydown']) addEventListener(e, () => {
  if (opened) return;
  opened = true;
  setSound({});
}, { capture: true });
