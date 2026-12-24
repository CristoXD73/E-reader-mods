#!/usr/bin/python3
"""Makes the list of words the game takes as a guess, out of what is on this Mac already: the reader's own dictionary
(WordNet 3.0) and macOS's word list. The word of the day is always taken, listed or not.
   words.py ENGLISH_DICTIONARY_FOLDER OUT.h"""
import re, struct, sys
folder, out = sys.argv[1:3]
raw, text = open(f"{folder}/english.idx", "rb").read(), open(f"{folder}/english.dict", "rb").read()
kinds, at = {}, 0
while at < len(raw):
    end = raw.index(b"\0", at); word = raw[at:end].decode()
    where, size = struct.unpack(">II", raw[end + 1:end + 9]); at = end + 9
    if re.fullmatch("[a-z]{2,5}", word):
        body = text[where:where + size].decode()
        kinds.setdefault(word, set()).update(k for k in ("noun", "verb", "adjective", "adverb") if f"\x01{k}" in body)
raw, at, words = open(f"{folder}/english.syn", "rb").read(), 0, set()
while at < len(raw):
    end = raw.index(b"\0", at); words.add(raw[at:end].decode()); at = end + 5
words |= set(kinds) | {w for w in open("/usr/share/dict/web2").read().split()}
def many(w):
    if re.search("(s|x|z|ch|sh)$", w): return w + "es"
    if re.search("[^aeiou]y$", w): return w[:-1] + "ies"
    return w + "s"
twice = lambda w: w + w[-1] if re.fullmatch("[^aeiou]*[aeiou][bdgklmnprtvz]", w) else w
for w, k in kinds.items():
    if k & {"noun", "verb"}: words.add(many(w))
    if "noun" in k and w.endswith("o"): words.add(w + "es")
    if k & {"verb", "adjective", "noun"}:
        words |= {w + "d", w + "r"} if w[-1] == "e" else {w + "ed", w + "er"} if len(w) == 3 else set()
    if "adjective" in k: words |= {w + "st"} if w[-1] == "e" else set()
    if "verb" in k:
        words |= {(w[:-1] if w[-1] == "e" else w) + "ing", twice(w) + "ed", twice(w) + "er"}
        if re.search("[^aeiou]y$", w): words.add(w[:-1] + "ied")
    if "noun" in k: words |= {w + "y", twice(w) + "y", (w[:-1] if w[-1] == "e" else w) + "y"}
# Everyday words that neither list has.
words |= set("""email emoji vegan vegas blogs vlogs selfie pizza sushi tacos ramen pesto latte mocha chai salsa kebab hippo rhino
 covid wifis login admin modem pixel video audio radio disco techno remix promo intro outro combo turbo retro
 metro ninja judo karma guru yoga pilates tween teens nerdy geeky dorky sassy comfy cushy ditzy goofy jumpy kinky moody
 spicy soggy yucky yummy snazy wimpy wacky zesty bling dunno gonna gotta wanna
 soare roate salet ombre pzazz""".split())
good = sorted(w for w in words if re.fullmatch("[a-z]{5}", w))
number = lambda w: sum((ord(c) - 97) * 26 ** (4 - i) for i, c in enumerate(w))
packed = bytearray(); last = -1; marks = []
# The step from one word to the next, 7 bits to a byte; every 64th word stands in MARKS with its place.
for i, w in enumerate(good):
    n = number(w)
    if i % 64 == 0: marks.append((n, len(packed))); last = n; continue
    d = n - last; last = n
    while d > 127: packed.append(d & 127 | 128); d >>= 7
    packed.append(d)
with open(out, "w") as f:
    f.write("#pragma once\n// Made by xteink/tools/wordle/words.py: the words that count as a guess.\n// WordNet 3.0, Copyright 2006 by Princeton University. All rights reserved.\n#include <cstddef>\n#include <cstdint>\n\n")
    f.write(f"namespace wordle::list {{\ninline constexpr int COUNT = {len(good)};\ninline constexpr int EVERY = 64;\nstruct Mark {{\n  uint32_t word;\n  uint32_t at;\n}};\n")
    f.write(f"inline constexpr int MARK_COUNT = {len(marks)};\ninline constexpr size_t BYTES = {len(packed)};\n")
    f.write("inline constexpr Mark MARKS[] = {" + ",".join(f"{{{a},{b}}}" for a, b in marks) + "};\n")
    f.write("inline constexpr uint8_t STEPS[] = {\n" + "\n".join("    " + ",".join(map(str, packed[i:i + 40])) + "," for i in range(0, len(packed), 40)) + "\n};\n}  // namespace wordle::list\n")
open("/private/tmp/claude-501/s/885207879992/scratchpad/words.txt", "w").write("\n".join(good)) if "--list" in sys.argv else None
print(len(good), "words,", len(packed) + 8 * len(marks), "bytes")
