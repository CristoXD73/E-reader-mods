<div align="center">

# E reader mods

**Our own system on the Xteink X4 Pro.**
Desk, Bookshelf, wallpapers, sleep, and a Mac simulator of the same reader.

<img src="xteink/pictures/etch.png" width="820" alt="The Xteink Desk drawing itself: clock, current book, reading time, sunrise and sunset">

<sub>The Desk, drawing itself when the reader wakes. Two pens trace the live page, then the real page comes on.</sub>

<img src="xteink/pictures/updating.gif" width="234" alt="The updating screen: a brain scan">

<sub>The updating screen.</sub>

[The Desk](#the-desk) · [Updating](#updating) · [Wallpapers](#wallpapers) · [Sleep](#sleep) · [The simulator](#the-simulator) · [Start here](#start-here) · [German flash cards](#german-flash-cards)

</div>

---

## The Desk

Home has two pages. The **Desk** is the big clock, the current book, minutes read this week, and sunrise and sunset for the town of the clock. The **Bookshelf** sits behind it. Back goes book → Bookshelf → Desk.

When the reader is switched on, or woken to the home page, two pens draw that page first. A tap or a key ends the drawing at once. `xteink/bin/x4 draw` plays it again.

| | |
|---|---|
| **On the reader** | CrossPoint 2.1.0 with our changes, installed 2026-12-22. |
| **From the Mac** | `xteink/bin/x4` copies books, taps, takes screen pictures, changes settings, and installs a new version over Wi-Fi. |
| **Also on it** | Wordle of the day, Manga, tap a word for its meaning, sleep screens. |

## Updating

The updating screen is the brain-scan animation above.

## Wallpapers

The Wallpaper app sets the picture behind the apps page. The sleep picture stays.

<div align="center">
<img src="xteink/pictures/wallpaper-chooser.png" width="280" alt="The Wallpaper chooser: Light bar, Street lamp, Koi, and Field">

<sub>Wallpaper. For the apps page. The sleep picture stays.</sub>

<img src="xteink/pictures/wallpapers-row.png" width="820" alt="The apps page with Light bar, Street lamp, Koi, and Field">

<sub>Light bar, Street lamp, Koi, and Field.</sub>
</div>

## Sleep

The octopus is the sleep picture. On the left is the darker picture, the same as `xteink/wallpapers/Octopus.png`. On the right is the lighter stored sleep picture.

<div align="center">
<img src="xteink/pictures/sleep-pair.png" width="560" alt="The octopus sleep picture: darker on the left, lighter on the right">
</div>

While the reader is charging, sleep keeps the front light on. Unplugged, the light goes off and the picture stays, as e-ink does.

The sleep button sleeps at once. The light lives in the panel that a swipe down from the top edge opens.

Off wallpaper is `/sleep.bmp` on the card, set with `xteink/bin/x4 wallpaper PICTURE`.

## The simulator

The same firmware runs on the Mac inside a drawn X4 Pro. Click the screen, the side keys, Home and power. The Mac release is **[x4-pro-simulator-v1.0](https://github.com/CristoXD73/E-reader-mods/releases/tag/x4-pro-simulator-v1.0)**.

| In the window | |
|---|---|
| Touch, swipe | click, drag |
| Page buttons | click them, or the arrow keys |
| Home key | click it, or H |
| Power | click it, or P |
| Light in the room | N |

How to build it again is in [`xteink/README.md`](xteink/README.md).

## Start here

| | |
|---|---|
| **The real reader** | [`xteink/ARRIVAL.md`](xteink/ARRIVAL.md): unlock check, the first full copy, our version over Wi-Fi, books, words, Manga, Wordle, the drawing start. |
| **The Mac simulator** | Download [X4-Pro-Simulator-mac.zip](https://github.com/CristoXD73/E-reader-mods/releases/download/x4-pro-simulator-v1.0/X4-Pro-Simulator-mac.zip). Needs a Mac with an Apple chip. |
| **Control** | `xteink/bin/x4 help` lists files, books, wallpaper, screen pictures, taps, settings, sleep, wake and updates. |

<details>
<summary>What the Xteink can do now</summary>

CrossPoint 2.1.0 with our changes (`xteink/firmware-changes.diff`, `xteink/freeink-sdk-changes.diff`, `xteink/link/`).

- **Full control over Wi-Fi**: `xteink/bin/x4` copies books, taps, takes screen pictures, changes settings, installs new versions.
- **Desk**: big clock, current book, reading time per day, sunrise and sunset for the town it is in. A Bookshelf behind it.
- **Etch A Sketch start**: two pens draw the home page when the reader is switched on (`xteink/bin/x4 draw`).
- **The daily Wordle**, the same word as on the internet, with a key to the colours.
- **Manga app** that reads online, sideways picture books that fill the screen, quick page drawing.
- **Tap a word** for its meaning, and collect words.
- **Sleeping screens** and clean covers.

</details>

## German flash cards

The 1,000 most common German words, as a card game: on the Mac at `http://localhost:8420`, and on the Xteink in black and white. [`german-cards/README.md`](german-cards/README.md).

## What is not in here, on purpose

- **Logins and keys**: the simulator disks (one is signed in to Audible), the Kobo backups, the Xteink's first copy (`xteink/backup`) and the key that opens it over Wi-Fi (`xteink/link/link.key`).
- **Other people's programs**, which are downloaded again: Android, Audible, CrossPoint, mGBA, Chromium. The notes say where from.
- **Game pictures and music of the German cards** (`german-cards/LICENSES.md` says why). Without them the cards look plain.
- **Your own progress** in the German cards.

This collection must stay private: it holds bought books and pictures.

---

<details>
<summary>Kobo Clara Colour</summary>

Android with Audible beside Kobo's own system, plus a GBA player, Chess, wallpapers and a screen saver. The Kobo files live in [`kobo/`](kobo/).

- **Installers** for Windows, Mac and Linux: [release v1.0](https://github.com/CristoXD73/E-reader-mods/releases/tag/v1.0), notes in [`kobo/release/README.md`](kobo/release/README.md).
- **Android 9** (`kobo/work/a9/boot`, `kobo/android/`): a menu button starts Audible; Home goes back to the books. Kobo's own system stays as it is.
- **Bluetooth and USB-C headphones**: the USB host driver is in `kobo/work/ks/usb`. Sound on the device goes through Android's helpers (`kobosound-bt`).
- **GBA player** (`kobo/work/gba`). Bring your own games.
- **Chess** (`kobo/work/chess`), wallpapers, the screen saver (`kobo/screensaver/`), menu pictures (`kobo/menu-buttons/`).
- **From the Mac**: `kobo/bin/kobo` by cable or Wi-Fi.
- **Simulator**: `kobo/bin/kobosim`, `kobo/kobo-sim-android/`. This copy runs Kobo's own unmodified 4.9.77 kernel from firmware 4.46. `kobo/device/kernel-parts/` holds the stand-in screen, touch and disk drivers and the board description. Not simulated: the Wi-Fi/Bluetooth chip, processor speed control, sound, the front light, e-paper ghosting. Free memory reads about 100 MB higher than on the real device.

The Android notes written while that work was done are in [`kobo/android/NOTES.md`](kobo/android/NOTES.md) and [`kobo/android/kobo/README.md`](kobo/android/kobo/README.md).

</details>
