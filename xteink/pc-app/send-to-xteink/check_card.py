"""Checks the saved library card with made-up numbers, on a pretend app (port 8798, box-demo). venv\\Scripts\\python.exe check_card.py"""
import json, pathlib, subprocess, sys, time, urllib.error, urllib.request
here = pathlib.Path(__file__).resolve().parent; file = here / "box-demo" / "card.bin"; bad = []
def ask(path, body=None, host="127.0.0.1:8798", mark=True):
    r = urllib.request.Request("http://127.0.0.1:8798" + path, None if body is None else json.dumps(body).encode(), {"Host": host, **({"X-Xteink": "1"} if mark else {})})
    try: a = urllib.request.urlopen(r, timeout=5); return a.status, json.loads(a.read())
    except urllib.error.HTTPError as e: return e.code, None
def check(name, good): print("ok   " if good else "WRONG", name); good or bad.append(name)
app = subprocess.Popen([sys.executable, str(here / "drop.py"), "8798", "demo"])
try:
    for _ in range(40):
        try: ask("/card"); break
        except OSError: time.sleep(.25)
    ask("/cardforget", {}); check("nothing at first", ask("/card") == (200, {"saved": False, "end": "", "pin": False}))
    check("it is saved", ask("/cardsave", {"number": "1234 5678-901234", "pin": "made-up-9"}) == (200, {"saved": True, "end": "1234", "pin": True}))
    check("the file shows neither", b"5678" not in file.read_bytes() and b"made-up" not in file.read_bytes())
    check("the number comes back", ask("/cardgive", {"what": "number"}) == (200, {"text": "12345678901234"})); check("the PIN too", ask("/cardgive", {"what": "pin"}) == (200, {"text": "made-up-9"}))
    check("not to another website", ask("/cardgive", {"what": "pin"}, mark=False)[0] == 403); check("not over the phone link", ask("/cardgive", {"what": "pin"}, "pc.tail.ts.net")[0] == 403 and ask("/card", None, "pc.tail.ts.net")[0] == 403)
    check("nonsense is refused", ask("/cardsave", {"number": "x", "pin": ""})[0] == 422 and ask("/card")[1]["end"] == "1234")
    check("it can be removed", ask("/cardforget", {})[1]["saved"] is False and not file.exists())
    if "stay" in sys.argv: print("8798 stays for 60 s", flush=True); time.sleep(60)
finally: app.terminate()
print("ALL GOOD" if not bad else f"WRONG: {bad}")
