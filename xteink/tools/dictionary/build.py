#!/usr/bin/python3
"""Makes the reader's English dictionary out of WordNet 3.0 (Princeton University, free licence).
   build.py WORDNET_DICT_FOLDER OUT_FOLDER      writes english.idx .dict .syn .ifo and the reader's own index files"""
import os, re, struct, sys, collections
src, out = sys.argv[1], sys.argv[2]
here = os.path.dirname(os.path.abspath(__file__))
KIND = {"n": "noun", "v": "verb", "a": "adjective", "s": "adjective", "r": "adverb"}
FILES = [("noun", "n"), ("verb", "v"), ("adj", "a"), ("adv", "r")]
HEAD = "\x01"                       # the reader shows a line that starts with this in bold
MOST = 9                            # meanings per kind of word

# How often each meaning occurs in tagged texts: puts the usual kind of word first.
count = collections.Counter()
for l in open(f"{src}/index.sense", encoding="latin-1"):
    key, off, num, tag = l.split()
    count[(key.split("%")[0], {"1": "n", "2": "v", "3": "a", "4": "r", "5": "a"}[key.split("%")[1][0]], int(num))] += int(tag)

def gloss(text):
    parts = re.split(r';\s*(?=")', text.strip())
    meaning = parts[0].strip().rstrip(";").strip()
    examples = []
    for p in parts[1:]:
        m = re.match(r'"([^"]+)"', p.strip())
        if m: examples.append(m.group(1).strip())
    return meaning, examples

senses = collections.defaultdict(dict)      # lemma -> kind -> [(meaning, examples, synonyms)]
shown = {}
for name, k in FILES:
    data = open(f"{src}/data.{name}", "rb").read()
    for l in open(f"{src}/index.{name}", encoding="latin-1"):
        if l.startswith(" "): continue
        f = l.split(); lemma = f[0]; offs = [int(x) for x in f[-int(f[2]):]]
        for off in offs:
            line = data[off:data.index(b"\n", off)].decode("latin-1")
            left, g = line.split(" | ", 1); w = left.split(); n = int(w[3], 16)
            words = [re.sub(r"\((a|p|ip)\)$", "", w[4 + 2 * i]).replace("_", " ") for i in range(n)]
            mine = next((x for x in words if x.lower() == lemma.replace("_", " ")), lemma.replace("_", " "))
            shown.setdefault(lemma, collections.Counter())[mine] += 1
            m, ex = gloss(g)
            senses[lemma].setdefault(k, []).append((m, ex, [x for x in words if x.lower() != mine.lower()]))

def lines(lemma, k, most=MOST):
    o = []
    all_ = senses[lemma][k]
    for i, (m, ex, syn) in enumerate(all_[:most]):
        o.append((f"{i+1}. " if len(all_) > 1 else "") + m)
        good = next((e for e in ex if len(e) < 110), None)
        if good: o.append(f"“{good}”")
        if syn: o.append("Also: " + ", ".join(syn[:5]))
    return o

def used(lemma, k): return sum(count[(lemma, k, i + 1)] for i in range(len(senses[lemma][k])))

entry, title = {}, {}
for lemma in senses:
    order = sorted(senses[lemma], key=lambda k: -used(lemma, k))
    entry[lemma.replace("_", " ")] = "\n".join("\n".join([HEAD + KIND[k]] + lines(lemma, k)) for k in order)
    title[lemma.replace("_", " ")] = min(shown[lemma].items(), key=lambda c: (-c[1], c[0].lower() != c[0], c[0]))[0]

# Words WordNet leaves out.
extra, last = collections.OrderedDict(), None
for l in open(f"{here}/extra.txt", encoding="utf-8"):
    l = l.rstrip("\n")
    if not l or l.startswith("#"): continue
    w, kind, m = l.split("|"); w = w or last; last = w
    extra.setdefault(w, []).append(f"{HEAD}{kind}\n{m}")
for w, ends in {"I": "'m 'll 'd 've", "you": "'re 'll 'd 've", "he": "'s 'll 'd", "she": "'s 'll 'd", "it": "'s 'll 'd",
                "we": "'re 'll 'd 've", "they": "'re 'll 'd 've", "who": "'s 'd 'll", "that": "'s 'd 'll", "there": "'s 'd 'll",
                "what": "'s", "where": "'s", "let": "'s", "here": "'s", "how": "'s"}.items():
    for e in ends.split():
        full = {"'m": "am", "'re": "are", "'ll": "will", "'d": "had, or: %s would" % w, "'ve": "have", "'s": "is, or: %s has" % w}[e]
        extra[w + e] = [f"{HEAD}contraction\n{w} {'us' if w == 'let' else full}"]
AFTER = {"art", "cleft"}
for w, parts in extra.items():
    key = w.lower().lstrip("'"); text = "\n".join(parts)
    if key in entry: entry[key] = entry[key] + "\n" + text if key in AFTER else text + "\n" + entry[key]
    else: entry[key] = text; title[key] = w.lstrip("'")

# Irregular forms lead to their word; if the form is a word itself, it says so in its own entry.
syn = set()
LATER = {"wound", "ground", "bound", "art", "better", "best", "worse", "worst", "elder", "eldest", "less", "least", "more", "most",
         "further", "furthest", "farther", "farthest", "people", "dice", "lit", "left", "born", "drunk", "drunken", "bent", "broken", "gilt",
         "men", "women", "children", "better", "forbidden", "indices", "lay", "rose", "bore", "people", "selves", "misunderstood",
         "dove", "rent", "rove", "clad", "overcast", "reread", "bespoke"}
lead = []
for l in open(f"{here}/irregular.txt", encoding="utf-8"):
    l = l.strip()
    if not l or l.startswith("#"): continue
    forms, base = l.split("=")
    for form in forms.split():
        if form not in entry: syn.add((form, base)); continue
        kinds = senses.get(base, {})
        k = "v" if "v" in kinds and form not in {"men", "women", "feet", "teeth"} else next(iter(kinds), None)
        if form in ("better", "best", "worse", "worst", "less", "least", "more", "most", "elder", "eldest", "further", "furthest", "farther", "farthest"): k = "a"
        if not k or k not in kinds: continue
        lead.append((form, HEAD + f"a form of “{base}”\n" + "\n".join(lines(base, k, 3))))
for form, text in lead: entry[form] = entry[form] + "\n" + text if form in LATER else text + "\n" + entry[form]

# Regular forms the reader's own rules miss: carried, dying, happier, biggest ...
def add(form, base):
    if form not in entry: syn.add((form, base))
vowels = "aeiou"
for lemma, kinds in senses.items():
    if not re.fullmatch(r"[a-z]{2,}", lemma): continue
    if "v" in kinds:
        if len(lemma) > 2 and lemma[-1] == "y" and lemma[-2] not in vowels: add(lemma[:-1] + "ied", lemma)
        if lemma.endswith("ie"): add(lemma[:-2] + "ying", lemma)
        if lemma.endswith("c"):
            add(lemma + "ked", lemma); add(lemma + "king", lemma)
    if "a" in kinds and len(lemma) <= 8:
        stem = lemma[:-1] + "i" if lemma[-1] == "y" and lemma[-2] not in vowels else lemma[:-1] if lemma[-1] == "e" else \
            lemma + lemma[-1] if re.fullmatch(r"[^aeiou]*[aeiou][bdgmnpt]", lemma) else lemma
        add(stem + "er", lemma); add(stem + "est", lemma)
for lemma in list(senses):
    if re.fullmatch(r"[a-z]{3,}man", lemma): add(lemma[:-2] + "en", lemma)      # footmen, tradesmen
for l in ("leaves=leave", "lives=live", "staves=stave", "calves=calve", "halves=halve"): add(*l.split("="))
for w in list(entry):
    if "'" in w: syn.add((w.replace("'", "’"), w))
syn = {(f, b) for f, b in syn if b in entry}

fold = lambda s: bytes(c + 32 if 65 <= c <= 90 else c for c in s.encode())
os.makedirs(out, exist_ok=True)
names = sorted(entry, key=lambda k: (fold(title[k]), title[k].encode()))
where, idx, data, same = {}, bytearray(), bytearray(), {}
for i, k in enumerate(names):
    text = entry[k].encode(); assert len(title[k].encode()) < 250
    if text not in same: same[text] = len(data); data += text
    where[k] = i; idx += title[k].encode() + b"\0" + struct.pack(">II", same[text], len(text))
pairs = sorted(syn, key=lambda p: (fold(p[0]), p[0].encode(), where[p[1]]))
syns = b"".join(f.encode() + b"\0" + struct.pack(">I", where[b]) for f, b in pairs)
def side(raw, tail, magic, name):
    """The reader's own index: where every 256th entry starts."""
    at, n, marks = 0, 0, []
    while at < len(raw):
        if n % 256 == 0: marks.append(at)
        at = raw.index(b"\0", at) + 1 + tail; n += 1
    open(f"{out}/english.{name}", "wb").write(struct.pack("<6I", magic, SIDE[1], 256, len(marks), len(raw), n) + struct.pack(f"<{len(marks)}I", *marks))
for ext, raw in (("idx", idx), ("dict", data), ("syn", syns)): open(f"{out}/english.{ext}", "wb").write(raw)
open(f"{out}/english.ifo", "w").write(f"StarDict's dict ifo file\nversion=2.4.2\nbookname=English\nwordcount={len(names)}\nsynwordcount={len(pairs)}\nidxfilesize={len(idx)}\nsametypesequence=m\ndescription=WordNet 3.0, Copyright 2006 by Princeton University. All rights reserved.\n")
cpp = open(f"{here}/../../firmware/src/util/Dictionary.cpp").read() + open(f"{here}/../../firmware/src/util/Dictionary.h").read()
num = lambda n: int(re.search(n + r"\s*=\s*(0x[0-9A-Fa-f]+|\d+)", cpp).group(1), 0)
SIDE = (0, num("SIDECAR_VERSION"))
side(bytes(idx), 8, num("QIDX_MAGIC"), "qidx"); side(syns, 4, num("SIDX_MAGIC"), "sidx")
print(len(names), "words,", len(pairs), "other forms,", round(len(data) / 1e6, 1), "MB of meanings, longest", max(len(entry[k].encode()) for k in names))
