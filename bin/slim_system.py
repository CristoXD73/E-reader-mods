#!/usr/bin/env python3
"""slim_system.py [--keep-cjk] [SOURCE.img] [OUT.img]: a smaller Android 9 system image for the Kobo.

Deletes, inside a copy of the image:
  - every app in /system/app and /system/priv-app that android.conf does not keep (a9boot already
    hides those when Android starts, so Android sees no difference), plus a few kept anyway: KEEP_TOO
  - vendor-driver libraries (lib/vndk-26, -27, -28 and vndk-sp-26, -27): the Kobo has no Android vendor
    drivers; every /vendor program here is self-contained. vndk-sp-28 stays (graphics and RenderScript use it).
  - phone-radio libraries, the RenderScript compiler (bcc, LLVM; built-in effects still work),
    the /xbin extras (vim, tcpdump, 7z...) and the address-sanitizer library
  - ringtones, alarm and notification sounds, the boot animation (no speaker, no boot animation)
  - the CJK fonts (Chinese, Japanese and Korean text would show as boxes; --keep-cjk keeps the sans one)
then shrinks the ext4 filesystem to fit. Files are deleted in place with debugfs, so what remains keeps
its owner, mode, SELinux label and file capabilities exactly as before. Afterwards it checks that every
program and library left still finds every library it needs, and that everything android.conf names exists.
Defaults: SOURCE work/a9/work/raw.img, OUT work/a9/slim/system9.img. Needs: brew install e2fsprogs
"""
import fnmatch, os, re, shutil, struct, subprocess, sys, tempfile

HOME = os.path.dirname(os.path.dirname(os.path.realpath(__file__)))
E2 = "/opt/homebrew/opt/e2fsprogs/sbin"
CONF = os.path.join(HOME, "work/a9/boot/android.conf")
# Apps android.conf does not show yet, but the goal (the Audible app, on the real Kobo) will need. They stay in the
# image, still hidden; adding a name to android.conf's keep line turns one on, no rebuild needed.
KEEP_TOO = {
    "/priv-app": {"SystemUI", "TrebuchetQuickStep",          # status bar and home screen, once Android draws
                  "DocumentsUI", "DownloadProviderUi",        # file picker and downloads list: install an APK by hand
                  "StatementService",                         # checks an app's web links when it is installed
                  "UserDictionaryProvider"},                  # the keyboard's own-words list (for typing a sign-in)
    "/app": {"Bluetooth",                                     # Bluetooth headphones: the Kobo's only sound output
             "CaptivePortalLogin",                            # sign-in pages of hotel and cafe Wi-Fi
             "Jelly", "HTMLViewer"},                          # a browser, for Amazon sign-in links; legal pages
}
ALSO_DELETE = ["/lib/vndk-26", "/lib/vndk-27", "/lib/vndk-28", "/lib/vndk-sp-26", "/lib/vndk-sp-27",
               "/lib/vendor.mediatek.hardware.radio*", "/lib/android.hardware.radio*", "/bin/mtk-sms-fwk-ready",
               "/bin/bcc", "/bin/ld.mc", "/lib/libbcc.so", "/lib/libLLVM_android.so", "/lib/libclcore*.bc",
               "/xbin", "/lib/lib7z.so", "/lib/libncurses.so", "/lib/libclang_rt.asan-arm-android.so",
               "/media/audio/ringtones", "/media/audio/alarms", "/media/audio/notifications",
               "/media/bootanimation.zip", "/fonts/NotoSerifCJK-Regular.ttc", "/fonts/NotoSansCJK-Regular.ttc"]


def run(*cmd, ok=(0,)):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode not in ok:
        sys.exit(f"{' '.join(cmd)} failed ({r.returncode}):\n{r.stdout[-2000:]}{r.stderr[-2000:]}")
    return r.stdout


def debugfs(img, commands, write=False):
    """Run commands in one debugfs call; returns {command: output lines}."""
    with tempfile.NamedTemporaryFile("w", suffix=".cmds", delete=False) as f:
        f.write("\n".join(commands) + "\n")
    try:
        r = subprocess.run([f"{E2}/debugfs"] + (["-w"] if write else []) + ["-f", f.name, img],
                           capture_output=True, text=True)
    finally:
        os.unlink(f.name)
    out, cur = {}, None
    for line in r.stdout.splitlines():
        if line.startswith("debugfs: "):
            cur = line[9:]; out[cur] = []
        elif cur is not None:
            out[cur].append(line)
    errs = [l for l in r.stderr.splitlines() if l.strip() and not l.startswith("debugfs ")]
    return out, errs


def listing(img, dirs):
    """{dir: [(name, is_dir)]} for each directory, from debugfs 'ls -p' (/inode/mode/uid/gid/name/size/)."""
    out, _ = debugfs(img, [f'ls -p "{d}"' for d in dirs])
    res = {}
    for d in dirs:
        items = []
        for line in out.get(f'ls -p "{d}"', []):
            f = line.split("/")
            if len(f) >= 7 and f[5] not in (".", ".."):
                items.append((f[5], int(f[2], 8) & 0o170000 == 0o040000))
        res[d] = items
    return res


def kind(img, path):
    out, _ = debugfs(img, [f'stat "{path}"'])
    text = "\n".join(next(iter(out.values()), []))
    m = re.search(r"Type: (\w+)", text)
    return m.group(1) if m else None


def tree(img, top):
    """All paths under top, deepest first, as (path, is_dir)."""
    found, level = [], [top]
    while level:
        found += [(d, True) for d in level]
        nxt = []
        for d, items in listing(img, level).items():
            for name, isdir in items:
                if isdir: nxt.append(f"{d}/{name}")
                else: found.append((f"{d}/{name}", False))
        level = nxt
    return sorted(found, key=lambda x: -x[0].count("/"))


def conf_keep():
    keep = {}
    for line in open(CONF):
        f = line.split()
        if f[:1] == ["keep"] and f[1].startswith("/system/"):
            keep["/" + f[1][len("/system/"):]] = set(f[2:])
    return keep


def kept():
    keep = conf_keep()
    for d, names in KEEP_TOO.items():
        keep.setdefault(d, set()).update(names)
    return keep


def needed(data):
    """DT_NEEDED names of a 32-bit ELF file, or None if it is not one."""
    if data[:4] != b"\x7fELF" or data[4] != 1: return None
    phoff, = struct.unpack_from("<I", data, 28); phn, = struct.unpack_from("<H", data, 44)
    loads, dyn = [], None
    for i in range(phn):
        t, off, va, pa, fs, ms, fl, al = struct.unpack_from("<8I", data, phoff + 32 * i)
        if t == 1: loads.append((va, off, fs))
        if t == 2: dyn = (off, fs)
    if not dyn: return []
    ents = [struct.unpack_from("<iI", data, dyn[0] + 8 * k) for k in range(dyn[1] // 8)]
    st = next((v for t, v in ents if t == 5), None)
    so = next((o + st - va for va, o, fs in loads if va <= st < va + fs), None)
    return [data[so + v:data.index(b"\0", so + v)].decode() for t, v in ents if t == 1]


def check(img):
    """Every ELF left in /bin and /lib finds its libraries; every /system path android.conf names exists."""
    problems = []
    tmpd = tempfile.mkdtemp()
    try:
        for d in ("bin", "lib"): debugfs(img, [f'rdump /{d} "{tmpd}"'])
        for root, _, files in os.walk(tmpd): os.chmod(root, 0o755)
        have = {"lib": set(os.listdir(f"{tmpd}/lib"))}
        sp = f"{tmpd}/lib/vndk-sp-28"
        have["sp"] = set(os.listdir(sp)) if os.path.isdir(sp) else set()
        for root, _, files in os.walk(tmpd):
            for f in files:
                p = os.path.join(root, f)
                if os.path.islink(p): continue
                os.chmod(p, 0o644)
                with open(p, "rb") as h: n = needed(h.read())
                for lib in n or []:
                    if lib not in have["lib"] and not ("vndk-sp-28" in root and lib in have["sp"]):
                        problems.append(f"{p[len(tmpd):]} needs {lib}, which is gone")
    finally:
        shutil.rmtree(tmpd, ignore_errors=True)
    paths = set()
    for line in open(CONF):
        f = line.split()
        if not f or f[0].startswith("#"): continue
        if f[0] in ("svc", "once", "off") and "--" in f: paths.add(f[f.index("--") + 1])
        elif f[0] == "bind" and len(f) > 2: paths.add(f[2])
        elif f[0] == "load": paths.add(f[1])
        elif f[0] == "env" and "=" in f[1] and f[1].split("=")[0].endswith("CLASSPATH"): paths.update(f[1].split("=", 1)[1].split(":"))
    paths = sorted(p for p in paths if p.startswith("/system/"))
    out, _ = debugfs(img, [f'stat "{p[7:]}"' for p in paths])
    for p in paths:
        if any("File not found" in l for l in out.get(f'stat "{p[7:]}"', ["File not found"])):
            problems.append(f"android.conf names {p}, which is gone")
    return problems, len(paths)


def fs_info(img):
    h = run(f"{E2}/dumpe2fs", "-h", img, ok=(0, 1))
    get = lambda k: int(re.search(rf"^{k}:\s+(\d+)", h, re.M).group(1))
    return get("Block count"), get("Block size"), get("Free blocks")


KEEP_CJK = "--keep-cjk" in sys.argv


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    src = os.path.abspath(args[0] if len(args) > 0 else os.path.join(HOME, "work/a9/work/raw.img"))
    out = os.path.abspath(args[1] if len(args) > 1 else os.path.join(HOME, "work/a9/slim/system9.img"))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    tmp = out + ".part"
    if os.path.exists(tmp): os.unlink(tmp)
    run("cp", "-c", src, tmp)                      # APFS clone: instant, no extra space until written
    blocks, bs, free = fs_info(tmp)
    print(f"source: {os.path.getsize(src)/1e6:.0f} MB image, {(blocks-free)*bs/1e6:.0f} MB used")

    keep, stays = kept(), {}
    targets = []
    for d, names in keep.items():
        have = listing(tmp, [d])[d]
        stays[d] = names & {n for n, _ in have}
        if names - stays[d]:
            print(f"  note: android.conf keeps {sorted(names - stays[d])} in /system{d}, not in this image")
        targets += [(f"{d}/{n}", isdir) for n, isdir in have if n not in names]
    for p in ALSO_DELETE:
        if KEEP_CJK and "CJK" in p: continue
        if any(c in p for c in "*?["):
            d, pat = p.rsplit("/", 1)
            hits = [(f"{d}/{n}", isdir) for n, isdir in listing(tmp, [d])[d] if fnmatch.fnmatch(n, pat)]
            targets += hits
            if not hits: print(f"  note: nothing matches {p}")
            continue
        k = kind(tmp, p)
        if k: targets.append((p, k == "directory"))
        else: print(f"  note: {p} not in this image")

    cmds = []
    for top, isdir in targets:
        for p, pd in (tree(tmp, top) if isdir else [(top, False)]):
            cmds.append(f'{"rmdir" if pd else "rm"} "{p}"')
    _, errs = debugfs(tmp, cmds, write=True)
    if errs: sys.exit("debugfs:\n" + "\n".join(errs[:20]))
    print(f"deleted {len(targets)} apps and folders ({sum(c.startswith('rm ') for c in cmds)} files)")

    run(f"{E2}/e2fsck", "-fy", tmp, ok=(0, 1))      # 1 = fixed counters: expected after debugfs deletes
    run(f"{E2}/resize2fs", "-M", tmp)
    # resize2fs -M stops far above what is used (here 1.25 GB for 0.7 GB), so squeeze further with -f.
    # Android mounts system read-only, so 2% headroom is plenty. If that fails, keep the -M result.
    blocks, bs, free = fs_info(tmp)
    tight = int((blocks - free) * 1.02) + 256
    if tight < blocks:
        backup = tmp + ".m"; run("cp", "-c", tmp, backup)
        r = subprocess.run([f"{E2}/resize2fs", "-f", tmp, str(tight)], capture_output=True)
        if r.returncode == 0 and subprocess.run([f"{E2}/e2fsck", "-fn", tmp], capture_output=True).returncode == 0:
            os.unlink(backup)
        else:
            os.replace(backup, tmp); print("  note: tight shrink failed, kept the resize2fs -M size")
    run(f"{E2}/e2fsck", "-fn", tmp)                 # must now be clean
    blocks, bs, free = fs_info(tmp)
    os.truncate(tmp, blocks * bs)
    for d, names in stays.items():                  # exactly the kept apps are left
        have = {n for n, _ in listing(tmp, [d])[d]}
        if have != names: sys.exit(f"/system{d} holds {sorted(have)}, expected {sorted(names)}")
    problems, nconf = check(tmp)
    if problems: sys.exit("not published, it would break:\n  " + "\n  ".join(problems[:30]))
    print(f"checked: every program and library still finds its libraries; all {nconf} system files android.conf names exist")
    os.replace(tmp, out)
    shown = conf_keep()
    for d, names in stays.items():
        if names - shown.get(d, set()):
            print(f"  in the image but hidden by android.conf, /system{d}: {' '.join(sorted(names - shown.get(d, set())))}")
    print(f"result: {out}\n        {os.path.getsize(out)/1e6:.0f} MB image, {(blocks-free)*bs/1e6:.0f} MB used, checked clean")


main()
