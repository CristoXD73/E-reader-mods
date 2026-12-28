# Kobo Clara Colour

Android 9 with Audible on a Kobo Clara Colour, next to Kobo's own software.

**Just want to use it?** Follow the [install guide](release/README.md). The rest of this page is for people who want to look inside.

## What's here

| Folder | What's in it |
|---|---|
| [`release/`](release/) | Installers for Windows, Mac and Linux, and the install guide |
| [`work/a9/boot/`](work/a9/boot/) | The scripts and small programs that start Android and hand the screen back to Kobo |
| [`work/ks/usb/`](work/ks/usb/) | USB driver work for USB-C headphones |
| [`work/gba/`](work/gba/) | Game Boy Advance player (bring your own games) |
| [`work/chess/`](work/chess/) | Chess |
| [`screensaver/`](screensaver/) | Screen saver for Kobo's own software |
| [`menu-buttons/`](menu-buttons/) | NickelMenu buttons |
| [`bin/`](bin/) | Command-line tools, run from a Mac |
| [`kobo-sim-android/`](kobo-sim-android/) | A copy of the simulator, set up for the Android work |

## Tools

- `bin/kobo` controls a real Kobo by cable or Wi-Fi: run commands, copy files, take screenshots and restart Android.
- `bin/kobosim` runs a simulated Kobo on the Mac.

Both list their commands at the top of the file. They were written for my own Mac, and some scripts still contain its folder paths, so expect to change those.

## What the simulator can't show

It runs Kobo's own kernel (4.9.77, from firmware 4.46) with stand-in drivers for the screen, touch and storage. It doesn't simulate Wi-Fi, Bluetooth, sound, the front light, processor speed or e-ink ghosting. Free memory reads about 100 MB higher than on a real Kobo.

## Work notes

These were written during development and some parts are out of date:

- [Android notes](android/NOTES.md)
- [Early install notes](android/kobo/README.md), from before it was tried on a real Kobo
