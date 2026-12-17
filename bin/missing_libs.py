"""Work out the short-name library links the firmware update expects to exist already.
Prints the truly absent libraries and writes guest/links (path<TAB>target)."""
import collections, os, struct, sys
root = sys.argv[1]
def dyn(path):
    d = open(path, 'rb').read()
    if d[:5] != b'\x7fELF\x01': return None
    phoff, = struct.unpack_from('<I', d, 28); n, = struct.unpack_from('<H', d, 44)
    ph = [struct.unpack_from('<8I', d, phoff + 32 * i) for i in range(n)]
    off = lambda v: next((v - p[2] + p[1] for p in ph if p[0] == 1 and p[2] <= v < p[2] + p[4]), None)
    dy = [p for p in ph if p[0] == 2]
    if not dy: return [], None
    tags = [struct.unpack_from('<II', d, dy[0][1] + 8 * i) for i in range(dy[0][4] // 8)]
    st = next((v for t, v in tags if t == 5), None)
    if st is None or off(st) is None: return [], None
    s = lambda v: d[off(st) + v:d.index(b'\0', off(st) + v)].decode()
    return [s(v) for t, v in tags if t == 1], next((s(v) for t, v in tags if t == 14), None)
names, need, so = set(), collections.defaultdict(set), []
for r, ds, fs in os.walk(root):
    for f in fs:
        p = os.path.join(r, f)
        if os.path.islink(p):
            names.add(f); continue
        names.add(f); x = dyn(p) if os.path.isfile(p) else None
        if x:
            for n in x[0]: need[n].add(p[len(root):])
            if x[1] and '.so' in f: so.append((p[len(root):], x[1]))
links = {}
for p, s in so:
    t = os.path.join(os.path.dirname(p), s)
    if not os.path.lexists(root + t) and t not in links: links[t] = os.path.basename(p); names.add(s)
links['/lib/ld-linux.so.3'] = 'ld-2.11.1.so'
open('guest/links', 'w').write(''.join(f'{a}\t{b}\n' for a, b in sorted(links.items())))
print(len(links), 'links to recreate')
print('TRULY ABSENT:')
for n, u in sorted(need.items(), key=lambda x: -len(x[1])):
    if n not in names:
        core = [x for x in u if x.endswith(('/nickel', '/libnickel.so.1.0.0', '/libkobo.so', '/dbus-daemon', '/hindenburg', '/pickel-mtk', '/busybox')) or 'libQt' in x]
        print(f'  {n}: {len(u)} programs', '| NEEDED BY THE READER: ' + ', '.join(os.path.basename(c) for c in core[:4]) if core else '')
