# nap-fixed (2026-12-14 11:25): the build of work/a9/nap, checked with the signed-in Audible, plus three fixes. NOT installed.
Contains the loading bar (the nap build was made from the 08:50 files). Tested with `SNAP=1 kobosim start` (writes are forgotten, device/kobo.img untouched).
Changed against work/a9/nap/boot: only kobo-settings.sh; new: audible.nm (= .adds/nm/audible on the Kobo).
1. "System UI isn't responding" over Audible (only with an account: Audible works on for a while). Now it waits until a third of the processor is free (it took 16 s).
2. user_setup_complete was 0: Android ignored EVERY play/pause key ("Not dispatching media key event because user setup is in progress"), so a nap in the middle
   of a book did not pause it and it played on by itself after waking. Now 1 (device_provisioned stays 0). May matter for headphone buttons too: untested.
3. The box "Starting Android..." still stood on the reader after coming back. The menu is quiet now and shows only errors (tested: missing file).
## Start, menu tap -> Audible's home page, signed in, 75 MB taken away, quiet Mac
no bar 105, 107 | bar 102, 102 | nap 85, 116 | nap-fixed 101, 91 (seconds). So: the bar costs nothing; nap is only about 6 s faster on average and varies more:
the paused reader stays in memory (301-304 MB free instead of 343). The "quarter less" in work/a9/nap/README.md is Audible's welcome page without an account.
Going back 0.6-2.4 s (+3 s while playing: waits for the sound to end), waking 0.7-0.9 s in the log, 1.0-1.4 s on the screen. Ending Android during a nap: 4 s, reader stays alive.
Swap file: made once, 10 s, 512 MB on the Kobo's system part (167 MB left there in the simulator).
## Open
- "Audible isn't responding" during the start: 1 of 4 starts with the old files (nobar), 1 of 4 with nap/nap-fixed. Reason: SystemJobService 20 s. Not fixed.
- Naps of hours, USB storage during a nap, everything on the real Kobo.
