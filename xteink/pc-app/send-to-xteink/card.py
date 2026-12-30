"""The user's library card for the Library card page: number and PIN, so that they need not be looked up again.
The user types them in on the page. Windows encrypts them for this user account (DPAPI); the file is of no use anywhere else.
They are never printed, never in an address, and only given out on this PC, one at a time, when a copy button is pressed."""
import ctypes, ctypes.wintypes as wt, json, os, re


class Blob(ctypes.Structure): _fields_ = [("size", wt.DWORD), ("at", ctypes.POINTER(ctypes.c_char))]


def windows(name, data):
    """CryptProtectData or CryptUnprotectData."""
    into = Blob(); held = ctypes.create_string_buffer(data, len(data)); given = Blob(len(data), ctypes.cast(held, ctypes.POINTER(ctypes.c_char)))
    if not getattr(ctypes.windll.crypt32, name)(ctypes.byref(given), None, None, None, None, 1, ctypes.byref(into)): raise OSError("Windows did not do it.")
    try: return ctypes.string_at(into.at, into.size)
    finally: ctypes.windll.kernel32.LocalFree(ctypes.cast(into.at, ctypes.c_void_p))


class Card:
    def __init__(self, file): self.file = file
    def read(self):
        try: return json.loads(windows("CryptUnprotectData", self.file.read_bytes()))
        except (OSError, ValueError): return None
    def state(self):
        c = self.read(); return {"saved": bool(c), "end": c["number"][-4:] if c else "", "pin": bool(c and c["pin"])}
    def save(self, number, pin):
        number = re.sub(r"[\s-]", "", str(number)); pin = str(pin).strip()
        if not re.fullmatch(r"[A-Za-z0-9]{5,30}", number) or len(pin) > 60: raise ValueError
        new = self.file.with_suffix(".new"); new.write_bytes(windows("CryptProtectData", json.dumps({"number": number, "pin": pin}).encode())); os.replace(new, self.file); return self.state()
    def give(self, what):
        c = self.read()
        if not c or what not in ("number", "pin"): raise KeyError(what)
        return {"text": c[what]}
    def forget(self): self.file.unlink(missing_ok=True); return self.state()
