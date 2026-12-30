"""Tries the Sleep app in the second simulator, with a copy of the owner's covers and pictures. Runs in WSL after newsim.sh:
    python3 test_sleeppic.py     pictures go to source/test-pictures/sleep-*.png (private: real covers)
What it changes on the simulator's card is put back at the end."""
import importlib.util, json, os, shutil, subprocess, sys, time
HERE = "/mnt/c/Users/YOU/Xteink-Simulator/source"
spec = importlib.util.spec_from_file_location("t", HERE + "/test_1229b.py"); sys.argv = sys.argv[:1]; t = importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
REAL = "/mnt/c/Users/YOU/Xteink-Simulator/reader-backup/transplant-2026-12-30/card"
PAGES = "/mnt/c/Users/YOU/AppData/Local/Temp/claude/s/783766132620/scratchpad/pages/sleep"
SETTINGS = t.path("/.crosspoint/settings.json")
log = lambda: subprocess.run(["python3", HERE + "/x4new", "log", "6000"], capture_output=True, text=True, errors="replace").stdout


def until(what, seconds=20):
    end = time.time() + seconds
    while time.time() < end:
        if what(): return True
        time.sleep(.2)
    return False
def tap(x, y, wait=1.5): t.sim("tap", x, y, 120); time.sleep(wait)
def ask(job, /, **more):
    r = t.x4.Reader()
    try: return r.ask(job, **more)
    finally: r.close()
def shot(name): t.picture("sleep-" + name); return open(f"{t.OUT}/sleep-{name}.png", "rb").read()
def greys(name):  # what the panel shows, as planes
    r = t.x4.Reader(); parts = []; h = r.ask("screen", greys=True); r.link.answer(parts.append); r.close(); return h["screen"], b"".join(parts)


t.sim("stop"); was = open(SETTINGS).read() if os.path.exists(SETTINGS) else None; made = []
for name in ("wallpapers", "Covers", "screenshots", "sleep.bmp", ".crosspoint/covers"):
    to = t.path("/" + name)
    if os.path.exists(to): continue
    made.append(to); (shutil.copytree if os.path.isdir(f"{REAL}/{name}") else shutil.copy)(f"{REAL}/{name}", to)
if not os.path.exists(t.path("/Manga/Ajin")): os.makedirs(t.path("/Manga/Ajin")); shutil.copy(REAL + "/Manga/Ajin/cover.jpg", t.path("/Manga/Ajin/cover.jpg")); made.append(t.path("/Manga/Ajin"))
shutil.copytree(PAGES, t.path("/.crosspoint/apps"), dirs_exist_ok=True, ignore=shutil.ignore_patterns("*.png"))
old = open(t.path("/sleep.bmp"), "rb").read(); s = json.loads(was or "{}"); s.update(sleepScreen=0, quickResumeSleepScreen=1, frontlightOn=1); open(SETTINGS, "w").write(json.dumps(s))
try:
    print(t.sim("start")); time.sleep(4)
    ask("open", what="apps"); time.sleep(2.5); shot("1-apps")
    tap(294, 370, .5); t.check("the icon opens the app", until(lambda: "Entering activity: SleepPictures" in log(), 5))
    t.check("it finds pictures", until(lambda: "pictures found" in log())); time.sleep(1); shot("2a-early"); time.sleep(8); shot("2-all"); time.sleep(4); shot("2b-later")
    n = log().count("covers in greys"); print("grey drawings of the first page:", n); t.check("the page is not drawn over and over", 1 <= n <= 2, n)
    print([l for l in log().split("\n") if "SLEEPPIC" in l][-3:])
    tap(185, 121, 6); shot("3-covers"); tap(295, 121, 3); shot("4-manga"); tap(405, 121, 6); shot("5-pictures")
    tap(185, 121, 2); tap(100, 230, .4); t.check("a cover opens large", until(lambda: "Ready for the screen" in log())); time.sleep(4); shot("6-large"); tap(84, 762, 3); shot("6b-whole"); tap(84, 762, 3); t.check("Whole and Fill lead back to the same", shot("6c-fill") == open(f"{t.OUT}/sleep-6-large.png", "rb").read())
    tap(232, 762, 2); one = shot("7-try"); planes = greys("try")
    t.check("the light goes off while trying", "Trying, light off" in log())
    tap(240, 300, 2); shot("8-back"); t.check("and comes on again", "Back, light on" in log()); tap(390, 762, .5)
    t.check("the choice is kept", until(lambda: open(t.path("/sleep.bmp"), "rb").read() != old)); time.sleep(1.5); shot("9-kept")
    new = open(t.path("/sleep.bmp"), "rb").read(); before = t.path("/wallpapers/Sleep screen before.bmp")
    t.check("the old picture is still there, whole", os.path.exists(before) and open(before, "rb").read() == old); made.append(before)
    t.check("the new one is a screen of four greys", len(new) == 96070 and new[:2] == b"BM", len(new))
    time.sleep(1); now = json.load(open(SETTINGS)); t.check("the reader is set to show it", now["sleepScreen"] == 2 and now["quickResumeSleepScreen"] == 0, str({k: now[k] for k in ("sleepScreen", "quickResumeSleepScreen", "sleepScreenCoverFilter")}))
    t.check("it goes back to the pictures by itself", until(lambda: "Kept, back to the list" in log(), 3)); t.check("the screen says so", ask("status")["screen"] == "SleepPictures")
    after = log().split("Kept, back to the list")[-1]; t.check("the list is drawn once, in greys", after.count("covers in greys") == 1, after.count("covers in greys"))
    def again(name): ask("open", what="apps"); time.sleep(2); ask("open", what="sleeppic"); time.sleep(6); shot(name)
    again("10-list-again"); first = open(t.path("/sleep.bmp"), "rb").read()
    ask("sleep"); time.sleep(5); two = shot("11-asleep"); t.check("asleep it looks exactly as tried", one == two)
    t.sim("stop"); t.sim("start"); time.sleep(4); ask("open", what="sleeppic"); time.sleep(6); tap(370, 230, 3); shot("12-second"); tap(390, 762, 3); shot("13-second-kept")
    t.check("a second choice is kept too", open(t.path("/sleep.bmp"), "rb").read() != first); again("14-now-is-the-second")
    t.check("our own earlier choice leaves no copies behind", [n for n in os.listdir(t.path("/wallpapers")) if n.startswith("Sleep screen before")] == ["Sleep screen before.bmp"])
finally:
    t.sim("stop")
    for p in made: shutil.rmtree(p) if os.path.isdir(p) else os.path.exists(p) and os.remove(p)
    if was is not None: open(SETTINGS, "w").write(was)
errors = [l for l in log().split("\n") if "[ERR]" in l or "Assert" in l]; print("errors in the log:", errors[-6:] or "none")
print("ALL GOOD" if not t.bad else "WRONG: " + "; ".join(t.bad))
