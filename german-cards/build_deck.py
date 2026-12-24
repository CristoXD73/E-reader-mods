#!/usr/bin/env python3
"""Turns the German Frequency Deck (.apkg) into app/words.json + app/media/.

Usage: python3 -I build_deck.py german-frequency-deck-v2.1.apkg [how many words, default 1000]
"""
from concurrent.futures import ThreadPoolExecutor
import json, os, re, sqlite3, subprocess, sys, tempfile, unicodedata, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'app')
GENDER = {'der': 'm', 'die': 'f', 'das': 'n'}
NO_ARTICLE = {'Deutschland', 'Europa', 'Berlin', 'Bayern', 'Österreich', 'Russland', 'Frankreich', 'China'}
# The deck lists a plural for these, but it is not used in everyday German.
NO_PLURAL = {'Zukunft', 'Chemie', 'Musik', 'Polizei', 'Schweiz', 'Blut', 'März', 'Politik', 'Wasser', 'Luft',
             'Literatur', 'Sport', 'Hilfe', 'Liebe', 'Natur', 'Bildung', 'Beginn', 'Energie', 'Erde', 'Geld',
             'Wirtschaft', 'Anzahl', 'Mitte', 'Druck', 'Tod', 'Produktion', 'Sicht', 'Himmel'}
# "-en" replaces the ending of these words; it is not simply added.
PLURAL_FIX = {'Thema': 'Themen', 'Firma': 'Firmen', 'Museum': 'Museen', 'Zentrum': 'Zentren',
              'Studium': 'Studien', 'Ministerium': 'Ministerien', 'Datum': 'Daten', 'Konto': 'Konten',
              'Risiko': 'Risiken', 'Material': 'Materialien', 'Prinzip': 'Prinzipien'}


# Corrections to mistakes in the source deck. 'say' = its recording is wrong too, so record this instead.
FIX = {
    198: {'art': 'der', 'g': 'm', 'also': 'das Teil = a single part, a component', 'say': 'der Teil'},
    499: {'art': 'der', 'g': 'm', 'w': 'Deutsche', 'pl': 'Deutschen', 'en': 'German (person)',
          'also': 'die Deutsche = German woman; das Deutsche = the German language', 'say': 'der Deutsche'},
    543: {'pl': 'Banken', 'also': 'plural: Banken = banks, Bänke = benches'},
    775: {'art': 'das', 'g': 'n', 'say': 'das Alter'},
    464: {'en': 'to be (located)'},
}
# The deck chose pictures by the English word alone (Türkei = turkey birds, Bürger = a Citizen watch).
# All 349 were looked at; only these really show the German word.
PICTURES = {
    99, 121, 133, 140, 147, 164, 180, 204, 207, 218, 219, 220, 222, 224, 232, 235, 240, 245, 250, 276, 294, 297,
    300, 316, 324, 326, 329, 342, 346, 348, 357, 359, 361, 369, 375, 391, 392, 403, 404, 409, 415, 418, 436, 476,
    479, 482, 488, 501, 509, 527, 529, 532, 543, 548, 550, 573, 575, 596, 602, 614, 621, 624, 641, 651, 659, 665,
    670, 674, 675, 695, 699, 702, 707, 726, 739, 748, 753, 763, 771, 772, 783, 789, 798, 822, 825, 828, 834, 838,
    841, 851, 852, 856, 873, 884, 885, 889, 892, 929, 934, 941, 945, 954, 956, 959, 961, 974,
}
# Clearer or corrected English for some words.
ENGLISH = {
    7: 'she, they; her, them', 14: 'oneself, himself, herself, itself', 27: 'you (all); her, their',
    63: '(to) me', 78: 'to know (a fact)', 82: 'time (as in: three times)', 91: '(to) him',
    101: 'oneself, myself, yourself; even', 125: '(to) them', 137: 'natural; of course',
    143: 'to be allowed to, may', 151: 'actually; actual, real', 154: 'Mr., gentleman',
    159: 'just now; straight', 189: 'really; real', 216: 'to know (a person, a place)', 244: '(to) you',
    261: 'probably; well', 286: 'back then, at that time', 340: 'really, in fact; actual',
    354: 'from there, therefore', 396: 'to remind; sich erinnern = to remember',
    589: 'to please; sich freuen = to be happy', 603: 'to behave, act (sich verhalten)', 710: 'below, down there',
    712: '(to) there', 726: 'European Union', 731: 'to participate (sich beteiligen), contribute',
    741: 'only, just; bare', 777: 'Social Democratic Party of Germany', 794: 'quality, property',
    858: 'to amount to', 894: 'Christian Democratic Union of Germany', 946: 'German civil code',
    986: 'fundamental; in principle',
}
VERB_FIX = {
    'vergehen': {'perf': 'ist vergangen'}, 'passieren': {'perf': 'ist passiert'},
    'treten': {'perf': 'hat / ist getreten'},
    'hängen': {'past': 'hing / hängte', 'perf': 'hat gehangen / gehängt'},
    'schaffen': {'past': 'schuf / schaffte', 'perf': 'hat geschaffen / geschafft'},
}
ONLY_ES = {'passieren', 'geschehen', 'gelingen', 'erfolgen', 'stattfinden', 'betragen', 'vorliegen'}
REFLEXIVE = ['mich', 'dich', 'sich', 'uns', 'euch', 'sich']


def present(inf, forms):
    """The deck's table is machine-made: its ich, du and ihr forms are often wrong. Rebuild those three."""
    if inf == 'sein':
        return forms
    ich, du, er = forms[0], forms[1], forms[2]
    main, _, prefix = er.partition(' ')
    base = inf[len(prefix):]
    stem = base[:-2] if base.endswith('en') else base[:-1]
    tail = ' ' + prefix if prefix else ''
    needs_e = re.search(r'([dt]|(ch|ff|g|k|t|d)n|[td]m)$', stem)
    if '(' in ich:                                      # "befinden (sich)e"
        ich = stem + 'e'
    if base.endswith('eln'):
        ich = stem[:-2] + 'le' + tail
    elif base.endswith('ern'):
        ich = stem + 'e' + tail
    if stem.endswith('t') and main != stem + 'et':      # hält -> hältst, tritt -> trittst
        du = main + 'st' + tail
    return [ich, du, er, base + tail, stem + ('et' if needs_e else 't') + tail, base + tail]


def record(words, name):
    """Speak a German text with the Mac's own voice (Anna)."""
    out = os.path.join(OUT, 'media', name)
    with tempfile.TemporaryDirectory() as tmp:
        raw = os.path.join(tmp, 'a.aiff')
        subprocess.run(['say', '-v', 'Anna', '-o', raw, words], check=True)
        subprocess.run(['afconvert', '-f', 'm4af', '-d', 'aac', raw, out], check=True)
    return name


def umlaut(word):
    if 'au' in word.lower() and word.lower().rfind('au') >= max(word.lower().rfind(c) for c in 'ou') - 1:
        i = word.lower().rfind('au')
    else:
        i = max(word.lower().rfind(c) for c in 'aou')
    return word[:i] + {'a': 'ä', 'o': 'ö', 'u': 'ü', 'A': 'Ä', 'O': 'Ö', 'U': 'Ü'}[word[i]] + word[i + 1:]


def plural(word, mark):
    mark = unicodedata.normalize('NFD', mark.strip())
    if word in PLURAL_FIX:
        return PLURAL_FIX[word]
    if not mark.startswith('-'):
        return ''
    end = mark[1:]
    if '\u0308' in end:                       # "-̈er" or "-Äe": the stem vowel changes
        return umlaut(word) + re.sub('^[AOU]', '', end.replace('\u0308', ''))
    return word + end


def text(s):
    s = re.sub(r'<[^>]+>', ' ', s).replace('&nbsp;', ' ').replace('&amp;', '&')
    return re.sub(r'\s+', ' ', s).strip()


def noun(raw, kind):
    note = ''
    m = re.search(r'\s*\((.+)\)$', raw)
    if m:
        note, raw = m.group(1), raw[:m.start()]
    m = re.match(r'(der|die|das) (.+)$', raw)
    article, rest = (m.group(1), m.group(2)) if m else (kind.split()[0].strip(','), raw)
    word, _, mark = rest.partition(',')
    word, mark = word.strip(), mark.strip()
    d = {'g': 'p' if '(pl)' in kind else GENDER[article], 'art': '' if word in NO_ARTICLE else article, 'w': word}
    if word in NO_PLURAL:
        pass
    elif mark.startswith('-'):
        d['pl'] = plural(word, mark)
    elif mark:
        note = mark
    if note:
        d['also'] = note
    return d


def main():
    src, count = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 1000
    z = zipfile.ZipFile(src)
    where = {name: n for n, name in json.loads(z.read('media')).items()}
    with tempfile.TemporaryDirectory() as tmp:
        db = os.path.join(tmp, 'c.db')
        with open(db, 'wb') as f:
            f.write(z.read('collection.anki21'))
        con = sqlite3.connect(db)
        rows = [r[0].split('\x1f') for r in con.execute('select flds from notes')]
        con.close()
    rows = sorted((r for r in rows if r[0].isdigit()), key=lambda r: int(r[0]))[:count]
    media = os.path.join(OUT, 'media')
    os.makedirs(media, exist_ok=True)

    def save(field, name):
        m = re.search(r'\[sound:(.+?)\]|src="(.+?)"', field)
        if not m:
            return None
        with open(os.path.join(media, name), 'wb') as f:      # our own file name, never the archive's
            f.write(z.read(where[m.group(1) or m.group(2)]))
        return name

    words, to_record = [], []
    for r in rows:
        n, raw, kind = int(r[0]), text(r[1]), r[3]
        if kind.split()[0].strip(',') in GENDER:
            d = noun(raw, kind)
            d['pos'] = 'noun'
        else:
            endings = re.match(r'(\w+) \(r, s\)$', raw)
            head, _, rest = raw.partition(',')
            head = head.replace(' (sich)', '').strip()
            d = {'w': head, 'pos': kind}
            if endings:                                   # "andere (r, s)" = andere, anderer, anderes
                w = d['w'] = endings.group(1)
                d['also'] = '%sr, %ss' % (w, w)
                d['say'] = '%sr, %s, %ss' % (w, w, w)
            elif rest and kind != 'verb':
                d['also'] = 'also ' + ', '.join(
                    d['w'] + x.strip()[1:] if x.strip().startswith('-') else x.strip() for x in rest.split(','))
        d.update(n=n, lv=r[17], ipa=text(r[2]), en=text(r[4]), a=save(r[16], '%d.mp3' % n))
        d['s'] = []
        for k, (de, en) in enumerate(((5, 6), (9, 10), (13, 14))):
            if r[de]:
                d['s'].append({'de': text(r[de]), 'en': text(r[en]), 'a': save(r[20 + k], '%d-%d.mp3' % (n, k + 1))})
        d['more'] = [text(r[i]) for i in (8, 12) if r[i]]
        img = save(r[23], '%d.jpg' % n) if n in PICTURES else None
        if img:
            d['img'] = img
        if r[19]:
            inf = d['w']
            forms = [text(x) for x in re.findall(r'class="form">(.*?)</td>', r[19])]
            m = re.search(r'Prät\.</strong>(.*?)\|.*?Perf\.</strong>(.*?)</div>', r[19], re.S)
            forms = present(inf, forms)
            d['past'] = re.sub('^ich ', '', text(m.group(1)))
            d['perf'] = re.sub('^ich habe', 'hat', re.sub('^ich bin', 'ist', text(m.group(2))))
            d.update(VERB_FIX.get(inf, {}))
            if '(sich)' in raw:
                forms = [f + ' ' + p for f, p in zip(forms, REFLEXIVE)]
                d['w'] = 'sich ' + inf
            d['conj'] = [forms[2]] if inf in ONLY_ES else forms
        d['en'] = ENGLISH.get(n, d['en'])
        d.update(FIX.get(n, {}))
        if 'say' in d:
            os.remove(os.path.join(media, d['a']))
            d['a'] = '%d.m4a' % n
            to_record.append((d.pop('say'), d['a']))
        words.append(d)
    with ThreadPoolExecutor(4) as pool:
        list(pool.map(lambda job: record(*job), to_record))
    with open(os.path.join(OUT, 'words.json'), 'w', encoding='utf-8') as f:
        json.dump(words, f, ensure_ascii=False, separators=(',', ':'))
    print(len(words), 'words written')


if __name__ == '__main__':
    main()
