"""A made-up manga website in the simulator: covers, a manga's chapters, back. In WSL: python3 test_mangasite.py"""
import http.server, importlib.util, io, os, subprocess, sys, threading, time
HERE = "/mnt/c/Users/YOU/Xteink-Simulator/source"
spec = importlib.util.spec_from_file_location("t", HERE + "/test_1229b.py"); sys.argv = sys.argv[:1]; t = importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
class Site(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        kind = "text/html"
        if self.path.startswith("/cover"):
            data = open(HERE + "/test-cover.jpg", "rb").read(); kind = "image/jpeg"
        elif self.path.startswith("/manga/"): data = ("<title>Made-up Manga</title><h1>Made-up Manga</h1><ul>" + "".join(f'<li><a href="{self.path}/chapter-{i}">Chapter {i}</a></li>' for i in range(1, 9)) + "</ul>").encode()
        else: data = ("<title>Site</title>" + "".join(f'<div class="item"><a href="/manga/made-up-{i}"><img src="/cover{i}.jpg" alt="Made-up {i}"></a><h3><a href="/manga/made-up-{i}">Made-up {i}</a></h3></div>' for i in range(9))).encode()
        self.send_response(200); self.send_header("Content-Type", kind); self.send_header("Content-Length", str(len(data))); self.end_headers(); self.wfile.write(data)
server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site); threading.Thread(target=server.serve_forever, daemon=True).start()
log = lambda: subprocess.run(["python3", HERE + "/x4new", "log", "4000"], capture_output=True, text=True, errors="replace").stdout.split("\n")
n = lambda w: sum(w in l for l in log())
def tap(x, y, word, name, more=1.0):
    was = n(word); t.sim("tap", x, y, 120); end = time.time() + 8
    while n(word) == was and time.time() < end: time.sleep(.3)
    t.check(name, n(word) > was); time.sleep(more)
t.sim("stop"); t.card(); C = t.CARD; os.makedirs(C + "/Manga/.data", exist_ok=True)
open(C + "/Manga/.data/sites-pc.txt", "w").write(f"http://127.0.0.1:{server.server_port}/\tMade-up site\n")
if os.path.exists(C + "/Manga/.data/sites.txt"): os.remove(C + "/Manga/.data/sites.txt")
t.sim("start"); time.sleep(3); t.x4.Reader().ask("open", what="manga"); time.sleep(3)
t.sim("tap", 184, 126, 120); time.sleep(2); t.picture("manga-1-tab")
print([l for l in log() if "SCREEN:" in l][-1][:200])
for y in (200, 235, 290):
    if not n("activity: MangaSite"): t.sim("tap", 200, y, 120); time.sleep(2.5)
if n("activity: WifiSelection"): t.sim("tap", 200, 200, 120)
time.sleep(6); t.check("the website opens", n("9 manga") > 0); t.picture("manga-2-site")
tap(90, 230, "activity: MangaSeries", "a manga opens", 3); t.check("with its chapters", n("8 chapters") > 0)
t.sim("stop"); print("ALL GOOD" if not t.bad else f"WRONG: {t.bad}")
