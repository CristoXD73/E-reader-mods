// The old television: swirling paint behind everything, and the glass in front of it.
const MOODS = {                                                       // three paints each
  home: ['#e0344a', '#1c7fd6', '#26324a'], m: ['#1d78e0', '#0d4fa8', '#142a4d'], f: ['#e2374c', '#a5183a', '#3d1530'], n: ['#22a765', '#0c6f52', '#0f3338'],
  x: ['#8a49e0', '#5a2bb0', '#251a4a'], words: ['#14949c', '#1b5f9e', '#152c44'], settings: ['#e07a1b', '#b03a55', '#33204a'], done: ['#f0a81c', '#e0344a', '#3d1f4a'],
};
const FRAG = `precision mediump float; uniform vec2 size; uniform float t, heat; uniform vec3 a, b, c;
void main() {
  vec2 p = (gl_FragCoord.xy - .5 * size) / min(size.x, size.y) * 2.;
  float far = length(p), turn = atan(p.y, p.x) + (1.6 + heat * .6) * exp(-far * .55) + t * .06 - far * .5;
  p = vec2(cos(turn), sin(turn)) * far * 2.7;
  for (int i = 0; i < 5; i++) { float k = float(i); p += .55 * sin(p.yx * (1.15 + k * .22) + vec2(t * .23 + k * 2.1, -t * .19 + k * 1.3)); }
  float v = .5 + .5 * sin(p.x * 1.25 + p.y * .8), w = .5 + .5 * sin(p.y * 1.4 - p.x * .5 + 1.7);
  vec3 col = mix(c, b, smoothstep(.22, .34, v)); col = mix(col, a, smoothstep(.58, .68, v * .65 + w * .45));
  col += .10 * smoothstep(.04, .0, abs(v * .65 + w * .45 - .60)); col *= .92 + .12 * w;
  gl_FragColor = vec4(col * .82, 1.);
}`;
const rgb = h => [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16) / 255);
const calm = matchMedia('(prefers-reduced-motion: reduce)');
let gl, at, now = MOODS.home.map(rgb), goal = now, heat = 0, wantHeat = 0, t = 20, last = 0, canvas;

function build() {
  canvas = document.createElement('canvas');
  canvas.id = 'paint';
  canvas.setAttribute('aria-hidden', 'true');
  document.body.prepend(canvas);
  gl = canvas.getContext('webgl', { antialias: false, powerPreference: 'low-power' });
  if (!gl) return;                                                    // the plain colour behind it stays
  const part = (type, src) => { const s = gl.createShader(type); gl.shaderSource(s, src); gl.compileShader(s); return s; }, p = gl.createProgram();
  gl.attachShader(p, part(gl.VERTEX_SHADER, 'attribute vec2 q; void main() { gl_Position = vec4(q, 0., 1.); }'));
  gl.attachShader(p, part(gl.FRAGMENT_SHADER, FRAG));
  gl.linkProgram(p);
  if (!gl.getProgramParameter(p, gl.LINK_STATUS)) { gl = null; return; }
  gl.useProgram(p);
  gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
  gl.enableVertexAttribArray(0);
  gl.bindAttribLocation(p, 0, 'q');
  gl.vertexAttribPointer(gl.getAttribLocation(p, 'q'), 2, gl.FLOAT, false, 0, 0);
  at = Object.fromEntries(['size', 't', 'heat', 'a', 'b', 'c'].map(n => [n, gl.getUniformLocation(p, n)]));
}
function draw() {
  gl.viewport(0, 0, canvas.width, canvas.height);
  gl.uniform2f(at.size, canvas.width, canvas.height);
  gl.uniform1f(at.t, t);
  gl.uniform1f(at.heat, heat);
  ['a', 'b', 'c'].forEach((n, i) => gl.uniform3fv(at[n], now[i]));
  gl.drawArrays(gl.TRIANGLES, 0, 3);
}
function resize() {
  canvas.width = Math.max(60, Math.round(innerWidth / 4));            // big soft pixels, and cheap
  canvas.height = Math.max(60, Math.round(innerHeight / 4));
  if (gl) draw();
}
function tick(ms) {
  requestAnimationFrame(tick);
  if (ms - last < 32) return;                                         // 30 pictures a second are plenty
  const dt = Math.min(.1, (ms - last) / 1000);
  last = ms;
  heat += (wantHeat - heat) * .04;
  t += dt * (1 + heat * 1.6);
  now = now.map((c, i) => c.map((v, k) => v + (goal[i][k] - v) * .07));
  draw();
}
export const Crt = {
  start() {
    build();
    resize();
    addEventListener('resize', resize);
    document.body.insertAdjacentHTML('beforeend', `<div id="glass" aria-hidden="true"><i class="lines"></i><i class="beam"></i><i class="shine"></i><i class="on"></i>
      <svg viewBox="0 0 100 100" preserveAspectRatio="none"><path fill-rule="evenodd" d="M-1-1H101V101H-1zM1.6 3.2Q50-1.4 98.4 3.2 101 50 98.4 96.8 50 101.4 1.6 96.8-1 50 1.6 3.2z"/></svg></div>`);
    setTimeout(() => document.querySelector('#glass .on')?.remove(), 700);
    if (gl && !calm.matches) requestAnimationFrame(tick);
  },
  mood(name, row = 0) {
    goal = (MOODS[name] || MOODS.home).map(rgb);
    wantHeat = Math.min(row, 10) / 10;
    if (gl && calm.matches) { now = goal; draw(); }
  },
  show(on) { document.documentElement.classList.toggle('crt', on); },
};
