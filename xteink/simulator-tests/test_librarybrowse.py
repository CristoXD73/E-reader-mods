"""Looking through the library in Book sites, in the simulator, with the real public catalogue. In WSL: python3 test_librarybrowse.py https://NAME.overdrive.com"""
import importlib.util, os, subprocess, sys, time
HERE = "/mnt/c/Users/YOU/Xteink-Simulator/source"; site = sys.argv[1]; stay = "stay" in sys.argv
spec = importlib.util.spec_from_file_location("t", HERE + "/test_1229b.py"); sys.argv = sys.argv[:1]; t = importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
log = lambda: subprocess.run(["python3", HERE + "/x4new", "log", "4000"], capture_output=True, text=True, errors="replace").stdout
def until(what, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if what(): return True
        time.sleep(.3)
    return False
loads = lambda: [l for l in log().split("\n") if "[LIBRARY]" in l]
t.sim("stop"); t.card(); C = t.CARD
open(C + "/.crosspoint/library.txt", "w").write(site + "\n"); open(C + "/.crosspoint/booksites-pc.txt", "w").write("https://example.com\tA website\n")
if os.path.exists(C + "/.crosspoint/booksites.txt"): os.remove(C + "/.crosspoint/booksites.txt")
t.sim("start"); time.sleep(3)
t.x4.Reader().ask("open", what="apps"); time.sleep(2); t.sim("tap", 186, 370, 120); time.sleep(2); t.sim("tap", 200, 235, 120)
if until(lambda: "Entering activity: WifiSelection" in log(), 3): time.sleep(2); t.sim("tap", 200, 200, 120)
t.check("the first list comes", until(lambda: any(" 0 books" not in l and "books" in l for l in loads()), 20)); print(loads()); time.sleep(7); t.picture("lib-5-list")
t.sim("tap", 90, 230, 120); t.check("a book opens", until(lambda: "Entering activity: LibraryBook" in log(), 4)); time.sleep(1.5); t.picture("lib-6-book")
t.sim("tap", 35, 62, 120); time.sleep(2); before = len(loads()); t.sim("tap", 400, 775, 120); time.sleep(1.5); t.picture("lib-7-lists")
t.sim("tap", 200, 512, 120); t.check("another list comes", until(lambda: len(loads()) > before, 15)); time.sleep(7); t.picture("lib-8-popular")
t.sim("tap", 90, 230, 120); time.sleep(2.5); t.picture("lib-8-lent"); t.sim("tap", 35, 62, 120); time.sleep(2)
t.sim("tap", 80, 775, 120); t.check("the search asks for words", until(lambda: "Entering activity: Keyboard" in log(), 4)); time.sleep(1.5); t.picture("lib-9-search"); before = len(loads())
for x, y in ((401, 570), (170, 570), (78, 570), (124, 570), (424, 632), (424, 632), (418, 756)): t.sim("tap", x, y, 120); time.sleep(.5)
t.check("the search finds books", until(lambda: len(loads()) > before and " 0 books" not in loads()[-1], 15)); print(loads()[-1]); time.sleep(7); t.picture("lib-10-found")
t.sim("tap", 240, 230, 120); time.sleep(2); t.picture("lib-11-lent")
print("\n".join(l for l in log().split("\n") if "ERR" in l)[-900:])
if not stay: t.sim("stop")
print("ALL GOOD" if not t.bad else f"WRONG: {t.bad}")
