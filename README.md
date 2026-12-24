# E reader mods

Everything built for the e-readers in this house: Android with Audible on a Kobo, our own system on an Xteink X4 Pro,
and a German card game that runs on the Mac and on the Xteink.

![The Xteink's home page and how it draws itself](xteink/pictures/etch.png)

| Reader | What it can do now | Start reading |
|---|---|---|
| **Kobo Clara Colour** | Audible, a GBA player, Chess, wallpapers, a screen saver, loading screens | [release](release/README.md), [android](android/) |
| **Xteink X4 Pro** | Our own version, run from the Mac over Wi-Fi without touching the reader | [xteink](xteink/ARRIVAL.md) |
| **German flash cards** | The 1,000 most common German words as a card game | [german-cards](german-cards/README.md) |

## Kobo Clara Colour

- **Android 9 beside Kobo's own system** (`work/a9/boot`, `android/`): a menu button starts Audible in about 20 seconds;
  the Home button goes back to the books. Kobo's own system stays as it is. Installers for Windows, Mac and Linux: `release/`.
- **Bluetooth and USB-C headphones**, sound (`work/ks/usb`, `bin/sound`).
- **GBA player** made for the Kobo itself, with a page for dropping games in (`work/gba`). Bring your own games.
- **Chess** (`work/chess`), **wallpapers**, the **screen saver** (`screensaver/`), menu pictures (`menu-buttons/`).
- **Run it from the Mac** by cable or Wi-Fi: `bin/kobo`.
- **A simulator** that runs Kobo's own kernel: `bin/kobosim`, `kobo-sim-android/`.

## Xteink X4 Pro

CrossPoint 2.1.0 with our changes (`xteink/firmware-changes.diff`, `xteink/freeink-sdk-changes.diff`, `xteink/link/`).

- **Full control over Wi-Fi**: `xteink/bin/x4` copies books, taps, takes screen pictures, changes settings, installs new versions.
- **Desk**: big clock, current book, reading time per day, sunrise and sunset for the town it is in. A Bookshelf behind it.
- **Etch A Sketch start**: two pens draw the home page when the reader is switched on (`xteink/bin/x4 draw`).
- **The daily Wordle**, the same word as on the internet, with a key to the colours.
- **Manga app** that reads online, sideways picture books that fill the screen, quick page drawing.
- **Tap a word** for its meaning, and collect words.
- **Sleeping screens** and clean covers.

## German flash cards

A card game with jokers and packs: on the Mac at `http://localhost:8420`, and on the Xteink in black and white, with animation.

## What is not in here, on purpose

- **Logins and keys**: the simulator disks (one is signed in to Audible), the Kobo backups, the Xteink's first copy
  (`xteink/backup`) and the key that opens it over Wi-Fi (`xteink/link/link.key`).
- **Other people's programs**, which are downloaded again: Android, Audible, CrossPoint, mGBA, Chromium. The notes say where from.
- **Game pictures and music of the German cards** (`german-cards/LICENSES.md` says why). Without them the cards look plain.
- **Your own progress** in the German cards.

This collection must stay private: it holds bought books and pictures.

## The Kobo simulator: Kobo's real kernel
This copy runs Kobo's own unmodified 4.9.77 kernel from firmware 4.46. `device/kernel-parts/` holds the stand-in screen, touch and disk drivers (simdrv) and the board description.
Not simulated: the Wi-Fi/Bluetooth chip (its drivers are hidden), processor speed control (touch speed-up is switched off), sound, the front light, e-paper ghosting. Free memory reads about 100 MB higher than on the real device.
