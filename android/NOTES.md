# Full Android 9 in the simulator: where it stands

Live sources are in `work/a9/boot/` (this `android/` folder is a copy made at save time).
Run from the project folder: `X="fstab.kobo libkobogfx.so libGLES_android.so a9touch kobo_hardware.xml keystore.patched zram.sh" bash work/a9/boot/run.sh 56`,
then `bash build/state.sh` (log digest + screenshot in `build/now.png`).
Send a command into the running Android: `bin/a9 'am start -n com.android.settings/.Settings'`.
Tap the simulated screen: `python3 bin/kobosim tap X Y` (Android screen pixels, 1072x1448 upright).

## How Android draws without a graphics chip
- `ro.kernel.qemu=1` + `qemu.gles=0`: apps skip hardware drawing and draw with the CPU into window buffers.
- `koboegl.c` -> `/vendor/lib/egl/libGLES_swiftshader.so`: a "driver" that answers no to everything. Android
  insists on loading one at app start ("EGL Init"); without it every app aborted.
- `kobogfx.c` -> `/data/kobo/libkobogfx.so`, loaded into every Android process with `LD_PRELOAD`
  (/data is one of the few places Android's library rules allow). Replaces GraphicBufferMapper and
  GraphicBufferAllocator: a window buffer is one memfd + ints `KOBO, size, stride, format`.
  No C library inside: raw system calls only, nothing exported but the 21 replaced functions.
- `a9screen.c` (stands in for SurfaceFlinger): window picture queues (IGraphicBufferProducer codes 1-24,
  checked against libgui's own table), window positions/order/visibility from setTransactionState,
  stacks the windows (parents, relative layers, crop, alpha, colour layers) onto a white page,
  copies only changed pixels to the Kobo screen and asks the e-ink for a partial refresh (25/s at most).

## Fixed this session
- Thread priority (SecurityException): `setrlimit(RLIMIT_NICE, 40)` in a9boot, as Android's init does.
- Touch: a9boot makes `/dev/input/event*` inside Android's root. The Kobo panel is mounted sideways and
  only sends finger positions, so `a9touch.c` (started by a9boot as service `touch`) grabs the panel,
  turns X/Y upright (Android x = 1071 - panel y, Android y = panel x), adds the touch-down button Android
  needs, and offers it as a new device "Kobo touch screen (Android)". Its device file is created already
  owned by group input, or Android tries to open it too early and gives up (Permission denied).
  Tested: tapping "Display" in Settings opens the Display page.
- Settings crashed with no OpenGL driver: Android's loader looks for the name `libGLES_swiftshader.so`.
- Settings crashed asking whether Wi-Fi hotspot is on: `wifi.xml` declares a Wi-Fi feature, so the
  Wi-Fi service starts (there is no Wi-Fi chip in the simulator yet; the real Kobo has one).
- Key storage: Wi-Fi saves its settings with a key from the key store, and the old do-nothing stand-in
  crashed the whole system. Now the real `keystore` runs with Google's built-in software key engine.
  Android 9's keystore refuses to start unless there is a hardware key engine, so `keystore.patched`
  (18 bytes changed at 0x24cbe, bound over /system/bin/keystore) skips straight to "use the software one
  for everything". Make it again: `work/a9/ks/` has the original and `python3 work/a9/ks/patch.py keystore keystore.patched`.
- "About phone" needs LineageParts (now kept).
- WebView relro folder owner 1037.

## No graphics chip: what still breaks
Normal app windows draw with the CPU (`ro.kernel.qemu=1`, `qemu.gles=0`). Three Android features ignore
that and always ask the graphics chip; with our "no" driver, Android's drawing thread aborts the app
("Failed to choose config, error = EGL_NOT_INITIALIZED", RenderThread, SIGABRT):
- `Surface.lockHardwareCanvas()`: System UI's wallpaper (ImageWallpaper). Turned off with
  `pm disable com.android.systemui/.ImageWallpaper` (stored in data9.img). A wallpaper is useless on e-ink.
- `Bitmap.createBitmap(Picture)` and other "hardware bitmaps": Trebuchet (the home screen) makes every icon
  this way, so it cannot run. Removed from the keep list and `pm disable com.android.launcher3`.
- Hardware bitmaps from `Bitmap.copy(HARDWARE)`, BitmapFactory/ImageDecoder with config HARDWARE (System UI
  does this; image libraries such as Glide may too): FIXED. libkobogfx replaces
  `android::Bitmap::allocateHardwareBitmap(SkBitmap&)` and returns a normal heap Bitmap with the same pixels
  (finds libhwui's functions with dlsym when first used). Build: `bash work/a9/boot/build-kobogfx.sh`.
- Still not covered: `Bitmap.createBitmap(Picture)` (goes through ThreadedRenderer.createHardwareBitmap).
- The root cause of most of it: Android's EGL loader sets `qemu.gles=2` by itself when /vendor/lib/egl
  exists, which makes every app started afterwards use the chip. a9boot now refuses to change qemu.gles,
  and the no-driver EGL is installed as both libGLES_android.so (used when qemu.gles=0) and
  libGLES_swiftshader.so.
- System UI's bars are hidden while the black FallbackHome is in front (it asks for full screen); they show
  with any normal app. Back button tested: Display -> Back returns to Settings.

## Other things learned
- Android grants default permissions only on its first start. After adding an app to the keep list,
  change `fingerprint="..."` in /data/system/users/0/runtime-permissions.xml so it grants them again.
- `kobo_hardware.xml` tells Android what the Kobo has (touch screen, sound out, Wi-Fi, home screen,
  widgets, keyboard input), normally a phone maker's handheld_core_hardware.xml. Without it the widget
  service does not start.
- zram (`zram.sh`, 192 MB compressed swap, at most 80 MB real memory) now runs before a9boot.
- `pm disable` settings are saved about 10 s later; restarting Android sooner loses them.
- Window list of the screen program: `kill -USR1` the plain `a9screen` process, read /data/system/a9layers.txt.

## Stand-ins, not real
Sound, sound policy, sound trigger, low-memory handling. (Key storage is real now, software only.) No Wi-Fi or Bluetooth chip
(and `ro.kernel.qemu=1` makes Android skip its Bluetooth service: revisit before Bluetooth audio).
The simulator shows about 100 MB more free memory than the real Kobo.

## Merged build (both sessions' work, plus internet and storage), evening of 2026-12-13
- `work/a9/boot` now includes everything from `work/a9/slim`: slim system9.img, zram.sh, the low-memory manager
  (a9boot_lmk.py, already applied to a9boot.c), tuning.conf (already in android.conf), kobo-settings.sh.
  Before the merge: `work/a9/boot/before-merge/`. "System now ready" at 28 s in the simulator (was 70 s).
- Restart Android and wait until it is up: `bin/restart-android [FILES]` (copies a9boot, android.conf and FILES first).
- The simulator's real disk used to be in an earlier session's temporary folder. It is now `device/kobo.img` (Audible
  installed). Backup from before the merge: `device/kobo-audible-before-merge.img`. `kobo-old-no-audible.img` is stale.
- Internet: the simulator has a network card, eth0 (virtio_net in simdrv.ko, QEMU user networking). It stays off for the
  Kobo reader; `write /sys/class/net/eth0/flags` in android.conf turns it on, and a9boot turns it off on stop.
  Android's Ethernet service uses it (feature `android.hardware.ethernet`). The real Kobo needs its Wi-Fi chip instead.
- Storage: StorageManagerService never spoke to vold because `storaged` was missing (log: "storaged not found").
  Kobo's kernel has sdcardfs. a9boot now marks its mounts shared, as Android's init does, so apps see /storage.
- Web pages inside apps: the engine crashed looking for a graphics chip ("Chrome_InProcGp" SIGSEGV).
  Flags in `webview-command-line`.
- App folders on /sdcard belonged to root ("Permission denied" in Audible's own folder): Android's PackageManager tells
  sdcardfs which app owns which folder through configfs. a9boot now mounts it at /config. Check:
  `cat /config/sdcardfs/com.audible.application/appid` must answer 10010.
- /storage is a slave copy of /mnt/runtime/default (a9boot), so vold and the services see the same storage as the apps.
  `bin/a9` looks from outside that view: `ls /sdcard` fails there although apps have it. Look through /proc/PID/root.
- Audible crashed on its country screen: `CanvasJNI::save`, null pointer. Jetpack Compose draws into an empty Canvas that
  claims to be hardware accelerated. libkobogfx now steps in front of `jniRegisterNativeMethods` and puts a check before
  every Canvas function: empty canvas = do nothing. Functions that answer yes/no must
  answer yes there (0 from nRestore made Java throw "Underflow in restore"). Works: the country list draws.
- Audible opens slowly because Android checks its code at every start. Audible's startup list (primary.prof) only exists
  after its first run, so prepare it again afterwards: `cmd package compile -m speed-profile -f com.audible.application`
  (app closed). A full `-m speed` compile fails: Android stops it after 9 minutes (found by the other session).
  Done here: welcome screen in about 25 s (first window 10 s). `bin/open-audible` opens it; right after boot_completed
  `am start` says "does not exist" for a few seconds (storage still locked), so the script retries.
- Web pages (Amazon's sign-in page): `--disable-gpu*` flags make WebView 77 kill itself (bad message 168 -> deliberate
  crash, SIGBUS at a bkpt). libGLES_android.so (koboegl.c) is now a pretend OpenGL ES 2.0 chip that accepts everything
  and draws nothing; pages are painted by the processor. qemu.gles=0 keeps Android itself away from it. Works.
- Typing: Kobo's paused reader claims the virtual keyboard. After every Android start run `bin/android-keyboard`, then
  `bin/type` (hidden typing from a terminal) or type in the simulator window. Click the box first and wait for Android's
  own keyboard to open, or the first letters are lost. Needs `show_ime_with_hard_keyboard 1` (set, kept in /data).
- QR / phone-code sign-in: not possible with this app. Amazon's library still has WITH_LINK_CODE, but the half that asks
  Amazon for a code was removed from this build. Logins are never copied in from a browser; the user signs in on the
  app's own screen and types it themselves.
- Audible 26.49.03: installs (about 3 minutes of compiling), opens, reaches its welcome screen (FtueExperienceActivity).
  Region is set to Canada (locale en-CA). The app has no QR sign-in: only an Amazon account or Audible username.
  No Widevine here ("UnsupportedDrmException for Widevine"): watch for this when playing a book.

## Signed in and the player, 2026-12-13 23:30
- The user signed in to Audible.ca on the app's own page. Home, covers and the real library load.
  `device/kobo.img` now holds that login: do not copy, share or upload it. Test copies: use
  `device/kobo-audible-before-merge.img` (no login). Never print account details or tokens from the log.
- Book protection: Audible brings its own Widevine L3 module (libs inside the app, files/cdm). It set itself up and made
  a licence request for a book; Android's missing Widevine does not matter so far. Not proven yet: a licence being used.
- Playing a book stops with AP-4190: "cannot get MediaCodecList". Android 9 expects a vendor program
  (android.hardware.media.omx@1.0: IOmx + IOmxStore) to run the decoders, and the Kobo has none. The decoders are in the system image
  (libstagefright_omx.so, libstagefright_soft_aacdec.so). Needed: a small launcher, its line in manifest.xml, media_codecs.xml.
- After that: audioserver is off (`off audioserver`) and needs a sound output. The Kobo has no speaker, only Bluetooth.
- Opening the library for the first time is heavy: "Audible isn't responding" twice in the simulator; Wait is enough.
- Playing moves the user's real place in a book (Musashi was at 97234673 ms). Use short tests.

## Sound, speed and the real Kobo, 2026-12-14 (night)
- Tools (`bin/`): `coldtest` (power-off start; `HOG=75` = as little memory as the real Kobo, `--bt` = sound through Kobo's Bluetooth driver into
  stand-in headphones), `membench NAME` (start + 16 touches), `launchbench NAME` (start + opening Audible 4 times), `launchprof`, `touchtest`,
  `make-kobo-package`. Always measure with HOG=75: without it everything looks 2 to 5 times better than it will be. Results differ by about 20%
  from run to run, so one run proves nothing.
- Sound: audioserver -> audio.primary.default.so (kobohal) -> socket `@kobo-sound` -> `kobosound` (simulator) or `kobosound-bt` (real Kobo; outside
  Android, uses Kobo's own /usr/lib/libaudio.a2dp.default.so). That driver needs libpthread loaded first; accept4 always fails in Kobo's C library.
- Memory is what makes it slow. start-android.sh closes Kobo's reader (about 190 MB) and restarts the Kobo afterwards.
- "first picture ... MainNavigationActivity" in the log is when Audible is really visible. Android's own "Displayed" comes up to 25 s too early.
- Low priority is dangerous for anything that shares a lock with the screen. Audible's statistics threads at nice 19 blocked the main thread for 8 s
  ("not responding").
- Android 9's runtime uses shared futexes; on this 32-bit kernel each takes mmap_sem (get_user_pages). libkobogfx.so now replaces `syscall` and marks
  futexes from libart as private. Seen with tools/lockwatch (what the others do while the main thread queues) and tools/mainwatch (second by second).
- Restart: on the real Kobo `reboot` asks busybox init; after 40 s start-android.sh forces it. In the simulator the processor stops there for good
  (no watchdog chip): `kobosim stop; kobosim start`.
- Never read /sys/power/* in the simulator: pretend folder, the command line hangs.
- "BOOT TIMEOUT: forcing display enabled" (WindowManager): Android waited 30 s for a wallpaper window, because ImageWallpaper is disabled. Fixed by
  config_checkWallpaperAtBoot=false in framework-res: 4 bytes 00 at 0x4668f00 in system9.img (wlan0 for the Ethernet service: 0x29eec24).
  bin/make-kobo-package makes both changes in a copy of work/a9/slim/system9.img; that original is unchanged.
- kobo-settings.sh opens Audible first and applies the settings a minute later (they are kept in data9.img anyway).
- Disabled in data9.img with `pm disable`: ImageWallpaper, LineageOS usage reports (ReportingServiceManager, StatsUploadJobService), TemporaryFileManager.
- Tried, no difference: thread priorities of the compiler and clean-up threads, no on-the-fly compiler (JIT). While opening, Audible's own background
  threads use 27 of 33 s of processor time; its screen needs only 5.5 s. What is left is Audible itself.
- bin/prepare-audible again after using new parts of the app (65 s): measurably faster.
- Last numbers, real-Kobo memory, from power-off: Android ready 25 s (was 52), Audible visible 82-89 s (was 105), touches middle 1.0 s, worst 5-6 s.
- The "gaps" of bin/sound and fakebt count late arrivals in the simulator. The real check is `dumpsys media.audio_flinger`: underruns, "Delayed writes".

### Found by leaving it alone (06:00 to 07:15)
- CLOCK. The first settimeofday(NULL, tz) after Linux starts moves the clock by the time zone (warp_clock: "the clock chip runs on local time"). Android does
  that: +8 h for Vancouver until the internet time arrives. a9boot.c now sets time and zone together once, before Android. Raw call 79: musl drops the zone.
- TRACKER. Kochava inside Audible stored such a future time (init.received_time_millis) and repeated JobGoogleAdvertisingId without a pause until the clock had
  caught up: 120% of one processor for hours. If Audible is ever slow and warm again: `sh /tmp/kt.sh` (build/kt.sh) shows its share; compare the
  *_time_millis in shared_prefs/com.kochava.tracker.tracker.profile*.xml with the time now.
- SETTINGS. `settings put` from uid 1000 works until the next start but is never stored (no package name). kobo-settings.sh must run as root.
- SLEEP. Timer: "Going to sleep", "Dozing..."; power button: "Sleeping". a9boot listens for all three (front light, switch-off after 30 min).
  Off: lock screen (its 15 s timer put the screen to sleep during the start), ambient display (doze_enabled), stay_on_while_plugged_in
  (a battery Android cannot read counts as "charging").
- Numbers after this, real-Kobo memory, from power-off: Audible visible 74-78 s, touches middle 0.8 s, worst 4.2 s (the first return to Home).

### Run for the user, 2026-12-14 08:24 (menu button, window open, real-Kobo memory)
- Audible visible 98 s after the tap (Android's own clock 94.9 s; the tests gave 73-78 s; cause of the difference not looked for yet). Touches 0.6-3.0 s, first Play 7.6 s.
- "I only heard This is Audible": bin/sound (the Mac's listening tool, not the Kobo part) used an AudioQueue. Fed just in time, one late moment makes it drop
  everything after that as too late: real output level 0 from second 7 on. Now AVAudioEngine with its own 0.3 s reserve (window/sound.swift; old: before-merge/sound-v1.swift).
  Proof per second in build/sound.log: "peak from the Kobo" and "out of the Mac". 69.7 s preview: 0 hiccups. ALWAYS look at "out of the Mac", loudness alone is only what arrived.

### Loading bar (2026-12-14)
- "LOADING ANDROID" + bar + percent above the walking character: loadbar.h (drawn in the splash thread, own small screen box, A2), loadbar_data.h (made by work/a9/loadbar/make.py),
  steps.h (real steps with their percent; a9boot finds them in Android's log and writes /dev/a9status, a9screen reads it). Between steps it moves at the measured speed but never
  passes a step that has not happened; at most 99% until Audible is on the screen. "boot: step N%" in a9boot.log gives the times, for tuning on the real Kobo.
- Old files: work/a9/boot/before-loadbar/. bin/menustart NAME [--now] = start from Kobo's menu, like the user. Kobo's own "Critical Error" pop-up can cover the menu: close with X.
- Measured 2026-12-14 08:24-08:55: 98, 111, >140, 157 s. NOT comparable: another session's simulator used 0.4-1.6 cores at least from 08:41 on (the Mac has 2 fast ones).
  Overload also gives "System UI / Audible isn't responding" pop-ups (broadcast TIME_TICK 10 s, JobInfoSchedulerService 20 s).
