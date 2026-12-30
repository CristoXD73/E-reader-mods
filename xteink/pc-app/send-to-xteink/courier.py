"""Brings files to the reader, over Wi-Fi. Reads one line of JSON: [{"id", "file", "path", "sleep", "over", "remove"}, ...]; a second line means: stop.
Prints STEP {json} lines. Never writes over another file, except with "over", for the app's own list of websites: a name that is taken by something else gets a number."""
import hashlib, json, os, pathlib, sys, threading, time
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
import x4wifi as w
x4 = w.x4


def say(step, **more): print("STEP " + json.dumps({"step": step, **more}), flush=True)


def inside(reader, folder):
    try: return {e["name"].lower(): e for e in reader.list(folder)}
    except x4.X4Error as e:
        if "no such folder" in str(e): return {}
        raise


def place(reader, path, data):
    """Where it can go, and whether the very same file is there already."""
    folder, name = os.path.split(path); there = inside(reader, folder); base, end = os.path.splitext(name); mine = hashlib.sha256(data).hexdigest()
    for n in range(1, 100):
        name = base + (f" ({n})" if n > 1 else "") + end; known = there.get(name.lower())
        if not known: return f"{folder}/{name}", False
        if not known["dir"] and known["size"] == len(data) and reader.hash(f"{folder}/{name}") == mine: return f"{folder}/{name}", True
    raise x4.X4Error("There are too many files with that name.")


def put(reader, id, data, path):
    link = reader.connect(); go = link.ask("put", path=path, size=len(data), sha256=hashlib.sha256(data).hexdigest())
    if not go.get("go"): raise x4.X4Error("The reader did not start taking the file.")
    told = 0
    for at in range(0, len(data), x4.CHUNK):
        link.send(b"D", data[at:at + x4.CHUNK])
        if time.time() - told > .3: told = time.time(); say("sending", id=id, done=min(len(data), at + x4.CHUNK), size=len(data))
    say("checking", id=id); link.answer()  # it reads the file back from its card and compares


def bring(reader, job):
    data = pathlib.Path(job["file"]).read_bytes()
    if job.get("over"):
        folder = ""
        for part in job["path"].split("/")[1:-1]: folder += "/" + part; reader.ask("folder", path=folder)
        put(reader, job["id"], data, job["path"])
        if job.get("remove"):
            try: reader.ask("remove", path=job["remove"], all=False)  # made from the first page; the Xteink makes it again from the cover
            except x4.X4Error: pass  # there was none yet
        return say("sent", id=job["id"], path=job["path"])
    path, same = place(reader, job["path"], data)
    if not same: put(reader, job["id"], data, path)
    if job.get("sleep"): over = path.startswith("/.sleep-overlay/"); put(reader, job["id"], data, "/sleep-overlay.png" if over else "/sleep.bmp"); reader.ask("set", values={"sleepScreen": 7 if over else 2})  # 7: over the page that was open
    say("sent", id=job["id"], path=path, same=same)


def main():
    jobs = json.loads(sys.stdin.readline())
    def listen():
        if sys.stdin.readline(): os._exit(0)  # the reader itself clears away a file that did not come whole
    threading.Thread(target=listen, daemon=True).start()
    say("waiting"); reader = x4.Reader(35); s = reader.ask("status"); say("found", battery=s["battery"])
    for job in jobs:
        for again in range(4):
            try: bring(reader, job); break
            except (x4.X4Error, OSError) as e:
                why = str(e); reader.close()
                if "The reader says" in why or again == 3: say("failed", id=job["id"], why=why.replace("The reader says: ", "The Xteink said: ")[:160]); break
                say("again", id=job["id"]); time.sleep(4)
    reader.close(); say("done")


if __name__ == "__main__":
    try: main()
    except (x4.X4Error, OSError) as e: say("lost", why=str(e)[:160]); sys.exit(1)
