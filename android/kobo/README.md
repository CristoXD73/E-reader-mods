# Audible on the real Kobo: what goes where

Nothing here has been put on the real Kobo. Everything was tested in the simulator only.

## Put it on
1. Connect the Kobo to the Mac and tap "Connect". Free space needed: about 1.7 GB.
2. Copy the folder `.adds/android9` from here to `.adds` on the Kobo, and `.adds/nm/audible` to `.adds/nm`.
   On the Mac `Cmd+Shift+.` shows folders that start with a dot.
3. `data9.img` (1 GB) must go into `.adds/android9` as well. It is NOT in this folder: the one in the simulator holds the Audible sign-in,
   so it is only copied after a yes. Without a sign-in copy, an empty one can be made and the sign-in done on the Kobo itself.
4. Check the copies against `md5.txt` (`cd .adds/android9; md5 -r *`). Eject the Kobo properly.
5. The old test files `start.sh`, `show.sh` and the menu file `.adds/nm/android9` ("Android hello") are no longer needed.

## Use it
1. In Kobo's own screens: switch Wi-Fi on, and connect the Bluetooth headphones. The Kobo has no speaker.
2. Menu > "Audible". A message, then the loading animation, then Audible. In the simulator this takes about 75 seconds.
3. Power button, short: screen and front light off, the book plays on. Power button, long > "Power off": Android stops and the Kobo restarts as normal.
4. Asleep for 30 minutes without sound: Android switches itself off, because it would otherwise empty the battery.

## Take it off
Delete `.adds/android9` and `.adds/nm/audible`. Nothing else on the Kobo is changed: no system files, nothing that starts by itself.
Stuck? Hold the power button until the Kobo switches off. It always starts as a normal Kobo.

## If something does not work
`.adds/android9/last-start.log` and `last-android.log.gz` (written when Android stops). The second one can hold account details: do not send it on.

## Never tried on real hardware
Bluetooth sound, Wi-Fi under Android, the touch panel, the e-ink screen's speed with the animation and while scrolling, the battery reading,
the restart when Android stops, how loud 9 of 15 is.
