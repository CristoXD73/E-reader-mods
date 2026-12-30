"""Library card in Book sites, with the simulator's own web server and a made-up Libby add-on. In WSL: python3 test_librarycard.py
It waits for the PC part (test_librarycard_pc.py), which sends a made-up ticket the way the app does."""
import importlib.util, os, shutil, subprocess, sys, time
HERE = "/mnt/c/Users/YOU/Xteink-Simulator/source"
spec = importlib.util.spec_from_file_location("t", HERE + "/test_1229b.py"); sys.argv = sys.argv[:1]; t = importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
log = lambda: subprocess.run(["python3", HERE + "/x4new", "log", "4000"], capture_output=True, text=True, errors="replace").stdout
def until(what, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if what(): return True
        time.sleep(.3)
    return False
t.sim("stop"); t.card(); C = t.CARD; P = C + "/.crosspoint/plugins/libby"; kept = os.path.exists(P)
os.makedirs(P, exist_ok=True); check = open("/mnt/c/Users/YOU/Xteink-Simulator/send-to-xteink/check_library.py", encoding="utf8").read()
open(P + "/plugin.js", "w").write(check.split('PLUGIN = """')[1].split('"""')[0]); open(P + "/manifest.json", "w").write('{"title":"Libby","mount":"files","description":"x","author":"x","version":"1"}')
open(C + "/.crosspoint/booksites-pc.txt", "w").write("https://example.com\tA website\n")
if os.path.exists(C + "/.crosspoint/booksites.txt"): os.remove(C + "/.crosspoint/booksites.txt")
print(t.sim("start")); time.sleep(4)
t.x4.Reader().ask("open", what="apps"); time.sleep(3); t.sim("tap", 186, 370, 120); time.sleep(3); t.picture("lib-1-sites")
t.sim("tap", 200, 235, 120); t.check("Library card opens", until(lambda: "Entering activity: CrossPointWebServer" in log(), 5))
t.sim("tap", 200, 200, 120); time.sleep(5); print([l for l in log().split("\n") if "WebServer" in l or "WEB]" in l or "WIFI" in l.upper()][-6:]); t.picture("lib-2-ready")
if until(lambda: "queued: libby/fulfill" in log(), 30): time.sleep(1.2); t.picture("lib-3-coming")
t.check("the job is done", until(lambda: "Plugin job" in log() and " done" in log(), 20)); time.sleep(3); t.picture("lib-4-there")
t.check("no ticket stays", not [n for n in os.listdir(C + "/Libby") if n.endswith(".acsm")] if os.path.isdir(C + "/Libby") else False)
t.sim("stop"); print("ALL GOOD" if not t.bad else f"WRONG: {t.bad}")