# Slim Android 9 for the Kobo: smaller image, more memory, faster start

Everything here is optional and separate from `work/a9/boot`. Nothing in that folder or on the
emulator in `device/` was changed. Each part was tested on a private copy of the emulator.

| File | What it does | How to use it |
|---|---|---|
| `system9.img` | Android 9 with unused parts removed: 638 MB, down from 1,573 MB | Copy it over `system9.img` while Android is stopped |
| `zram.sh` | Compressed swap in RAM | `sh zram.sh` just before `a9boot` |
| `a9boot_lmk.py` | Patches `a9boot.c`: a low-memory manager and a faster start | `python3 a9boot_lmk.py a9boot.c a9boot.c`, then compile |
| `tuning.conf` | Android settings for the Kobo | Append it to `android.conf` |
| `kobo-settings.sh` | Turns off animations; keeps at most 6 idle apps | Installed by `tuning.conf` |

## Measured on a private copy of the emulator
Both builds used the same snapshot of `work/a9/boot`. The original is the 1,573 MB image with today's
setup; the optimized build is everything in this folder. Times are seconds after a9boot starts.

| | Original | Optimized |
|---|---|---|
| Android begins (zygote starts) | 29.7 | 1.4 |
| "System now ready" | 69.9 | 36.5 |
| Boot completed | 113.3 | 76.8 |
| Home screen app started | 121.7 | 88.7 |
| First boot on a new data image: "System now ready" | 158.7 | 48.7 |
| Free memory (MemAvailable), lowest | 222 MB | 241 MB |
| Free memory at the end | 238 MB | 286 MB |
| Swap in use at the end (compressed in RAM) | none | 58 MB |
| Priority of the system process / app on screen | -100 / -100 | -800 / 0 |
| "Low on memory" warnings | 0 | 0 |

Emulator times are not Kobo times: the emulator's CPU is slower than the Kobo's, so most of the gain from
the one-pass process scan will be smaller on the device.

## system9.img: 638 MB, was 1,573 MB
Rebuild with `python3 bin/slim_system.py`, which takes a few seconds. It reads the `keep` lines in
`work/a9/boot/android.conf` at build time, so apps added there later are kept. It refuses to write an
image unless every program and library left in it still finds the libraries it needs, and every
`/system` file that `android.conf` names is still there.

Removed:
- Apps that `android.conf` hides anyway.
- Old library sets (vndk-26 and vndk-27; this build uses 28).
- Phone-radio libraries, the RenderScript compiler, LLVM, the `/xbin` debugging tools.
- Ringtones, alarm and notification sounds, the boot animation, and the CJK fonts. CJK text (Chinese, Japanese, Korean) shows as boxes. Rebuild with `--keep-cjk` to keep them.

Kept but hidden, for the Audible goal. Add a name to a `keep` line to show one; no rebuild needed:
- priv-app: SystemUI, TrebuchetQuickStep, DocumentsUI, DownloadProviderUi, StatementService, UserDictionaryProvider.
- app: Bluetooth, CaptivePortalLogin, Jelly (a browser, for Amazon sign-in), HTMLViewer.

Every remaining file is unchanged: same bytes, owner, mode, SELinux label and capabilities. The files
were deleted in place with debugfs, and e2fsck reports the image clean.

## Memory: zram.sh, the low-memory manager, tuning.conf
The Kobo has 449 MB of RAM. Its kernel has no low-memory killer, and every Android process ran at the
same priority, so when memory ran out Linux would most likely kill the Android system process itself.
- `zram.sh`: 192 MB of compressed swap using at most 80 MB of RAM. It also sets swappiness 100 and
  page-cluster 0, the values Android uses with zram. `sh zram.sh off` puts the Kobo's values back.
- `a9boot_lmk.py`: a9boot now does lmkd's job. It gives each process the priority Android asks for, so
  Linux would close an idle app, never the system or the app on screen. When memory runs low it closes
  the least important cached app.
- `tuning.conf`: no per-app memory groups (the Kobo's kernel has no memcg), no OTA compiling, and runs
  `kobo-settings.sh`. That script turns off animations (each frame is a slow e-ink refresh) and keeps
  at most 6 idle apps cached, down from 32.

## Faster start
- **App pause in one pass** (`a9boot_lmk.py`). a9boot found the Kobo's reading app by trying every
  process number from 2 to 99,999, twice: 200,000 file opens. That took 17 to 25 seconds on the
  emulator before Android began. It now reads the list of running processes once.
- **Both CPU cores** (`tuning.conf`). The Kobo's kernel switches the second core off when idle. On the
  emulator it never switched it back on under load, so Android started on one core. `tuning.conf`
  turns it on while Android runs, and a9boot switches it back on stop.
- **No boot-image copy** (`tuning.conf`, `-Xnorelocate`). Android copied and patched its boot image
  into `/data` on first boot, then re-checked that copy with patchoat on every boot. It now uses the
  copy in `/system` as it is. ART still runs a quick check, which logs `Failed execv(.../patchoat
  ... --verify)` because there is no copy to check. That line is expected.

## Bigger idea: pause Android instead of quitting it
Pausing Android when you go back to the Kobo's reading app, instead of stopping it, would make coming
back take about a second instead of a full boot. A sandbox test checked the core of it: every Android
process (20) was paused for 60 seconds while the Kobo's reading app ran, then resumed.
- Android's settings service answered 0.56 s after resuming (0.9 s before the pause).
- All 20 processes were still running 30 seconds later, with no new crashes from the pause.

Doing this for real needs changes to `work/a9/boot`, which belongs to the other session:
- a9boot: pause and resume commands; resuming pauses the reading app again.
- a9touch: let go of the touchscreen while paused. It takes it exclusively (EVIOCGRAB), so the
  reading app would get no touches.
- a9screen: redraw the whole screen on resume.
- USB: the reading app's USB-storage mode unmounts the onboard partition, which holds the Android images.
  Android must be stopped, not paused, before that happens.
