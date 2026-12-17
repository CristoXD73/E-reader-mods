# Overnight work, started 2026-12-13 23:40

The user went to sleep. Asked for: get books playing, then make Audible fast ("so slow it's unusable"), keep testing until it runs
flawlessly and is ready for the real Kobo. A timer in this session wakes Claude every half hour (after a usage limit too).

Limits: simulator only, the real Kobo stays untouched, no downloads, nothing bought or changed in the Audible account, short playback
tests (they move the user's real place in a book), never copy kobo.img or print login details, other Claude's simulators left alone.

## State
- [x] Loading animation is in and plays from the start until Audible shows (filmed: no black gap). Audible opens by itself, still signed in.
- [x] Decoder starter: work/a9/boot/kobocodec.c (runs from /data/kobo, not /vendor)
- [x] Sound output: kobohal.c (driver) -> kobosound.c (passes it on) -> bin/sound on the Mac (`bin/sound --mute` only measures; nothing is stored)
- [x] An Audible preview plays (00:00): AAC decoder, steady sound, 6 gaps at the start
- [x] One of the user's books plays: The 50th Law, chapter 2, 1.2x, licence accepted by Audible's own module. Position put back 30 s. Audible starts a download by itself when you press play (cancelled). Look before every tap: the list reorders.
- [x] Biggest slowness found: two screen-sized colour fades = 93% of the main thread. Shortcut in kobogfx.c (flat stripes).
      Audible start: main thread 109 s -> 29 s of CPU, no more "isn't responding". Tools: bin/bootwatch, bin/act, work/a9/tools/trace.py
- [x] Measured. The simulator does app code about as fast as a Cortex-A53 (estimate), but system calls and new memory pages 15-20x slower
      (work/a9/tools/speed.c), so the real Kobo should feel faster than the simulator.
- [x] Fixes so far (all in work/a9/boot): code prepared for what the user really uses (bin/prepare-audible: odex 2.8 -> 12.6 MB); loop disks read
      directly (a9boot.c, no double caching); Audible's statistics threads at nice 19 (`nice` lines in android.conf); a9screen draws only changed rows
      in strips and at most 15 pictures/s; tap sounds off; sound driver at 48 kHz (what Kobo's Bluetooth driver wants).
      After a second bin/prepare-audible + finer fade grid (00:28): Audible's first page 118 -> 76 s after a restart, first reaction to touches
      0.5-3.0 s right after starting, 0.5-1.9 s in the second round, no "isn't responding".
      bin/touchtest (00:24): first scroll 16.9 -> 1.3 s, second 7.0 -> 0.7 s, Library 16.4 -> 1.0 s, back to Home still 5.4 s.
- [x] Home was slow: memory, the tracker and lost settings, see below; prepare-audible and touchtest repeated
- [x] Wi-Fi name change works in the simulator (system9.img there now says wlan0; start-android.sh renames eth0). Bluetooth: kobosound-bt opens Kobo's own
      driver (needed libpthread loaded first). work/a9/tools/fakebt = stand-in headphones. Power menu > Power off stops Android cleanly, the reader comes back.
- [x] More memory headroom (heapmaxfree 8m): a third fewer clean-ups. Left alone 00:44-03:11: no crash, no "isn't responding".
- [x] Full power-off test no. 1 (03:17, bin/coldtest --bt): Audible's first page 72 s after starting Android, signed in, internet on wlan0, sound through
      Kobo's own Bluetooth driver into stand-in headphones. Two bugs found and fixed: start-android.sh tidied up too early; kobosound-bt span at 100%
      (accept4 always fails in Kobo's C library). Sound 52 s: worst hiccup 31 ms. Volume now 9 of 15 (was 5, very quiet; 9 is a guess).
- [x] Power button: book plays on with the screen off, wakes at once, no lock screen. New in a9boot.c: front light off while asleep (`light` lines),
      Android switches itself off after 30 min asleep without sound (`idleoff 30`; tested with 2) because it cannot deep-sleep this Kobo.
      Screen-off timeout 1 -> 10 min. NB: never read /sys/power/* in the simulator, it hangs the command line (it is a pretend folder).
- [x] Power-off test no. 2 (03:27): first page after 75 s.
- [x] BIGGEST FINDING (03:50): the real Kobo has ~100 MB less free memory than the simulator. With that taken away (work/a9/tools/hog) touches needed 7-17 s
      again. Fixes: start-android.sh now closes the reader instead of pausing it (Kobo restarts when Android is switched off), zram 256/110 MB,
      watermark_scale_factor 100, read-ahead 32 KB. bin/membench NAME = power-off start + 16 touches with 75 MB taken away:
      middle 1.3 s, worst 5.7 s, first page 79 s (before: 1.9 / 9.3 s; data read again 420 -> 110 MB).
- [x] a9touch understands both styles of touch driver (touchconv.h, 8 checks in work/a9/tools/touchtest.c), since the real panel's style is unknown.
- [x] Whole route as the user would do it: Kobo's menu > "Audible" > message > loading animation > Audible. Works.
- [x] Audible is really visible only ~25 s after Android says "Displayed". Cause: its main thread queues for locks its own background threads hold.
      Done: statistics threads back to normal priority (nice 19 had made it worse, "not responding" once); Android's runtime locks made private
      (libkobogfx.so, `syscall`; old one in build/libkobogfx-before-futex.so). From power-off it still takes ~105 s until Audible is visible.
- [x] Switching Android off: logs saved, restart asked for, forced after 40 s. The simulator cannot switch itself back on (no watchdog chip): UNTESTED on a Kobo.
- [x] android/kobo/ made by bin/make-kobo-package (README.md with install, use, undo). Without data9.img (sign-in): needs the user's yes.
- [x] build/bench3.sh: thread priorities (B) and no on-the-fly compiler (C) make no difference (opening again 38-39 s each): kept A.
- [x] 05:20 Android's start waited 18-30 s for a wallpaper that does not exist ("BOOT TIMEOUT"): config_checkWallpaperAtBoot set to false, 4 bytes 00 at
      0x4668f00 in system9.img (simulator done; package: bin/make-kobo-package must do it too). Also: Audible opened first, settings after; empty folder over the
      click sounds; LineageOS usage reports and TemporaryFileManager switched off (`pm disable`, kept in data9.img).
      Ready 52 -> 25 s, Audible visible 105 -> 86 s. Touches unchanged (middle 1.4 s, worst 8.4 s).
- [x] bin/prepare-audible again (65 s): Audible visible after 82 s, touches middle 1.0 s, worst 5.2 s (build/mb-prepared.txt).
- [x] Free preview 83 s with touches meanwhile (0.7-1.0 s): AudioFlinger 0 underruns, 0 delayed writes. Private locks do no harm to sound.
- [x] bin/make-kobo-package done with the 4 bytes
- [x] Last test with exactly the 21 package files (md5 equal): power-off start, visible after 89 s, touches 0.4-6.2 s, sound through Kobo's Bluetooth driver with the
      screen off and on, 0 underruns in Android, pause works.
- [x] 06:00 The quiet test found two faults. (1) Screen never went off: stay_on_while_plugged_in was 1 and an unreadable battery counts as "charging"; now 0.
      (2) Audible's tracker Kochava used 120% of one processor without end. Cause: Android's first settimeofday(NULL,tz) moves the Linux clock +8 h
      (warp_clock) until NTP; the tracker stored a time in the future (init.received_time_millis) and repeats a job until that time has passed.
      Fixed in a9boot.c (time and zone set together once); the stored future times moved back 8 h. Tracker now 0%.
- [x] 06:30 Screen fell asleep during the start (lock screen, 15 s): lock screen and ambient display off. a9boot knew only "Sleeping", not "Dozing"/"Going to
      sleep" (timer): light stayed on, switch-off would not have worked; fixed. kobo-settings.sh ran as user 1000: its settings were NEVER STORED; now root.
      bin/membench stored: Audible visible after 74 s, touches middle 0.8 s, worst 4.2 s, tracker 0%, no sleep.
- [x] 07:15 Acceptance test passed: play, screen off/on, pause; asleep after 10 min, Android switched itself off exactly 30 min later, logs saved, 0 crashes.
- [x] Copy live files to android/ again
- [x] NOTES.md: clock, tracker, settings as root, Dozing
- [x] 07:45 Pretend battery (57%, discharging; build/fakebat, test only, removed again): level and icon right, not "charging", plays with the screen off.
      Hiccups in fakebt that time (209) = the Mac napping (tools/metronome: the simulator itself up to 46 ms late; 0 hiccups while it runs). Android: 0 underruns.
- [x] Final android/kobo/: 21 files, all identical to the tested ones.
- [x] Summary for the morning, CronDelete e4035ea1

WAITING FOR THE USER: put it on the real Kobo? With the signed-in data9.img from the simulator, or sign in again on the Kobo.

## Daytime 2026-12-14
- [x] Mac sound player fixed (went silent after 7 s), the user heard the narrator.
- [x] Loading bar built and seen working (see NOTES.md). New a9boot + a9screen are in the simulator and work/a9/boot.
- [ ] Fair speed test with the Mac quiet: bin/menustart with the new files and with before-loadbar/ (was it the Mac only, or does the bar cost time?)
- [ ] Then: no "isn't responding" pop-up over Audible during the start; bin/make-kobo-package; copy to android/ (package and android/ still have the version WITHOUT the bar)

## Checked the other session's build (11:25)
- `work/a9/nap` (freeze instead of switch off, late System UI) works with the signed-in Audible after three fixes: `work/a9/nap-fixed`, see its README.md (times, faults). NOT installed, waiting for the user's yes.
- Fair speed test done: the loading bar costs nothing (102/102 s with, 105/107 s without).
- `SNAP=1 kobosim start` = throwaway start. android/kobo (package for the real Kobo) still has neither the bar nor the nap.
- Next: "Audible isn't responding" during the start (about 1 start in 4), then install, package, md5.

## Covers on the REAL Kobo (11:37, asked by the user)
- 1984: only the 3 pictures in .kobo-images/242/226 replaced (changing the epub itself makes the reader forget the place in the book, seen in the simulator). Between Two Fires: cover inside the epub + pictures in 210/35.
- Originals: kobo-backup-2026-12-14-covers/. The simulator's own library was not changed.

## nap-fixed INSTALLED in the main simulator (11:55, user's yes)
- Old files: work/a9/boot/before-nap/ (project) and before-nap/simulator/ (what was in the simulator, with the old menu file). Going back: push those, menu file to .adds/nm/audible, and in Android `pm enable com.android.systemui` (the new version switches it off during the start).
- New on top: start-android.sh tells about the 15 extra seconds of the first start (swap file); the menu is quiet otherwise. work/a9/boot/audible.nm is the menu file.
- Menu start: 94 s including the swap file, 0 ANR. Nap/wake twice: fine, also while playing.
- android/kobo (package, NOT on the real Kobo) rebuilt: 23 files identical with the simulator, with loading bar and nap, without data9.img.
- Open: "Audible isn't responding" during some starts; long naps; USB during a nap; everything on the real Kobo.

## Audible is ON THE REAL KOBO (12:07, user's yes, with the sign-in). Not started there yet.
- .adds/android9 (23 package files + data9.img from the simulator, all verified), button .adds/nm/audible. The old test system9.img (1.5 GB) was replaced; small files and menu backed up in kobo-backup-2026-12-14-before-audible/.
- Taking it off: delete .adds/nm/audible (button) and .adds/android9; the first start also makes /.a9swap (512 MB) on the system part.
- start-android.sh now saves last-start.log + last-android.log.gz every 20 s during the start, at each nap and at the end (with the freeze build it was never saved). The log can hold account details: do not send on.

## FIRST RUN ON THE REAL KOBO (12:08) and the touch fix (12:25)
- Log: build/real1/. Start to Audible visible 20.7 s (simulator ~90 s), 0 ANR, 0 crashes, nearly idle after 52 s. User: taps on Library and Play did nothing for 10 s.
- Cause: NOT speed. Kobo's kernel (CONFIG ..CYTTSP5_MT_A, source cyttsp5_mta.c / _mt_common.c) sends id, distance, x, y, pressure, then width, MT; finger up = BTN_TOUCH 0. touchconv.h took
  width 0 for "finger lifted" and dropped the whole touch. Reproduced in the simulator with work/a9/tools/fakepanel (width 0): old a9touch 2 exact taps on Library = nothing, new = opens.
  (That the real panel reports width 0 is inferred; the next log has the first 3 touches raw: "touch: raw ...".)
- Fix: while BTN_TOUCH is 1, width / pressure 0 mean nothing; if no finger is listed, plain ABS_X / ABS_Y are used. 13 checks in work/a9/tools/touchtest.c. KOReader uses the same turn (x/y swapped, x mirrored).
- New in the log: "touch: touch N lifted at", "screen: touch N: first change after X ms" = real reaction times (first 60).
- On the real Kobo and in the main simulator: a9touch + a9screen replaced. Old ones: kobo-backup-2026-12-14-before-touchfix/ and work/a9/boot/before-touchfix/.
- Simulator, full start, width 0: first tap 7.9 s, second 3.0 s (8 s after the bar appeared, still busy). Next: read the real reaction times, then speed that up.

## Second run on the real Kobo (12:33): taps work. Then Wi-Fi, headphones, reopening (13:08)
- Log build/real2/: raw touches show width (30=) 0, so the touch diagnosis is CONFIRMED. Reaction 82-304 ms. 0 crashes. User: "it worked and pretty well, its pretty fast".
- No Wi-Fi: last-start.log "Wi-Fi is off". Kobo's reader had switched it off (power saving) and was then paused. Now: menu button = carrier check, else nickel_wifi:autoconnect; start-android.sh
  waits (15 s at a start, 12 s at a waking) for link + address before the reader is paused. Second tap while waiting: "already on its way". Only the reader may load the radio drivers
  (anything else: kernel crash, see kobo.koplugin's notes on MTK).
- Headphones: headphones.sh (D-Bus to com.kobo.mtk.bluedroid): switches on, connects the PAIRED ones, keeps trying, switches off again at a nap if it had switched on. Tested with the real
  service (no chip) and a stand-in dbus-send; NOT yet on real headphones. Log lines "headphones: ..." in last-start.log.
- Audible gone (native crash in VectorDrawable::Tree::draw seen once after a nap; or Back on its first page) = Android's empty black page. Now a9screen writes /dev/a9empty and kobo-settings.sh opens it again.
- OPEN, rare (1 of all starts so far): Android 9 deadlock at 36% (PhoneWindowManager.mLock against WindowHashMap, "Keyguard drawn timeout"); its watchdog restarts it, about 90 s lost.
- Everything on the real Kobo and in the main simulator. Old files: kobo-backup-2026-12-14-before-wifi/, work/a9/boot/before-wifi/.

## Clean-up on the real Kobo (user's request, 13:30)
- Library showed Cobalt's license files, README, wallpapers and log as books: Kobo lists every .txt/.jpg, hidden folders too. Added to "Kobo eReader.conf" [FeatureSettings]:
  ExcludeSyncFolders=(\\.(?!kobo|adobe).+|([^.][^/]*/)+\\..+)   (tested in the simulator: gone after the next USB unplug, reading places kept)
- Cobalt's log kobod.txt moved to .adds/; .adds/cobalt-launch.sh now points start.sh there at every start (survives Cobalt updates).
- Menu: "Android hello", "Android result", "Android check" removed, with their files. Left: Audible, Cobalt, the screen saver entries.
- Undo: kobo-backup-2026-12-14-before-cleanup/.

## "No internet connection" in Discover although Wi-Fi is on (real Kobo, 14 Dec afternoon): two causes, both mine
1. After a nap the reader had no address: Android's netd removes the Kobo's address, dhcpcd (stopped meanwhile) notices at SIGCONT, drops the lease, routes and resolv.conf and stays there.
   Now start-android.sh asks for a new login (dhcpcd -n) until the main table has a default route; only when the link is up. And at waking `ip -4 addr flush`: otherwise Android misses
   the change and Audible is offline. Simulator (dhcpcd started by hand, /tmp/simwifi): books / Audible / books all online. Log: "nap: the reader has internet again (check N)".
2. The update block pointed at 127.0.0.1:9, but the reader's internet test (CheckConnectivityCommand) IS the update check. Now the real server with version 9.9.99999: answers UpgradeType 0.
   A dot in the last path part gives HTTP 404, so the Kobo's version goes behind ?v=. Not proven which of the two the user ran into.
- Library card (Ottawa, OverDrive) linked to the Kobo account on kobo.com. Kobo says managing cards on the reader needs software 6.0; borrow in Libby, books sync.

## Second Kobo (not the user's own; 4.46, id hash 327337): got Audible WITH the user's sign-in (the user asked in chat), Crossword, Flashcards, Cobalt starter
- Copied 14 Dec afternoon with the start-android.sh from BEFORE the repair above: **still has to get the new start-android.sh**. No update block there. Backup: kobo-backup-2026-12-14-second-kobo/.

## Leaving Audible: "isn't seamless" (real Kobo, 14 Dec evening) + the farewell (the user's character falls on his face and loses his cigarette)
- Was: nothing on the screen for seconds after the Home tap (a9boot froze Android first; Audible pausing a book: up to 3 s more), then the reader with nearly all of its memory in
  the swap file. And a9touch let go of the panel BEFORE the reader was back: taps made meanwhile went to the reader; half a touch (down without up) made it deaf to every tap after it.
- Now: Home tap > a9touch SIGUSR2 > a9boot: a9screen stops drawing (SIGUSR2; SIGWINCH = draw again), the farewell starts (bye.h, a child that waits locked in memory since the start);
  meanwhile a9touch pauses the book, SIGUSR1 > freeze Android, fetch the reader's swapped pages (warm(), 4 children, reads /proc/PID/mem), then the reader's picture and SIGCONT.
  He lies there seeing stars (frames 15-22 repeat) until all that is done, at least 20 frames.
- Both signals can be waiting at once, and Linux hands over USR1 first: a9boot collects them and then does bye_start before nap_in.
- Audible's picture for waking up = a9screen's own canvas, now in /dev/.a9pic (tmpfs), no copy. Copying it at the tap cost 1.9 s (memory is full), writing android.raw 2.4 s.
- evdev: a9boot opens panel and buttons once, a9touch inherits the same open files (600 + number). The claim (EVIOCGRAB) belongs to the open file, so no gap. hold(0) waits until no finger is down.
- start-android.sh: the big tidying up (swapoff zram, squeeze) 12 s after the nap instead of 3 s: it was in the way of the first taps.
- Art: work/a9/bye/ (fall.py poses, seq.py timeline, pack.py > ../boot/bye_data.h and bye.gif). Old programs: work/a9/boot/before-bye/.
- Simulator: tapping "My Books" at the bottom does nothing there, with or without Android; test with opening a book.

## Dev link: driving the real Kobo from the Mac over the cable (16 Dec)
- `bin/kobo` (Mac) talks to `work/a9/dev/a9dev` (Kobo) over a USB serial port (CDC-ACM; the Kobo kernel has no ECM/NCM, and macOS needs no driver for ACM). Commands: status, sh, push, pull, screenshot, tap, swipe, power, log [-f], android start|stop|restart|nap|wake|state, deploy (changed files from work/a9/boot, then restarts Android), install, off. `KOBO_PORT=sim` drives the simulator instead (kobosim has a third virtio port for this; run `/tmp/a9dev serve /dev/vport0p3` in it).
- On the Kobo it is switched on by hand: menu > "Dev link" (NickelMenu file .adds/nm/devlink; delete it to remove the button). Nothing starts by itself. Off: tap again, `bin/kobo off`, or a restart.
- While on, it covers /usr/local/Kobo/udev/usb (bind mount in /tmp, gone at restart) with a wrapper: "Connect" (USB disk) still works; the link lets go of the cable while the Kobo is a disk and takes it back after eject.
- Its log: /tmp/a9dev.log, copied to .adds/a9dev/log.txt so it can be read in USB disk mode when the link itself fails.
- First try on the real Kobo: NickelMenu said "could not run process: timed out" (its limit was 3 s; the first version could wait longer). Second version: switching on takes <1 s, the menu waits 8 s, and the pop-up shows the last log lines.
- Simulator checks passed: sh with exit codes, 3 MB push/pull checked by md5, screenshot, taps and swipes in the real panel's format (checked through a9touch's converter), Ctrl-C stops a command, timeouts, on/off twice with nothing left behind.
- Real Kobo, 16 Dec evening, all through the link: start (Audible up), restart, stop, power key, and the exit with the farewell: farewell over 2.70 s after the tap, reader back 2.99 s after the tap (first real-Kobo confirmation of the farewell).
- Found and fixed: `kobo android stop` only waited for a9boot's pid file, but start-android.sh tidies up after that (Wi-Fi back to the reader, zram/swap off, sound helper killed). A start during the tidying lost its swap file and sound helper. Stop now waits for "Android stopped." in the log and the log save.
- Found and fixed: the real touch panel also claims KEY_POWER; `a9dev key power` picked it and the reader ignored the press. It now skips touch devices and uses bd71828-pwrkey.
- Never read /tmp/nickel-hardware-status: it is a FIFO the reader listens on (a read blocks and steals its messages).
- Seen: after Android had run for ~6 minutes (a stop, not the nap), the reader came back and went straight to its sleep screen. Likely its auto-sleep timer: taps in Android never reach it. Not fixed yet; the same may happen after a long Audible session with the normal Home-button exit.
