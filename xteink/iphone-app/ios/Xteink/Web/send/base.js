// What the pages inside the app share. The app itself answers at the same address.
export const $ = id => document.getElementById(id);
export const el = (tag, props = {}, ...inside) => { const e = Object.assign(document.createElement(tag), props); e.append(...inside); return e; };
export const press = (b, name, on) => { b.setAttribute("aria-" + name, on); return b; };
export const post = message => window.webkit?.messageHandlers?.app?.postMessage(message);
export function say(text) { const t = $("toast"); t.textContent = text; t.classList.add("on"); clearTimeout(say.timer); say.timer = setTimeout(() => t.classList.remove("on"), 3400); }
export async function ask(path, body, raw) {
  let r; try { r = await fetch(path, body === undefined ? {} : { method: "POST", headers: { "X-Xteink": "1" }, body: raw ? body : JSON.stringify(body) }); } catch { throw Error("The app does not answer. Go back and open this again."); }
  const a = r.headers.get("Content-Type")?.includes("json") ? await r.json() : {}; if (!r.ok) throw Error(a.why || "That did not work."); return a;
}
