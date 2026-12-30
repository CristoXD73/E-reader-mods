"""The PC opens the screen that waits for a library book, a made-up book comes, and the PC leads back home. Start test_librarycard_pc.py 8080 on the PC at the same time."""
import importlib.util, os, subprocess, sys, time
HERE = "/mnt/c/Users/YOU/Xteink-Simulator/source"
spec = importlib.util.spec_from_file_location("t", HERE + "/test_1229b.py"); sys.argv = sys.argv[:1]; t = importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
log = lambda: subprocess.run(["python3", HERE + "/x4new", "log", "4000"], capture_output=True, text=True, errors="replace").stdout
def until(what, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if what(): return True
        time.sleep(.3)
    return False
t.sim("stop"); t.card(); C = t.CARD; P = C + "/.crosspoint/plugins/libby"; os.makedirs(P, exist_ok=True)
check = open("/mnt/c/Users/YOU/Xteink-Simulator/send-to-xteink/check_library.py", encoding="utf8").read()
open(P + "/plugin.js", "w").write(check.split('PLUGIN = """')[1].split('"""')[0]); open(P + "/manifest.json", "w").write('{"title":"Libby","mount":"files","description":"x","author":"x","version":"1"}')
t.sim("start"); time.sleep(4)
t.x4.Reader().ask("open", what="librarycard"); t.check("the PC opens the screen", until(lambda: "Entering activity: CrossPointWebServer" in log(), 5))
time.sleep(2); t.sim("tap", 200, 200, 120)  # the simulator knows no Wi-Fi yet
t.check("the book comes", until(lambda: "Plugin job" in log() and " done" in log(), 45)); time.sleep(3)
t.check("no ticket stays", not [n for n in os.listdir(C + "/Libby") if n.endswith(".acsm")])
t.x4.Reader().ask("open", what="home"); t.check("and back home", until(lambda: "Exiting activity: CrossPointWebServer" in log(), 8))
t.sim("stop"); print("ALL GOOD" if not t.bad else f"WRONG: {t.bad}")
