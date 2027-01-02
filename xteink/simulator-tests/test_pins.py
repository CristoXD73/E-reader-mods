"""Tries the Pinterest app in the second simulator with real public feeds. Runs in WSL after newsim.sh:
    python3 test_pins.py light|dark     pictures go to source/test-pictures/pins-*.png. What it changes on the simulator's card is put back."""
import importlib.util, json, os, shutil, subprocess, sys, time
HERE = "/mnt/c/Users/YOU/Xteink-Simulator/source"
spec = importlib.util.spec_from_file_location("t", HERE + "/test_1229b.py"); ARGS, sys.argv = sys.argv[1:], sys.argv[:1]; t = importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
LOOK = (ARGS or ["light"])[0]; SETTINGS, LIST = t.path("/.crosspoint/settings.json"), t.path("/.crosspoint/pinterest.txt")
log = lambda: subprocess.run(["python3", HERE + "/x4new", "log", "6000"], capture_output=True, text=True, errors="replace").stdout
screen = lambda: ([l for l in log().split("\n") if "SCREEN:" in l] or [""])[-1]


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
def shot(name):
    last = None
    for _ in range(12):
        t.sim("screenshot", "--device", f"{t.OUT}/pins-{LOOK}-{name}.png"); now = open(f"{t.OUT}/pins-{LOOK}-{name}.png", "rb").read()
        if now == last: break
        last = now; time.sleep(1)
    return now
def row(i): return 155 + 77 * i


t.sim("stop"); saved = {p: open(p, "rb").read() if os.path.exists(p) else None for p in (SETTINGS, LIST, t.path("/sleep.bmp"))}
apps, own = t.path("/.crosspoint/apps"), t.path("/wallpapers"); walls = set(os.listdir(own)) if os.path.isdir(own) else None
shutil.copytree(apps, "/tmp/apps-before", dirs_exist_ok=True) if os.path.isdir(apps) else None
shutil.copytree("/mnt/c/Users/YOU/Xteink-Simulator/find-my-art/pins-pages", apps, dirs_exist_ok=True, ignore=shutil.ignore_patterns("*.png"))
shutil.rmtree(t.path("/.crosspoint/pins"), ignore_errors=True)
s = json.loads(saved[SETTINGS] or b"{}"); s.update(sleepScreen=0, quickResumeSleepScreen=1, screenInverted=int(LOOK == "dark")); open(SETTINGS, "w").write(json.dumps(s))
open(LIST, "w").write("https://www.pinterest.com/nasa/feed.rss\tNASA\npinterest/official-news\nthisuserdoesnotexist99887\n")
try:
    print(t.sim("start")); time.sleep(4); ask("open", what="apps"); time.sleep(2.5); shot("1-apps")
    tap(402, 370, .5); t.check("the icon opens the app", until(lambda: "Entering activity: PinBoards" in log(), 5)); time.sleep(1); shot("2-boards"); print(screen())
    t.check("the boards are listed", all(w in screen() for w in ("NASA", "Official news", "Add a board")), screen())
    tap(200, row(0), .5); t.check("pins come", until(lambda: " pins" in log() and "covers in greys" in log(), 40)); time.sleep(3); shot("3-grid"); n = log().count("covers in greys"); print("grey drawings:", n)
    t.sim("tap", 420, 770, 120); time.sleep(6); shot("4-page2"); t.sim("tap", 60, 770, 120); time.sleep(3)
    tap(100, 220, .3); t.check("a pin opens large", until(lambda: "Ready for the screen" in log(), 25)); time.sleep(3); whole = shot("5-large")
    tap(240, 300, 3); shot("6-no-buttons"); tap(240, 300, 3); t.check("a tap hides and shows the buttons", shot("7-again") == whole)
    tap(76, 762, 4); shot("8-fill"); tap(76, 762, 4)
    before = open(t.path("/sleep.bmp"), "rb").read() if os.path.exists(t.path("/sleep.bmp")) else b""
    tap(200, 762, .5); t.check("Save keeps the picture", until(lambda: "Saved /wallpapers/" in log(), 15)); time.sleep(2); shot("9-saved")
    new = [f for f in os.listdir(own) if f not in (walls or ())]; t.check("it is a whole JPEG in wallpapers", len(new) == 1 and open(f"{own}/{new[0]}", "rb").read()[:2] == b"\xff\xd8" and open(f"{own}/{new[0]}", "rb").read().rstrip(b"\0")[-2:] == b"\xff\xd9", new)
    tap(390, 762, .5); t.check("it becomes the sleep picture", until(lambda: "The sleep screen is this pin now" in log(), 15)); time.sleep(2); shot("10-sleep")
    got = open(t.path("/sleep.bmp"), "rb").read(); now = json.load(open(SETTINGS)); t.check("a full screen in four greys, and set", len(got) == 96070 and got != before and now["sleepScreen"] == 2, len(got))
    ask("key", key="back"); time.sleep(2); ask("key", key="back"); time.sleep(3); shot("11-back"); t.check("Back leads to the pins, then the boards", "Add a board" in screen(), screen()[:200])
    tap(200, row(2), 5); t.check("a wrong name is explained", until(lambda: "no public board" in screen(), 10), screen()); shot("12-wrong"); ask("key", key="back"); time.sleep(2)
    tap(200, row(1), .5); t.check("a single board works too", until(lambda: sum("[PINS]" in l and l.rstrip().endswith(" pins") for l in log().split("\n")) >= 2, 20)); time.sleep(7); shot("13-board")
    if LOOK == "dark":
        ask("key", key="back"); time.sleep(2); tap(200, row(3), 3); shot("14-keyboard")
        for x, y in ((101, 632), (56, 632), (424, 632), (216, 570)): tap(x, y, .7)  # s a l t
        tap(400, 756, .5); t.check("a typed name is asked for", until(lambda: "salt" in screen(), 15), screen()[:160]); time.sleep(8); shot("15-typed"); print(screen()[:200])
        listed = open(LIST).read(); t.check("and is on the list only when pins came", ("/salt/" in listed) == ("no public" not in screen() and "not answer" not in screen()), listed)
finally:
    text = log(); t.sim("stop")
    for p, was in saved.items():
        if was is not None: open(p, "wb").write(was)
        elif os.path.exists(p): os.remove(p)
    for f in set(os.listdir(own)) - (walls or set()) if os.path.isdir(own) else (): os.remove(f"{own}/{f}")
    shutil.rmtree(t.path("/.crosspoint/pins"), ignore_errors=True)
    if os.path.isdir("/tmp/apps-before"): shutil.rmtree(apps); shutil.move("/tmp/apps-before", apps)
print("errors in the log:", [l for l in text.split("\n") if "[ERR]" in l or "Assert" in l][-8:] or "none")
print("ALL GOOD" if not t.bad else "WRONG: " + "; ".join(t.bad))
