#!/usr/bin/python3
"""Game drop page: http://localhost:8765 on this Mac. Games dropped there go into work/gba/games/ and,
over the dev link (bin/kobo), into the GBA folder on the Kobo. Only this Mac can open it (127.0.0.1)."""
import html, json, os, re, subprocess, sys, threading, urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
KOBO = os.path.join(ROOT, "bin", "kobo")
HERE = os.path.join(ROOT, "work", "gba", "games")
THERE = "/mnt/onboard/GBA"
OK_EXT = (".gba", ".gb", ".gbc", ".sav")
lock = threading.Lock()   # one transfer at a time over the cable
os.makedirs(HERE, exist_ok=True)

def kobo(*a, timeout=300):
    with lock:
        r = subprocess.run([KOBO, *a], capture_output=True, text=True, timeout=timeout)
    return r.returncode, (r.stdout + r.stderr).strip()

def clean(name):
    name = os.path.basename(name.replace("\\", "/")).strip()
    name = re.sub(r'[\x00-\x1f/:*?"<>|]', "_", name)
    return name if name and not name.startswith(".") and name.lower().endswith(OK_EXT) else None

def disk():   # the Kobo plugged in as a USB disk ("Connect"): the link is away, copy onto the disk itself
    import glob
    v = [d for d in glob.glob("/Volumes/KOBOeReader*") if os.path.isfile(d + "/.kobo/version")]
    if v: os.makedirs(v[0] + "/GBA", exist_ok=True); return v[0] + "/GBA"

def put(path, name):
    d = disk()
    if d:
        import shutil; shutil.copyfile(path, os.path.join(d, name + ".part")); os.replace(os.path.join(d, name + ".part"), os.path.join(d, name)); os.sync(); return 0
    kobo("sh", f"mkdir -p {THERE}", timeout=30)
    return kobo("push", path, f"{THERE}/{name}")[0]

def on_kobo():
    d = disk()
    if d: return [(f, os.path.getsize(os.path.join(d, f))) for f in os.listdir(d) if not f.startswith(".") and os.path.isfile(os.path.join(d, f))]
    c, out = kobo("sh", f"mkdir -p {THERE}; cd {THERE} && for f in *; do [ -f \"$f\" ] && echo \"$(wc -c < \"$f\") $f\"; done", timeout=30)
    if c: return None
    games = []
    for line in out.splitlines():
        n, _, f = line.partition(" ")
        if n.isdigit() and f: games.append((f, int(n)))
    return games

PAGE = """<!doctype html><html><head><meta charset="utf-8"><title>Kobo games</title><style>
body{font:16px -apple-system,system-ui,sans-serif;max-width:640px;margin:40px auto;padding:0 20px;color:#1d1d1f;background:#fafafa}
h1{font-size:24px;margin:0 0 4px}p.sub{color:#6e6e73;margin:0 0 24px}
#drop{border:2px dashed #b0b0b8;border-radius:14px;padding:44px 20px;text-align:center;background:#fff;cursor:pointer;transition:.15s}
#drop.on{border-color:#0071e3;background:#eef5ff}#drop b{display:block;font-size:18px;margin-bottom:6px}
#drop span{color:#6e6e73;font-size:14px}ul{list-style:none;padding:0;margin:24px 0 0}
li{display:flex;justify-content:space-between;padding:10px 14px;background:#fff;border-radius:10px;margin-bottom:6px;font-size:15px}
li small{color:#6e6e73}li.err{color:#c00}li.busy small{color:#0071e3}h2{font-size:15px;color:#6e6e73;font-weight:600;margin:28px 0 8px}
#state{font-size:14px;color:#6e6e73}</style></head><body>
<h1>Games for the Kobo</h1><p class="sub">Drop your .gba files here: they go straight onto the Kobo over its cable.</p>
<div id="drop"><b>Drop games here</b><span>or click to pick files (.gba, .gb, .gbc, saves .sav)</span>
<input id="pick" type="file" multiple accept=".gba,.gb,.gbc,.sav" hidden></div>
<ul id="up"></ul><h2>On the Kobo <span id="state"></span></h2><ul id="list"></ul>
<script>
const drop=document.getElementById('drop'),pick=document.getElementById('pick'),up=document.getElementById('up');
drop.onclick=()=>pick.click();pick.onchange=()=>send([...pick.files]);
drop.ondragover=e=>{e.preventDefault();drop.classList.add('on')};drop.ondragleave=()=>drop.classList.remove('on');
drop.ondrop=e=>{e.preventDefault();drop.classList.remove('on');send([...e.dataTransfer.files])};
function mb(n){return (n/1048576).toFixed(1)+' MB'}
async function send(files){for(const f of files){const li=document.createElement('li');li.className='busy';
 li.innerHTML='<span></span><small>copying…</small>';li.firstChild.textContent=f.name;up.prepend(li);
 try{const r=await fetch('/upload?name='+encodeURIComponent(f.name),{method:'POST',body:f});const t=await r.text();
  li.className=r.ok?'':'err';li.lastChild.textContent=t;}catch(e){li.className='err';li.lastChild.textContent='failed: '+e}}
 load();}
async function load(){const s=document.getElementById('state'),l=document.getElementById('list');s.textContent='(looking…)';
 const r=await fetch('/list');const d=await r.json();l.innerHTML='';
 if(d.games===null){s.textContent='(Kobo not on the cable: games wait on the Mac and go over next time)';return}
 s.textContent='('+d.games.length+')';for(const [n,z] of d.games){const li=document.createElement('li');
 li.innerHTML='<span></span><small></small>';li.firstChild.textContent=n;li.lastChild.textContent=mb(z);l.append(li)}}
load();
</script></body></html>"""

class H(BaseHTTPRequestHandler):
    def reply(self, code, body, kind="text/plain; charset=utf-8"):
        b = body.encode(); self.send_response(code); self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        if self.path == "/": return self.reply(200, PAGE, "text/html; charset=utf-8")
        if self.path == "/list":
            games = on_kobo()
            if games is not None:   # games dropped while the Kobo was away go over now
                have = {g for g, _ in games}
                for f in sorted(os.listdir(HERE)):
                    if clean(f) and f not in have and put(os.path.join(HERE, f), f) == 0: games.append((f, os.path.getsize(os.path.join(HERE, f))))
            return self.reply(200, json.dumps({"games": None if games is None else sorted(games)}), "application/json")
        self.reply(404, "not here")
    def do_POST(self):
        u = urllib.parse.urlparse(self.path)
        if u.path != "/upload": return self.reply(404, "not here")
        name = clean(urllib.parse.parse_qs(u.query).get("name", [""])[0])
        if not name: return self.reply(400, "only .gba, .gb, .gbc and .sav files")
        n = int(self.headers.get("Content-Length", 0))
        if n <= 0 or n > 64 << 20: return self.reply(400, "empty or too big")
        path = os.path.join(HERE, name); tmp = path + ".part"
        with open(tmp, "wb") as f:
            left = n
            while left:
                b = self.rfile.read(min(left, 1 << 20))
                if not b: break
                f.write(b); left -= len(b)
        if left: os.remove(tmp); return self.reply(400, "upload cut off")
        os.replace(tmp, path)
        if put(path, name): return self.reply(200, "saved on the Mac; goes to the Kobo when it is on the cable")
        self.reply(200, f"on the Kobo ({n / 1048576:.1f} MB)")
    def log_message(self, *a): pass

if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8765
    print(f"Game drop page: http://localhost:{port}", flush=True)
    ThreadingHTTPServer(("127.0.0.1", port), H).serve_forever()
