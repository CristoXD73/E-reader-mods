"""Library card. The user borrows in Libby itself and gives the small file that Libby makes for other readers (.acsm, a
ticket for one book). This puts it on the reader, where the add-on "libby" gets the book from the library. The book stays
locked to the reader and ends with the loan. Nobody's Libby account, card number or PIN comes near this app.

The add-on is a web page that the reader serves while File Transfer is open. A browser without a window opens that page here."""
import json, pathlib, re, secrets, shutil, subprocess, tempfile, threading, time, urllib.error, urllib.parse, urllib.request
import xml.etree.ElementTree as ET
from fit import CannotFit

ADDRESS = pathlib.Path(__file__).resolve().parent.parent / "link" / "last-address"
BROWSERS = [pathlib.Path(p) for p in (r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe", r"C:\Program Files\Microsoft\Edge\Application\msedge.exe", r"C:\Program Files\Google\Chrome\Application\chrome.exe")]
WAIT_FOR, BOOK_FOR = 15 * 60, 12 * 60  # seconds: for the reader, for the book
base = None  # a test puts its own reader here
lock = threading.Lock(); now = {"step": "empty", "title": "", "why": "", "run": 0}; ticket = {"raw": b""}
WHY = (("ALREADY_FULFILLED", "This file was already used on another device. Return the book in Libby, borrow it again and make a new file."),
       ("EXPIRED", "This file is too old. Make a new one in Libby."), ("E_GOOGLE_DEVICE_LIMIT", "The library says that too many devices were used for this book."), ("DEVICE_LIMIT", "The library says that too many devices were used for this book."),
       ("not activated", "The Libby add-on on your Xteink is not set up."), ("LOAN_NOT_ON_RECORD", "This loan has ended. Borrow the book again."))


def read(raw):
    """The title in a ticket. Anything else is refused."""
    if len(raw) > 200_000 or b"<!DOCTYPE" in raw or b"<!ENTITY" in raw: raise CannotFit("This is not a library file from Libby.")
    try: root = ET.fromstring(raw)
    except ET.ParseError: raise CannotFit("This is not a library file from Libby.")
    if not root.tag.endswith("fulfillmentToken"): raise CannotFit("This is not a library file from Libby.")
    return next((re.sub(r"\s+", " ", e.text).strip()[:200] for e in root.iter() if e.tag.endswith("}title") and e.text), "Your book")


def state():
    with lock: return {k: now[k] for k in ("step", "title", "why")}


def take(raw):
    title = read(raw)
    with lock:
        if now["step"] in ("sending", "getting"): raise CannotFit("One book is still on its way. Wait until it is there.")
        ticket["raw"] = raw; now.update(step="waiting", title=title, why="", run=now["run"] + 1); run = now["run"]
    threading.Thread(target=travel, args=(run,), daemon=True).start(); return state()


def again():
    if not ticket["raw"]: raise CannotFit("Choose the file once more.")
    return take(ticket["raw"])


def clear():
    with lock:
        if now["step"] in ("sending", "getting"): raise CannotFit("The book is on its way. It cannot be stopped now.")
        ticket["raw"] = b""; now.update(step="empty", title="", why="", run=now["run"] + 1)
    return state()


def ask(path, data=None, kind="application/json", wait=8):
    url = (base or "http://" + ADDRESS.read_text().strip()) + path
    with urllib.request.urlopen(urllib.request.Request(url, data, {"Content-Type": kind} if data is not None else {}), timeout=wait) as r: return r.read()


def there():
    """File Transfer is open on the reader, with the add-on. None: it does not answer; False: no add-on."""
    try: return any(p.get("name", "").lower() == "libby" for p in json.loads(ask("/api/plugins", wait=4)))
    except urllib.error.HTTPError: return False
    except (OSError, ValueError, AttributeError): return None


def form(**a): return urllib.parse.urlencode(a).encode()


def put(raw):
    try: ask("/mkdir", form(name="Libby", path="/"), "application/x-www-form-urlencoded")
    except urllib.error.HTTPError as e:
        if e.code != 400: raise  # 400: it is there already
    name = f"ticket-{secrets.token_hex(4)}.acsm"; edge = secrets.token_hex(12)
    body = f'--{edge}\r\nContent-Disposition: form-data; name="file"; filename="{name}"\r\nContent-Type: application/octet-stream\r\n\r\n'.encode() + raw + f"\r\n--{edge}--\r\n".encode()
    ask("/upload?path=%2FLibby", body, f"multipart/form-data; boundary={edge}", 20); return "/Libby/" + name


def fetch(path, step):
    """Leaves the job at the reader and runs the add-on's page until the job is done."""
    job = json.loads(ask("/api/plugin-jobs", json.dumps({"plugin": "libby", "action": "fulfill", "args": {"path": path}}).encode()))["id"]
    browser = next((b for b in BROWSERS if b.exists()), None)
    if not browser: raise CannotFit("This needs Microsoft Edge or Chrome on this PC.")
    home = tempfile.mkdtemp(prefix="xteink-library-"); page = (base or "http://" + ADDRESS.read_text().strip()) + "/plugins-run"
    p = subprocess.Popen([str(browser), "--headless=new", "--disable-gpu", "--no-first-run", "--no-default-browser-check", "--disable-extensions", "--disable-sync", "--disable-background-timer-throttling", "--remote-debugging-port=0", "--user-data-dir=" + home, page], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=subprocess.CREATE_NO_WINDOW)
    try:
        until, quiet = time.time() + BOOK_FOR, time.time()
        while time.time() < until:
            time.sleep(1.5)
            try: s = json.loads(ask(f"/api/plugin-jobs/status?id={job}", wait=15)); quiet = time.time()
            except (OSError, ValueError):
                if time.time() - quiet > 150: raise CannotFit("Your Xteink stopped answering. Keep File Transfer open until the book is there.")
                continue
            if s["state"] == "running": step("getting")
            if s["state"] == "done": return s.get("result") or {}
            if s["state"] == "error": said = str((s.get("result") or {}).get("error", "")); raise CannotFit(next((w for k, w in WHY if k in said), "The library did not give the book: " + (said[:160] or "no reason given")))
            if s["state"] == "unknown": raise CannotFit("Your Xteink was restarted before the book was there.")
        raise CannotFit("The library took too long. Try again.")
    finally:
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(p.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=subprocess.CREATE_NO_WINDOW)  # only this one and its own children
        try: p.wait(5)
        except subprocess.TimeoutExpired: pass
        for _ in range(10):
            shutil.rmtree(home, ignore_errors=True)
            if not pathlib.Path(home).exists(): break
            time.sleep(.3)


def travel(run):
    def step(name, **more):
        with lock:
            if now["run"] == run: now.update(step=name, **more)
    path = None
    try:
        until = time.time() + WAIT_FOR
        while (found := there()) is None:
            with lock:
                if now["run"] != run: return
            if time.time() > until: raise CannotFit("Your Xteink was not found. Open File Transfer on it and try again.")
            time.sleep(2)
        if not found: raise CannotFit("The Libby add-on is missing on your Xteink, or add-ons are switched off.")
        with lock:
            if now["run"] != run: return
            now["step"] = "sending"; raw = ticket["raw"]
        path = put(raw); r = fetch(path, step); path = None
        with lock: ticket["raw"] = b""
        step("done", title=str(r.get("title") or now["title"]))
    except CannotFit as e: step("failed", why=str(e))
    except Exception as e: step("failed", why="Your Xteink did not take the file. Try again."); print("LIBRARY", type(e).__name__)
    finally:
        if path:  # the ticket that did not work does not stay on the card
            try: ask("/delete", form(path=path), "application/x-www-form-urlencoded")
            except OSError: pass