"""Makes what goes to the reader smaller: files are packed, and a new version of the program becomes a list of changes to
the one that is running. The reader puts it together again and compares the SHA-256 of the result (src/util/Unpacker.h).

    pack(data)            raw deflate, or None when it would not save at least 5 %
    patch(old, new)       the changes, packed
    apply(old, packed)    what the reader does with them, to check a patch before it is sent
    image_name(data)      the 32 bytes that tell one build of the program from another, as the reader's status has them
    find_image(name, *folders)   the .bin with that name

A patch is packed steps: add, extra, from (three little-endian 32-bit numbers), `add` bytes to add to the old file's bytes
at `from`, `extra` bytes as they are.
"""
import os
import struct
import zlib

BLOCK, KEY = 32, 16


def deflate(data):
    maker = zlib.compressobj(9, zlib.DEFLATED, -15)
    return maker.compress(data) + maker.flush()


def pack(data):
    if len(data) < 4096:
        return None
    # Three samples tell whether it is worth it: an EPUB is packed already.
    step = max(1, (len(data) - 65536) // 2)
    sample = b"".join(data[at:at + 65536] for at in (0, step, 2 * step) if at < len(data))
    if len(zlib.compress(sample, 1)) > len(sample) * 0.95:
        return None
    small = deflate(data)
    return small if len(small) < len(data) * 0.95 else None


def patch(old, new):
    places = {}
    for at in range(0, len(old) - KEY + 1, 4):
        places.setdefault(old[at:at + KEY], []).append(at)

    def length(a, b):
        """How far old from a and new from b are the same."""
        size, n = 4096, 0
        while size:
            if a + n + size <= len(old) and b + n + size <= len(new) and old[a + n:a + n + size] == new[b + n:b + n + size]:
                n += size
            else:
                size //= 2
        return n

    steps = []  # [from, start in new, end of the part that is added, end of the rest]
    at, here = 0, 0  # here: the place in old that goes with at
    start, old_start, added = 0, 0, 0
    while at < len(new):
        size = min(BLOCK, len(new) - at)
        mine, theirs = new[at:at + size], old[here:here + size] if here >= 0 else b""
        if mine == theirs or (len(theirs) == size and sum(a == b for a, b in zip(mine, theirs)) * 2 >= size):
            if added != at:  # the way goes on after a piece that was not in the old one
                steps.append((old_start, start, added, at))
                start, old_start = at, here
            at += size
            here += size
            added = at
            continue
        best, best_length = None, KEY - 1
        for candidate in places.get(new[at:at + KEY], ())[:16]:
            n = length(candidate, at)
            if n > best_length:
                best, best_length = candidate, n
        if best is None:
            at += 4
            here += 4
            continue
        steps.append((old_start, start, added, at))
        start, old_start, here = at, best, best + best_length
        at += best_length
        added = at
    steps.append((old_start, start, added, len(new)))

    out = bytearray()
    for origin, begin, middle, end in steps:
        if begin == end:
            continue
        n = middle - begin
        out += struct.pack("<III", n, end - middle, origin)
        out += bytes((a - b) & 255 for a, b in zip(new[begin:middle], old[origin:origin + n]))
        out += new[middle:end]
    return deflate(bytes(out))


def apply(old, packed):
    steps, out, at = zlib.decompress(packed, -15), bytearray(), 0
    while at < len(steps):
        add, extra, origin = struct.unpack_from("<III", steps, at)
        at += 12
        out += bytes((a + b) & 255 for a, b in zip(steps[at:at + add], old[origin:origin + add]))
        out += steps[at + add:at + add + extra]
        at += add + extra
    return bytes(out)


def image_name(data):
    return data[176:208].hex()


def find_image(name, *folders):
    for folder in folders:
        if not os.path.isdir(folder):
            continue
        for file in sorted(os.listdir(folder)):
            path = os.path.join(folder, file)
            if not file.endswith(".bin") or not os.path.isfile(path):
                continue
            with open(path, "rb") as f:
                head = f.read(208)
            if len(head) == 208 and image_name(head) == name:
                with open(path, "rb") as f:
                    return f.read()
    return None
