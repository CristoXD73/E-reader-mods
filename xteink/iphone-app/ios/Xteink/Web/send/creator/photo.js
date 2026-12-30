// Photos: crop, turn, and make them fit for e-paper (dots, four greys or bold).
const CROP = { shape: "wide", tone: "grey", zoom: 1, x: .5, y: .5, turn: 0, flip: false, invert: false, light: 0, contrast: 15 };
const SHAPES = { wide: 3 / 4, square: 1, tall: 4 / 3, round: 1 };

/** The cropped photo as the reader shows it: `w` pixels wide. x and y are the point of the photo in the middle. */
function develop(image, crop, w, fixed) {
  const o = { ...CROP, ...crop }, side = o.turn % 2, iw = side ? image.height : image.width, ih = side ? image.width : image.height;
  const ratio = fixed || (o.shape === "whole" ? Math.min(1.6, Math.max(.2, ih / iw)) : SHAPES[o.shape] || .75), h = Math.round(w * ratio);
  const cv = document.createElement("canvas"); cv.width = w; cv.height = h; const c = cv.getContext("2d", { willReadFrequently: true });
  const s = Math.max(w / iw, h / ih) * o.zoom, mx = Math.min(.5, w / s / iw / 2), my = Math.min(.5, h / s / ih / 2);
  const x = Math.min(1 - mx, Math.max(mx, o.x)), y = Math.min(1 - my, Math.max(my, o.y));  // the frame never leaves the photo
  c.fillStyle = "#fff"; c.fillRect(0, 0, w, h); c.save();
  c.translate(w / 2 + (.5 - x) * iw * s, h / 2 + (.5 - y) * ih * s); if (o.flip) c.scale(-1, 1); c.rotate(o.turn * Math.PI / 2 * (o.flip ? -1 : 1)); c.scale(s, s);
  c.drawImage(image, -image.width / 2, -image.height / 2); c.restore();
  const px = c.getImageData(0, 0, w, h), g = new Float32Array(w * h), k = 1 + o.contrast / 60;
  for (let i = 0; i < g.length; i++) { const v = px.data[i * 4] * .3 + px.data[i * 4 + 1] * .59 + px.data[i * 4 + 2] * .11; g[i] = ((o.invert ? 255 - v : v) - 128) * k + 128 + o.light * 1.3; }
  const steps = o.tone === "grey" ? 3 : 1;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const i = y * w + x, v = Math.round(Math.min(1, Math.max(0, g[i] / 255)) * steps) * 255 / steps;
    if (o.tone !== "bold") { const err = (g[i] - v) / 8; for (const [dx, dy] of [[1, 0], [2, 0], [-1, 1], [0, 1], [1, 1], [0, 2]]) if (x + dx >= 0 && x + dx < w && y + dy < h) g[i + dy * w + dx] += err; }
    const out = o.shape === "round" && !fixed && (x - w / 2) ** 2 + (y - h / 2) ** 2 > w * w / 4;
    px.data[i * 4] = px.data[i * 4 + 1] = px.data[i * 4 + 2] = out ? 255 : v; px.data[i * 4 + 3] = 255;
  }
  c.putImageData(px, 0, 0);
  return { canvas: cv, ratio: h / w, x, y, scale: s, iw, ih };
}
const loadImage = url => new Promise((yes, no) => { const i = new Image(); i.onload = () => yes(i); i.onerror = no; i.src = url; });

/** A smaller copy of the photo is kept, so it can be cropped again later. */
async function readPhoto(file) {
  const url = URL.createObjectURL(file);
  try {
    const i = await loadImage(url), k = Math.min(1, 900 / Math.max(i.width, i.height)), cv = document.createElement("canvas");
    cv.width = Math.max(1, Math.round(i.width * k)); cv.height = Math.max(1, Math.round(i.height * k)); const c = cv.getContext("2d"); c.fillStyle = "#fff"; c.fillRect(0, 0, cv.width, cv.height); c.drawImage(i, 0, 0, cv.width, cv.height);
    return cv.toDataURL("image/jpeg", .72);
  } finally { URL.revokeObjectURL(url); }
}

/** The crop screen. `fixed` is a set height for the width (page 5/3, drawing 1); done(result) gets { photo, ratio, source, crop }. */
async function cropper({ source, crop, w, fixed, name = "Photo", icon, done }) {
  const image = await loadImage(source), o = { ...CROP, ...(icon ? { contrast: 30 } : {}), ...crop }, el = document.createElement("div"); let now, fresh = !crop;
  const seg = (k, of) => `<div class="seg" data-k="${k}">${of.map(([v, n]) => `<button data-v="${v}" aria-pressed="${o[k] === v}">${n}</button>`).join("")}</div>`;
  const slide = (k, label, min, max, step) => `<label class="slide"><span>${label}</span><input type="range" data-r="${k}" min="${min}" max="${max}" step="${step}" value="${o[k]}"></label>`;
  el.className = "crop"; el.setAttribute("role", "dialog"); el.setAttribute("aria-label", name);
  el.innerHTML = `<div class="bar"><button class="pill" data-a="no">Cancel</button><div class="name">${name}</div><button class="pill on" data-a="yes">Use</button></div>
    <div class="cut"><canvas></canvas></div>
    <div class="tools"><p class="quiet">Drag the photo to move it</p>
      ${fixed && !icon ? "" : seg("shape", icon ? [["square", "Square"], ["round", "Round"]] : [["wide", "Wide"], ["square", "Square"], ["tall", "Tall"], ["round", "Round"], ["whole", "Whole"]])}
      ${seg("tone", [["grey", "Greys"], ["dots", "Dots"], ["bold", "Black and white"]])}
      ${slide("zoom", "Zoom", 1, 5, .01)}<button class="pill" data-a="more" aria-expanded="false">More options</button><div class="extra" hidden>${slide("light", "Light", -80, 80, 1)}${slide("contrast", "Contrast", -40, 120, 1)}
      <div class="chips"><button class="pill" data-a="turn">Turn</button><button class="pill" data-a="flip">Mirror</button><button class="pill" data-a="invert" aria-pressed="${o.invert}">Negative</button><button class="pill" data-a="reset">Start over</button></div></div></div>`;
  if (icon && !["square", "round"].includes(o.shape)) o.shape = "square";
  document.querySelector("#phone").append(el);
  const cv = el.querySelector("canvas"), c = cv.getContext("2d"), hold = icon ? undefined : fixed;
  const marks = () => { el.querySelectorAll(".seg").forEach(s => s.querySelectorAll("button").forEach(b => b.setAttribute("aria-pressed", b.dataset.v === o[s.dataset.k]))); el.querySelectorAll("[data-r]").forEach(r => r.value = o[r.dataset.r]); el.querySelector("[data-a=invert]").setAttribute("aria-pressed", o.invert); };
  const draw = () => { now = develop(image, o, w, hold); o.x = now.x; o.y = now.y; cv.width = now.canvas.width; cv.height = now.canvas.height; c.drawImage(now.canvas, 0, 0); };
  marks(); draw();
  let wait; const soon = () => { cancelAnimationFrame(wait); wait = requestAnimationFrame(draw); };
  const fingers = new Map(); let gap = 0;
  const apart = () => { const [a, b] = [...fingers.values()]; return Math.hypot(a.x - b.x, a.y - b.y); };
  cv.onpointerdown = e => { cv.setPointerCapture(e.pointerId); fingers.set(e.pointerId, { x: e.clientX, y: e.clientY }); if (fingers.size === 2) gap = apart(); };
  cv.onpointermove = e => {
    const f = fingers.get(e.pointerId); if (!f) return; const k = cv.width / cv.getBoundingClientRect().width / now.scale / fingers.size;
    o.x -= (e.clientX - f.x) * k / now.iw; o.y -= (e.clientY - f.y) * k / now.ih; f.x = e.clientX; f.y = e.clientY;
    if (fingers.size === 2) { const g = apart(); o.zoom = Math.min(5, Math.max(1, o.zoom * g / (gap || g))); gap = g; marks(); }
    soon();
  };
  cv.onpointerup = cv.onpointercancel = e => fingers.delete(e.pointerId);
  cv.addEventListener("wheel", e => { e.preventDefault(); o.zoom = Math.min(5, Math.max(1, o.zoom * Math.exp(-e.deltaY / 500))); marks(); soon(); }, { passive: false });
  el.querySelectorAll(".seg button").forEach(b => b.onclick = () => { o[b.parentElement.dataset.k] = b.dataset.v; marks(); draw(); });
  el.querySelectorAll("[data-r]").forEach(r => r.oninput = () => { o[r.dataset.r] = Number(r.value); soon(); });
  el.querySelectorAll("[data-a]").forEach(b => b.onclick = () => {
    const a = b.dataset.a;
    if (a === "no") return el.remove();
    if (a === "more") { const x = el.querySelector(".extra"); x.hidden = !x.hidden; b.textContent = x.hidden ? "More options" : "Fewer options"; b.setAttribute("aria-expanded", !x.hidden); return; }
    if (a === "yes") { draw(); el.remove(); return done({ photo: now.canvas.toDataURL("image/png"), ratio: now.ratio, source, crop: { ...o } }); }
    if (a === "turn") { const x = o.x; o.x = 1 - o.y; o.y = x; o.turn = (o.turn + 1) % 4; }
    if (a === "flip") { o.flip = !o.flip; o.x = 1 - o.x; }
    if (a === "invert") o.invert = !o.invert;
    if (a === "reset") Object.assign(o, CROP, { shape: icon ? "square" : CROP.shape });
    marks(); draw();
  });
}
