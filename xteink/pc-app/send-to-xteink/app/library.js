const $ = id => document.getElementById(id), page = document.querySelector(".library");
const SAYS = { waiting: "Waiting for your Xteink. It must be near your Wi-Fi. If you are reading on it, the book comes when you stop.", sending: "Putting the file on your Xteink.", getting: "Your Xteink is getting the book from the library. This can take a few minutes.", done: "It is on your Xteink, in the folder Libby. Go back there and open it from your books." };
let timer;
async function ask(path, body) { const r = await fetch(path, body === undefined ? {} : { method: "POST", headers: { "X-Xteink": "1" }, body }); const s = await r.json().catch(() => ({})); if (!r.ok) throw Error(s.why || "The app on your PC does not answer."); return s; }
function paint(s) {
  $("book").hidden = s.step === "empty"; $("title").textContent = s.title; const says = s.step === "failed" ? s.why : SAYS[s.step] || ""; if ($("says").textContent !== says) $("says").textContent = says;
  const own = s.step === "sending" || s.step === "getting"; $("book").classList.toggle("busy", own || s.step === "waiting"); $("again").hidden = s.step !== "failed"; $("clear").hidden = own; $("clear").textContent = s.step === "waiting" ? "Cancel" : "Close"; $("choose").disabled = own;
  clearTimeout(timer); if (own || s.step === "waiting") timer = setTimeout(look, 2000);
}
async function look() { try { paint(await ask("/library")); } catch { timer = setTimeout(look, 4000); } }
async function act(path, body = "{}") { $("bad").hidden = true; try { paint(await ask(path, body)); } catch (e) { $("bad").textContent = e.message; $("bad").hidden = false; } }
const give = f => { if (f) act("/libraryfile", f); };
$("choose").onclick = () => $("file").click(); $("file").onchange = () => { give($("file").files[0]); $("file").value = ""; };
$("again").onclick = () => act("/libraryagain"); $("clear").onclick = () => act("/libraryclear");
addEventListener("dragover", e => { e.preventDefault(); page.classList.add("over"); }); addEventListener("dragleave", e => { if (!e.relatedTarget) page.classList.remove("over"); });
addEventListener("drop", e => { e.preventDefault(); page.classList.remove("over"); give(e.dataTransfer.files[0]); });
// The library card: only on this PC, the phone does not get it.
function paintCard(c) { $("card").hidden = false; $("put").hidden = c.saved; $("have").hidden = !c.saved; $("which").textContent = c.saved ? "Card ending in " + c.end : ""; $("copypin").hidden = !c.pin; }
async function cardDo(path, body, after) { try { const s = await ask(path, JSON.stringify(body)); $("cardsays").textContent = await after(s); } catch (e) { $("cardsays").textContent = e.message; } }
$("put").onsubmit = e => { e.preventDefault(); cardDo("/cardsave", { number: $("number").value, pin: $("pin").value }, s => { $("put").reset(); paintCard(s); return "Saved."; }); };
const copy = what => cardDo("/cardgive", { what }, async s => { await navigator.clipboard.writeText(s.text); return what === "pin" ? "PIN copied. Paste it in Libby with Ctrl V." : "Number copied. Paste it in Libby with Ctrl V."; });
$("copynumber").onclick = () => copy("number"); $("copypin").onclick = () => copy("pin"); $("forget").onclick = () => cardDo("/cardforget", {}, s => { paintCard(s); return "Removed."; });
ask("/card").then(paintCard).catch(() => {});
addEventListener("visibilitychange", () => { if (!document.hidden) look(); }); look();