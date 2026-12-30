"""An update sent to the sleeping reader wakes it and shows the update screen. WSL, after newsim.sh; uses test_1229b.py's helpers."""
import importlib.util, os, shutil, sys, time
sys.argv = [sys.argv[0]]
spec = importlib.util.spec_from_file_location("t", os.path.join(os.path.dirname(os.path.abspath(__file__)), "test_1229b.py"))
t = importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
x4 = t.x4
t.bad.clear()
new = open(t.IMAGES + "/x4pro-next.bin", "rb").read()
t.sim("stop")
print(t.sim("start", env={"CROSSPOINT_SIM_NAPS": "1", "CROSSPOINT_SIM_TIMER_WAKE": "1"}))
end, state = time.time() + 30, None
while time.time() < end and state is None:
    try:
        r = x4.Reader(); state = r.connect().ask("status")["state"]
    except x4.X4Error:
        time.sleep(0.3)
t.check("the reader sleeps", state == "nap", state)

# A sender that does not wake it first, as the iPhone or an old tool might.
try:
    r.link.ask("put", path="/update.bin", size=len(new), sha256=t.sha(new)); t.check("asleep, the update is refused", False)
except x4.Asleep:
    t.check("asleep, the update is refused", True)
except x4.X4Error as e:
    t.check("asleep, the update is refused", False, str(e))
t.check("nothing of it is on the card", not any(n.startswith("update.bin") for n in os.listdir(t.CARD)))
r.close()
end, state = time.time() + 60, None
while time.time() < end and state != "awake":
    time.sleep(1)
    try:
        r = x4.Reader(); s = r.connect().ask("status"); state = s["state"]; r.close()
    except x4.X4Error:
        r.close()
print("log:", t.sim("log")[-600:] if state != "awake" else "woke")
t.check("it woke up by itself", state == "awake", state)
if state == "awake":
    r = x4.Reader(); r.put(new, "/update.bin")
    s = r.ask("status"); r.close(); time.sleep(1.5)
    t.check("the whole update arrived", t.sha(open(t.path("/update.bin"), "rb").read()) == t.sha(new))
    t.check("the update screen is up", "Transfer" in s.get("screen", ""), s.get("screen"))
    t.sim("screenshot", t.OUT + "/update-screen.png", "--device")
for n in os.listdir(t.CARD):
    if n.startswith("update.bin"): os.remove(t.path("/" + n))
t.sim("stop")
print("ALL GOOD" if not t.bad else "WRONG: " + "; ".join(t.bad))
