# Faster Audible: nap + late System UI (2026-12-14)
NOT installed. `boot/` holds the changed files; they replace the ones with the same name in `work/a9/boot/` (which was unchanged since 08:50 when this was made) and in `.adds/android9/` on the Kobo.

1. NAP. Home button, or 30 min asleep without sound: Android is frozen (freezer cgroup), its memory goes to a 512 MB swap file `/.a9swap`, Kobo's reader comes back. "Audible" in Kobo's menu thaws it.
   `start-android.sh --close` = old way. The round Home button no longer opens Android's own home screen. Full start still needed after a Kobo restart, an empty battery or USB storage (that ends Android).
2. LATE SYSTEM UI. `late com.android.systemui` in android.conf: off during the start, kobo-settings.sh switches it on when Audible shows (2 min at the latest). Remove that line = old way.
   The empty process Android makes at the start must be killed first, else it crashes ("Can't create handler").
3. The reader is paused, not closed: preparation under 1 s. Never `wc -c` the swap file, busybox reads all of it (33-70 s).
4. CPU governor "performance" for 100 s at a start, 15 s at waking. Only on a real Kobo; not testable in the simulator.

## Measured (simulator, 75 MB taken away like the real Kobo, no-login disk = Audible's welcome page)
- Reader -> Audible: 0.4-1.4 s in a9boot's log, 0.6-1.8 s on the screen. Audible -> reader about 1-2 s. 10 min nap: fine.
- Full start, stopwatch, quiet Mac: 108 and 113 s -> 81 and 81 s (System UI off). Busy Mac: 159 -> 126, 100, 97, 100 s (late System UI).
- Full start, instruction clock (`ICOUNT=shift=0,sleep=on`, does not depend on the Mac): 26.7 and 25.6 -> 20.5 and 19.6 = 23% less. Use THIS for comparisons.
- Tried, worse: no PSS measurements through an fopen hook (build/patch_kobogfx.py): Audible used 66 s instead of 50 s of processor time.
## Not tested
Signed-in disk, a nap while a book plays, hours-long naps, switching the Kobo off during a nap, the real Kobo (Wi-Fi, Bluetooth, deep sleep, storage speed, e-paper).
