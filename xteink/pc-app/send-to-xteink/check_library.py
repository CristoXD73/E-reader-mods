"""Tests for Library card with a pretend reader: its own pages (test-reader), a made-up add-on and a made-up ticket. check_library.py
With "stay" it leaves the app on port 8799 with the pretend reader, to look at."""
import http.server, json, pathlib, subprocess, sys, tempfile, threading, time, urllib.parse
import library
from fit import CannotFit
bad = 0; here = pathlib.Path(__file__).parent / "test-reader"
TICKET = b'<?xml version="1.0"?><fulfillmentToken xmlns="http://ns.adobe.com/adept"><resourceItemInfo><metadata><dc:title xmlns:dc="http://purl.org/dc/elements/1.1/">A Made-up  Book</dc:title></metadata></resourceItemInfo></fulfillmentToken>'
PLUGIN = """CrossPoint.registerPlugin((c, api) => { api.registerAction('fulfill', async a => { const r = await fetch('/download?path=' + encodeURIComponent(a.path)); const t = await r.text(); await new Promise(d => setTimeout(d, 1500)); if (t.includes('USED')) throw new Error('E_LIC_ALREADY_FULFILLED_BY_ANOTHER_USER'); await fetch('/delete', { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded' }, body: 'path=' + encodeURIComponent(a.path) }); return { title: 'A Made-up Book', dest: '/Libby/A Made-up Book.epub', bytes: 9 }; }); });"""
card, jobs, addon = {}, {}, [True]


class Reader(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def out(self, body, kind="application/json", code=200): body = body if isinstance(body, bytes) else body.encode(); self.send_response(code); self.send_header("Content-Type", kind); self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)
    def do_GET(self):
        path, _, q = self.path.partition("?"); q = dict(urllib.parse.parse_qsl(q))
        if path == "/api/plugins": return self.out(json.dumps([{"name": "libby", "dir": "/x", "title": "Libby", "mount": "files", "hasPluginJs": True}] if addon[0] else []))
        if path == "/plugins-run": return self.out((here / "RunnerPage.html").read_bytes(), "text/html")
        if path == "/js/plugin-host.js": return self.out((here / "plugin-host.js").read_bytes(), "text/javascript")
        if path == "/plugin": return self.out(PLUGIN, "text/javascript")
        if path == "/download" and q["path"] in card: return self.out(card[q["path"]], "text/plain")
        if path == "/api/plugin-jobs/claim":
            j = next((j for j in jobs.values() if j["state"] == "pending"), None)
            if not j: return self.out('{"id":0}')
            j["state"] = "running"; return self.out(json.dumps({"id": j["id"], "claim": 1, "action": j["action"], "args": j["args"]}))
        if path == "/api/plugin-jobs/status": j = jobs[int(q["id"])]; return self.out(json.dumps({"id": j["id"], "state": j["state"], "result": j.get("result")}))
        self.out("", code=404)
    def do_POST(self):
        path, _, q = self.path.partition("?"); q = dict(urllib.parse.parse_qsl(q)); body = self.rfile.read(int(self.headers["Content-Length"]))
        if path == "/mkdir": return self.out("Folder already exists", "text/plain", 400)
        if path == "/upload": head, _, rest = body.partition(b"\r\n\r\n"); name = head.split(b'filename="')[1].split(b'"')[0].decode(); card[q["path"] + "/" + name] = rest.rsplit(b"\r\n--", 1)[0]; return self.out("ok", "text/plain")
        if path == "/delete": card.pop(dict(urllib.parse.parse_qsl(body.decode()))["path"], None); return self.out("ok", "text/plain")
        a = json.loads(body)
        if path == "/api/plugin-jobs": jobs[len(jobs) + 1] = {"id": len(jobs) + 1, "state": "pending", **a}; return self.out(json.dumps({"id": len(jobs)}))
        if path == "/api/plugin-jobs/complete": jobs[a["id"]].update(state="done" if a["ok"] else "error", result=a["result"]); return self.out("{}")
        self.out("", code=404)


def say(what, ok, more=""):
    global bad; bad += not ok; print("PASS" if ok else "FAIL", what, more, flush=True)
def refused(does):
    try: does()
    except CannotFit: return True
    return False
def until(*steps, most=40):
    end = time.time() + most
    while time.time() < end and library.state()["step"] not in steps: time.sleep(.1)
    return library.state()
def leftovers(): return len(list(pathlib.Path(tempfile.gettempdir()).glob("xteink-library-*")))


library.base = "http://127.0.0.1:8798"
def reader(): r = http.server.ThreadingHTTPServer(("127.0.0.1", 8798), Reader); threading.Thread(target=r.serve_forever, daemon=True).start(); return r
if "stay" in sys.argv:
    reader(); sys.argv = ["drop.py", "8799", "demo"]; exec(compile((pathlib.Path(__file__).parent / "drop.py").read_text(encoding="utf-8"), str(pathlib.Path(__file__).parent / "drop.py"), "exec"), {"__name__": "__main__", "__file__": str(pathlib.Path(__file__).parent / "drop.py")}); sys.exit()
before = leftovers()
say("the title is read", library.read(TICKET) == "A Made-up Book"); say("other files are refused", all(refused(lambda r=r: library.read(r)) for r in (b"", b"junk", b"<html/>", b"<!DOCTYPE x>" + TICKET, TICKET + b" " * 200_000)))
library.take(TICKET); time.sleep(3); say("it waits for the reader", library.state()["step"] == "waiting"); library.clear(); say("and can be cancelled", library.state()["step"] == "empty")
library.take(TICKET); time.sleep(1); reader(); s = until("done", "failed"); say("the book comes as soon as File Transfer is open", s["step"] == "done" and s["title"] == "A Made-up Book", str(s)); say("the ticket is gone from the card and from here", not card and not library.ticket["raw"] and len(jobs) == 1)
library.take(TICKET.replace(b"Made-up", b"USED")); s = until("done", "failed"); time.sleep(1.5); say("a used ticket is told apart, and does not stay on the card", s["step"] == "failed" and "already used" in s["why"] and not card, s["why"])
addon[0] = False; library.again(); s = until("done", "failed"); say("a missing add-on is told", "add-on is missing" in s["why"], s["why"]); time.sleep(2)
say("no hidden browser and no folder stays behind", leftovers() <= before and "xteink-library-" not in subprocess.run(["powershell", "-NoProfile", "-Command", "Get-CimInstance Win32_Process -Filter \"Name='msedge.exe'\" | % CommandLine"], capture_output=True, text=True).stdout)
# By itself: a file in a folder, a reader that sleeps, one that is being read on.
addon[0] = True; library.clear(); drop = pathlib.Path(tempfile.mkdtemp()); calls = []; answers = ["reading", "slept"]; real = library.there; opened = [False]
def pretend(ring): calls.append(ring); a = answers.pop(0) if len(answers) > 1 else answers[0]; opened[0] = opened[0] or a == "slept"; return a
library.helper = pretend; library.there = lambda: real() if opened[0] else None
threading.Thread(target=library.watch, args=(drop, drop / "seen.json"), daemon=True).start(); n = len(jobs)
(drop / "note.acsm").write_bytes(b"junk"); (drop / "Book.acsm").write_bytes(TICKET.replace(b"Made-up", b"Third")); time.sleep(6); say("somebody is reading: it waits", library.state()["step"] == "waiting" and not opened[0])
s = until("done", "failed", most=45); say("then the book goes by itself", s["step"] == "done" and len(jobs) == n + 1, str(s)); time.sleep(6); say("each file only once, and it stays in Downloads", len(jobs) == n + 1 and (drop / "Book.acsm").exists() and len(json.loads((drop / "seen.json").read_text())) == 1); say("the call is rare", calls.count(True) == 1, str(calls))
print("ALL GOOD" if not bad else f"{bad} WRONG"); sys.exit(bad)