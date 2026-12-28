#!/usr/bin/env python3
"""build-apk.py : builds work/chess/chess.apk, a full-screen Chess.com app for the Kobo's Android, without Android's build tools.
The app is one screen holding the system web engine (WebView), opening https://www.chess.com/play; after each page loads it runs eink.js
(no animations, plain board, standard pieces). Android's Back goes back a page. Signed (v1, enough for Android 9) with work/chess/key.pem,
made once with openssl. Parts written by hand here: the binary AndroidManifest.xml and classes.dex (two small classes, hand-assembled)."""
import base64, hashlib, io, os, struct, subprocess, sys, zipfile, zlib

H = os.path.dirname(os.path.abspath(__file__))
URL = "https://www.chess.com/play"
JS = open(os.path.join(H, "eink.js")).read()
assert JS.isascii(), "eink.js must be plain ASCII (it goes into the app as one string)"
PKG = "a9.chess"

# ---------------------------------------------------------------- AndroidManifest.xml (Android's binary XML)
ANDROID = "http://schemas.android.com/apk/res/android"
ATTR = {"theme": 0x01010000, "label": 0x01010001, "name": 0x01010003, "exported": 0x01010010, "launchMode": 0x0101001d,
        "configChanges": 0x0101001f, "minSdkVersion": 0x0101020c, "versionCode": 0x0101021b, "versionName": 0x0101021c,
        "targetSdkVersion": 0x01010270}
STR, REF, DEC, HEX, BOOL = 0x03, 0x01, 0x10, 0x11, 0x12
manifest = ("manifest", [(None, "package", STR, PKG), ("a", "versionCode", DEC, 1), ("a", "versionName", STR, "1.0")], [
    ("uses-sdk", [("a", "minSdkVersion", DEC, 21), ("a", "targetSdkVersion", DEC, 28)], []),
    ("uses-permission", [("a", "name", STR, "android.permission.INTERNET")], []),
    ("application", [("a", "label", STR, "Chess"), ("a", "theme", REF, 0x01030007)], [     # @android:style/Theme.NoTitleBar.Fullscreen
        ("activity", [("a", "name", STR, PKG + ".Main"), ("a", "exported", BOOL, 1), ("a", "launchMode", DEC, 2),   # singleTask
                      ("a", "configChanges", HEX, 0x5b0)], [                                                     # orientation|keyboard(Hidden)|screenSize|screenLayout
            ("intent-filter", [], [("action", [("a", "name", STR, "android.intent.action.MAIN")], []),
                                   ("category", [("a", "name", STR, "android.intent.category.LAUNCHER")], [])])])])])

def axml(root):
    attrnames = []                                               # names of android: attributes first: they line up with the resource map
    def scan(e):
        for ns, n, *_ in e[1]:
            if ns and n not in attrnames: attrnames.append(n)
        for c in e[2]: scan(c)
    scan(root); attrnames.sort(key=lambda n: ATTR[n])
    strings = list(attrnames)
    def s(x):
        if x not in strings: strings.append(x)
        return strings.index(x)
    for x in ("android", ANDROID): s(x)
    body = b""
    def elem(e):
        nonlocal body
        tag, attrs, kids = e
        attrs = sorted(attrs, key=lambda a: ATTR.get(a[1], 0xffffffff) if a[0] else -1)
        ab = b""
        for ns, n, t, v in attrs:
            raw = s(v) if t == STR else 0xffffffff
            data = s(v) if t == STR else (0xffffffff if (t == BOOL and v) else v)
            ab += struct.pack("<IIIHBBI", s(ANDROID) if ns else 0xffffffff, s(n), raw, 8, 0, t, data)
        ext = struct.pack("<IIHHHHHH", 0xffffffff, s(tag), 20, 20, len(attrs), 0, 0, 0)
        body += struct.pack("<HHIII", 0x0102, 16, 16 + len(ext) + len(ab), 1, 0xffffffff) + ext + ab
        for c in kids: elem(c)
        body += struct.pack("<HHIIIII", 0x0103, 16, 24, 1, 0xffffffff, 0xffffffff, s(tag))
    ns = struct.pack("<HHIIIII", 0x0100, 16, 24, 1, 0xffffffff, s("android"), s(ANDROID))
    elem(root)
    ne = struct.pack("<HHIIIII", 0x0101, 16, 24, 1, 0xffffffff, s("android"), s(ANDROID))
    sd = b""; offs = []
    for x in strings:
        offs.append(len(sd)); u = x.encode("utf-16-le"); sd += struct.pack("<H", len(x)) + u + b"\0\0"
    sd += b"\0" * (-len(sd) % 4)
    pool_hdr = 28; start = pool_hdr + 4 * len(strings)
    pool = struct.pack("<HHIIIIII", 0x0001, 28, start + len(sd), len(strings), 0, 0, start, 0) + b"".join(struct.pack("<I", o) for o in offs) + sd
    rmap = struct.pack("<HHI", 0x0180, 8, 8 + 4 * len(attrnames)) + b"".join(struct.pack("<I", ATTR[n]) for n in attrnames)
    rest = pool + rmap + ns + body + ne
    return struct.pack("<HHI", 0x0003, 8, 8 + len(rest)) + rest

# ---------------------------------------------------------------- classes.dex
MAIN, CLIENT = "La9/chess/Main;", "La9/chess/Client;"
ACT, WV, WS, WVC, BUNDLE, STRT, VIEW, CTX, VCB, BMP = ("Landroid/app/Activity;", "Landroid/webkit/WebView;", "Landroid/webkit/WebSettings;",
    "Landroid/webkit/WebViewClient;", "Landroid/os/Bundle;", "Ljava/lang/String;", "Landroid/view/View;", "Landroid/content/Context;",
    "Landroid/webkit/ValueCallback;", "Landroid/graphics/Bitmap;")
methods_used = [  # (class, name, return, params)
    (ACT, "<init>", "V", ()), (ACT, "onCreate", "V", (BUNDLE,)), (ACT, "onBackPressed", "V", ()), (ACT, "setContentView", "V", (VIEW,)),
    (WV, "<init>", "V", (CTX,)), (WV, "getSettings", WS, ()), (WV, "setWebViewClient", "V", (WVC,)), (WV, "loadUrl", "V", (STRT,)),
    (WV, "canGoBack", "Z", ()), (WV, "goBack", "V", ()), (WV, "evaluateJavascript", "V", (STRT, VCB)), (WV, "setWebContentsDebuggingEnabled", "V", ("Z",)),
    (WS, "setJavaScriptEnabled", "V", ("Z",)), (WS, "setDomStorageEnabled", "V", ("Z",)),
    (WVC, "<init>", "V", ()),
    (MAIN, "<init>", "V", ()), (MAIN, "onCreate", "V", (BUNDLE,)), (MAIN, "onBackPressed", "V", ()),
    (CLIENT, "<init>", "V", ()), (CLIENT, "onPageFinished", "V", (WV, STRT)), (CLIENT, "onPageCommitVisible", "V", (WV, STRT)),
]
fields_used = [(MAIN, "w", WV)]
shorty = lambda t: "L" if t[0] in "L[" else t
strs = set([URL, JS, "w", "V", "Z"])
for c, n, r, p in methods_used:
    strs |= {c, n, r, *p, shorty(r) + "".join(shorty(x) for x in p)}
for c, n, t in fields_used: strs |= {c, n, t}
strs = sorted(strs, key=lambda x: x.encode("utf-16-be"))
SI = {x: i for i, x in enumerate(strs)}
tset = set()
for c, n, r, p in methods_used: tset |= {c, r, *p}
for c, n, t in fields_used: tset |= {c, t}
types = sorted(tset, key=lambda x: SI[x])
TI = {t: i for i, t in enumerate(types)}
protos = sorted({(r, p) for _, _, r, p in methods_used}, key=lambda q: (TI[q[0]], [TI[x] for x in q[1]]))
PI = {q: i for i, q in enumerate(protos)}
fields = sorted(fields_used, key=lambda f: (TI[f[0]], SI[f[1]], TI[f[2]]))
FI = {f: i for i, f in enumerate(fields)}
meths = sorted(methods_used, key=lambda m: (TI[m[0]], SI[m[1]], PI[(m[2], m[3])]))
MI = {m: i for i, m in enumerate(meths)}
def M(c, n): return [i for m, i in MI.items() if m[0] == c and m[1] == n][0]
u = lambda *w: struct.pack("<%dH" % len(w), *w)
def inv(op, regs, m):                                  # invoke-kind {regs}, method (format 35c)
    r = list(regs) + [0] * (5 - len(regs))
    return u((len(regs) << 12) | (r[4] << 8) | op, m, (r[3] << 12) | (r[2] << 8) | (r[1] << 4) | r[0])
RET = u(0x000e)
# Main.<init>: registers p0=v0
c_main_init = (1, 1, 1, inv(0x70, [0], M(ACT, "<init>")) + RET)
# Main.onCreate(Bundle): v0 web view, v1, v2, v3; p0=v4 this, p1=v5 bundle
oc = (inv(0x6f, [4, 5], M(ACT, "onCreate"))
      + u(0x1212) + inv(0x71, [2], M(WV, "setWebContentsDebuggingEnabled"))          # const/4 v2,1 ; WebView.setWebContentsDebuggingEnabled(true)
      + u(0x0022, TI[WV]) + inv(0x70, [0, 4], M(WV, "<init>"))                      # v0 = new WebView(this)
      + u(0x405b, FI[fields_used[0]])                                                # this.w = v0
      + inv(0x6e, [0], M(WV, "getSettings")) + u(0x010c)                             # v1 = v0.getSettings()
      + inv(0x6e, [1, 2], M(WS, "setJavaScriptEnabled")) + inv(0x6e, [1, 2], M(WS, "setDomStorageEnabled"))
      + u(0x0122, TI[CLIENT]) + inv(0x70, [1], M(CLIENT, "<init>"))                  # v1 = new Client()
      + inv(0x6e, [0, 1], M(WV, "setWebViewClient"))
      + inv(0x6e, [4, 0], M(ACT, "setContentView"))
      + u(0x011a, SI[URL]) + inv(0x6e, [0, 1], M(WV, "loadUrl"))                    # v0.loadUrl(URL)
      + RET)
c_main_create = (6, 2, 2, oc)
# Main.onBackPressed: v0 web view, v1; p0=v2
pre = u(0x2054, FI[fields_used[0]])                                                  # v0 = this.w
mid = inv(0x6e, [0], M(WV, "canGoBack")) + u(0x010a)                                 # v1 = v0.canGoBack()
back = inv(0x6e, [0], M(WV, "goBack")) + RET
sup = inv(0x6f, [2], M(ACT, "onBackPressed")) + RET
# layout: pre(2) | if-eqz v0 (2) | mid(4) | if-eqz v1 (2) | back(4) | sup(4)
to_sup1 = (2 + 2 + 4 + 2 + 4) - 2; to_sup2 = (2 + 2 + 4 + 2 + 4) - (2 + 2 + 4)
ob = pre + u(0x0038, to_sup1) + mid + u(0x0138, to_sup2) + back + sup
c_main_back = (3, 1, 1, ob)
# Client.<init>: p0=v0
c_cl_init = (1, 1, 1, inv(0x70, [0], M(WVC, "<init>")) + RET)
# Client.onPage*(WebView, String): v0 js, v1 null; p0=v2 this, p1=v3 view, p2=v4 url
pj = u(0x001a, SI[JS]) + u(0x0112) + inv(0x6e, [3, 0, 1], M(WV, "evaluateJavascript")) + RET
c_cl_page = (5, 3, 3, pj)

classes = [  # (class, super, fields, direct [(method, access, code)], virtual [...])
    (MAIN, ACT, [((MAIN, "w", WV), 0x2)], [((MAIN, "<init>", "V", ()), 0x10001, c_main_init)],
        [((MAIN, "onBackPressed", "V", ()), 0x1, c_main_back), ((MAIN, "onCreate", "V", (BUNDLE,)), 0x4, c_main_create)]),
    (CLIENT, WVC, [], [((CLIENT, "<init>", "V", ()), 0x10001, c_cl_init)],
        [((CLIENT, "onPageCommitVisible", "V", (WV, STRT)), 0x1, c_cl_page), ((CLIENT, "onPageFinished", "V", (WV, STRT)), 0x1, c_cl_page)]),
]

def uleb(n):
    b = b""
    while True:
        c = n & 0x7f; n >>= 7; b += bytes([c | (0x80 if n else 0)])
        if not n: return b

def dex():
    hs = 0x70; o_str = hs; o_typ = o_str + 4 * len(strs); o_pro = o_typ + 4 * len(types); o_fld = o_pro + 12 * len(protos)
    o_met = o_fld + 8 * len(fields); o_cls = o_met + 8 * len(meths); o_data = o_cls + 32 * len(classes)
    data = bytearray(); pos = lambda: o_data + len(data)
    def al():
        data.extend(b"\0" * (-len(data) % 4))
    mp = [(0, 1, 0), (1, len(strs), o_str), (2, len(types), o_typ), (3, len(protos), o_pro), (4, len(fields), o_fld), (5, len(meths), o_met), (6, len(classes), o_cls)]
    code_off = {}; al(); first = pos(); n = 0
    for cls in classes:
        for m, acc, (regs, ins, outs, code) in cls[3] + cls[4]:
            al(); code_off[m] = pos(); n += 1
            data.extend(struct.pack("<HHHHII", regs, ins, outs, 0, 0, len(code) // 2) + code)
    mp.append((0x2001, n, first))
    al(); tl = {}; first = pos(); lists = sorted({p for _, p in protos if p}, key=lambda p: [TI[x] for x in p])
    for p in lists:
        al(); tl[p] = pos(); data.extend(struct.pack("<I", len(p)) + b"".join(u(TI[x]) for x in p))
    if lists: mp.append((0x1001, len(lists), first))
    so = []; first = pos()
    for x in strs:
        so.append(pos()); data.extend(uleb(len(x)) + x.encode() + b"\0")
    mp.append((0x2002, len(strs), first))
    cd = {}; first = pos()
    for c, sup, flds, direct, virtual in classes:
        cd[c] = pos(); data.extend(uleb(0) + uleb(len(flds)) + uleb(len(direct)) + uleb(len(virtual)))
        last = 0
        for f, acc in sorted(flds, key=lambda f: FI[f[0]]): data.extend(uleb(FI[f] - last) + uleb(acc)); last = FI[f]
        for group in (direct, virtual):
            last = 0
            for m, acc, _ in sorted(group, key=lambda g: MI[g[0]]): data.extend(uleb(MI[m] - last) + uleb(acc) + uleb(code_off[m])); last = MI[m]
    mp.append((0x2000, len(classes), first))
    al(); o_map = pos(); mp.append((0x1000, 1, o_map)); mp.sort(key=lambda x: x[2])
    data.extend(struct.pack("<I", len(mp)) + b"".join(struct.pack("<HHII", t, 0, n, o) for t, n, o in mp))
    ids = b"".join(struct.pack("<I", x) for x in so) + b"".join(struct.pack("<I", SI[t]) for t in types)
    ids += b"".join(struct.pack("<III", SI[shorty(r) + "".join(shorty(x) for x in p)], TI[r], tl[p] if p else 0) for r, p in protos)
    ids += b"".join(struct.pack("<HHI", TI[c], TI[t], SI[n]) for c, n, t in fields)
    ids += b"".join(struct.pack("<HHI", TI[c], PI[(r, p)], SI[n]) for c, n, r, p in meths)
    ids += b"".join(struct.pack("<8I", TI[c], 1, TI[sup], 0, 0xffffffff, 0, cd[c], 0) for c, sup, *_ in classes)
    size = o_data + len(data)
    hd = struct.pack("<20I", size, hs, 0x12345678, 0, 0, o_map, len(strs), o_str, len(types), o_typ, len(protos), o_pro,
                     len(fields), o_fld, len(meths), o_met, len(classes), o_cls, len(data), o_data)
    body = hd + ids + bytes(data); sha = hashlib.sha1(body).digest()
    out = b"dex\n035\0" + struct.pack("<I", zlib.adler32(sha + body) & 0xffffffff) + sha + body
    assert len(out) == size
    return out

# ---------------------------------------------------------------- the APK, signed (JAR signature, v1)
def sign_and_zip(files, out):
    key, cert = os.path.join(H, "key.pem"), os.path.join(H, "cert.pem")
    if not os.path.exists(key):
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", key, "-out", cert, "-days", "10950",
                        "-subj", "/CN=Kobo Chess (a9)"], check=True, capture_output=True); os.chmod(key, 0o600)
    d = lambda b: base64.b64encode(hashlib.sha256(b).digest()).decode()
    mf = "Manifest-Version: 1.0\r\nCreated-By: 1.0 (a9)\r\n\r\n"; sections = {}
    for name, b in files:
        sec = f"Name: {name}\r\nSHA-256-Digest: {d(b)}\r\n\r\n"; sections[name] = sec; mf += sec
    sf = f"Signature-Version: 1.0\r\nCreated-By: 1.0 (a9)\r\nSHA-256-Digest-Manifest: {d(mf.encode())}\r\n\r\n"
    for name, sec in sections.items(): sf += f"Name: {name}\r\nSHA-256-Digest: {d(sec.encode())}\r\n\r\n"
    rsa = subprocess.run(["openssl", "smime", "-sign", "-binary", "-noattr", "-md", "sha256", "-outform", "DER", "-signer", cert, "-inkey", key],
                         input=sf.encode(), capture_output=True, check=True).stdout
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for name, b in files: z.writestr(name, b)
        z.writestr("META-INF/MANIFEST.MF", mf); z.writestr("META-INF/CERT.SF", sf); z.writestr("META-INF/CERT.RSA", rsa)

if __name__ == "__main__":
    out = os.path.join(H, "chess.apk")
    files = [("AndroidManifest.xml", axml(manifest)), ("classes.dex", dex())]
    sign_and_zip(files, out)
    print(out, os.path.getsize(out), "bytes;", "dex", len(files[1][1]), "manifest", len(files[0][1]))
