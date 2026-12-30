"""The Mac's bin/x4 on Windows: same commands, over Wi-Fi. See: x4wifi.py help

It loads the repo's own bin/x4 and replaces only what is Mac-only: finding the reader, and picture conversion.
Key: C:\\Users\\YOU\\Xteink-Simulator\\link\\link.key, the same file as link/link.key on the Mac.
Never publish that file. X4_KEY, X4_HOST and X4_PORT can point somewhere else (used for the simulator).
"""
import importlib.machinery, importlib.util, os, socket, sys, time

from PIL import Image, ImageOps

HERE = os.path.dirname(os.path.realpath(__file__))
REPO = r"C:\Users\YOU\Desktop\E-reader-mods\xteink\bin\x4"
USUAL = "192.168.0.19"
RING_FOR = 0  # seconds that find(0) calls a sleeping reader; the command line sets it, the apps only take a quick look

loader = importlib.machinery.SourceFileLoader("x4", REPO)
sys.dont_write_bytecode = True
x4 = importlib.util.module_from_spec(importlib.util.spec_from_loader("x4", loader))
loader.exec_module(x4)
x4.KEY = os.environ.get("X4_KEY") or os.path.join(HERE, "link", "link.key")
x4.LAST = os.path.join(HERE, "link", "last-address")


def ring(old):
    """A fresh call in place of the old one. None if this PC cannot call; the reader then comes by itself, later."""
    if old:
        old.stop()
    try:
        import doorbell
        bell = doorbell.Doorbell()
        if bell.start():
            return bell
        bell.stop()
    except (ImportError, OSError, RuntimeError) as e:
        print("No Bluetooth call from here:", e, file=sys.stderr)
    return None


def find(wait):
    """This PC sits behind another router than the reader, so it cannot hear the reader call out. It asks instead:
    the last address and the usual one every second. A sleeping reader answers in the 4 seconds that it looks around."""
    fixed = os.environ.get("X4_HOST")
    if fixed:
        return fixed
    try:
        last = open(x4.LAST).read().strip()
    except OSError:
        last = None
    places = list(dict.fromkeys(p for p in (last, USUAL, "255.255.255.255") if p))
    ear = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    ear.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    begun = time.time()
    end, told = begun + max(6, RING_FOR, wait * 60), False
    bell, rung_at = None, 0
    try:
        while time.time() < end:
            # No answer for three seconds: call it over Bluetooth. Asleep at home, it listens every 30 seconds.
            if (wait or RING_FOR) and time.time() - begun > 3 and time.time() - rung_at > 60:
                bell, rung_at = ring(bell), time.time()  # again every minute: what it calls changes with the time
            for place in places:
                try:
                    ear.sendto(b"X4LINK?", (place, x4.PORT))
                except OSError:
                    pass
            again = time.time() + 1
            while time.time() < again:
                ear.settimeout(max(0.01, again - time.time()))
                try:
                    text, (address, _) = ear.recvfrom(200)
                except ConnectionResetError:  # Windows: nobody listens at that address
                    continue
                except TimeoutError:
                    break
                if x4.is_reader(text):
                    os.makedirs(os.path.dirname(x4.LAST), exist_ok=True)
                    with open(x4.LAST, "w") as f:
                        f.write(address)
                    return address
            if wait and not told:
                print("Waiting for the reader to wake up and look around...", flush=True)
                told = True
    finally:
        ear.close()
        if bell:
            bell.stop()
    raise x4.X4Error("The reader does not answer. It is asleep, off, or not on the home Wi-Fi. "
                     "Asleep and out of Bluetooth range of this PC, it looks around every 30 minutes: add --wait 35.")


def convert(source, target, kind, *more):
    with Image.open(source) as picture:
        picture = ImageOps.exif_transpose(picture).convert("RGB")
        if more[:1] == ("-z",):  # sips -z HEIGHT WIDTH
            picture = picture.resize((int(more[2]), int(more[1])), Image.Resampling.LANCZOS)
        picture.save(target, kind.upper())


def screen(reader, target):
    head, raw = reader.screen()
    width, height, gray = x4.upright(head, raw)
    Image.frombytes("L", (width, height), gray).save(target)
    print(target, head["screen"])


def main():
    global RING_FOR
    RING_FOR = 75  # two times that the reader listens, and the time it needs to join the Wi-Fi
    if len(sys.argv) > 1 and sys.argv[1] == "find":  # is it there? needs no key
        print("The reader is at", find(float(sys.argv[2]) if len(sys.argv) > 2 else 0))
        return
    if len(sys.argv) > 1 and sys.argv[1] not in ("help", "-h", "--help") and not os.path.exists(x4.KEY):
        raise x4.X4Error(f"No key yet. Copy link.key from the Mac (xteink/link/link.key) to {x4.KEY}")
    if len(sys.argv) > 1 and sys.argv[1] == "screen":  # the Mac's way needs a file open twice, which Windows refuses
        reader = x4.Reader(0)
        try:
            screen(reader, os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else "x4-screen.png"))
        finally:
            reader.close()
        return
    x4.main()


x4.find, x4.convert = find, convert

if __name__ == "__main__":
    try:
        main()
    except (x4.X4Error, OSError, ValueError) as e:
        sys.exit(str(e))
    except KeyboardInterrupt:
        sys.exit(1)
