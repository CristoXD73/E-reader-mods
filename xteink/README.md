# Xteink X4 Pro

The real reader runs our own version since 2026-12-22 and is controlled over Wi-Fi with `bin/x4`
(see `ARRIVAL.md`, "Our own version"). The rest of this page is about the virtual one on the Mac.

Recent firmware optimizations, tried in a separate local test copy, are in `OPTIMIZATIONS.md`.
They are not part of `firmware-changes.diff` or `freeink-sdk-changes.diff`.

## The virtual one

Runs the real CrossPoint 2.1.0 firmware code on the Mac, inside a drawn X4 Pro. It is CrossPoint's
own simulator plus a device view, live control and real screen delays (`simulator-changes.diff`).

Start it by double-clicking `X4 Pro.app`, or with `bin/x4sim start`. `bin/x4sim help` lists the rest.

| On the real one | In the window |
|---|---|
| Touch, swipe | Click, drag |
| Page buttons on the sides | Click them, or the arrow keys |
| Home key | Click it, or H |
| Power (hold to sleep, press to wake) | Click it, or P |
| Turning off the room light | N |

Its SD card is the folder `sdcard/`; books go in `sdcard/books` (`bin/x4sim add book.epub`).
It goes to sleep after 10 minutes, like the real one.

## Adding a feature

- **Add-on on the SD card:** a folder in `sdcard/plugins/`, no firmware build. Switch on at
  Settings > Connectivity > Plugins. How it works: `firmware/docs/sd-plugins.md`.
- **A new screen or anything deeper:** edit `firmware/src`, then `bin/x4sim build` and
  `bin/x4sim restart`. How screens are made: `firmware/docs/contributing/touch-and-ui.md`.
  CrossPoint itself does not accept games, notepads, browsers or PDF, so those stay in our copy.

## What it cannot tell you

- Memory: it always reports plenty. The real one has 8 MB extra RAM and far less fast RAM.
- Speed of heavy work: the Mac is much faster. Only the screen delays are imitated, from the
  makers' notes on this kind of panel.
- Ghosting, battery life (always 100%), Bluetooth, real Wi-Fi, and the exact look of the light.
- Xteink's own software. This is CrossPoint only.

## Setting it up again

Needs `brew install sdl2-compat`. In this folder:

    git clone --depth 1 --branch 2.1.0 --recurse-submodules --shallow-submodules https://github.com/crosspoint-reader/crosspoint-reader firmware
    git clone https://github.com/crosspoint-reader/crosspoint-simulator simulator
    git -C simulator checkout 841f1db && git -C simulator apply ../simulator-changes.diff
    git -C firmware apply ../firmware-changes.diff
    git -C firmware/freeink-sdk apply ../../freeink-sdk-changes.diff
    ln -s ../sim.ini firmware/platformio.local.ini
    ln -s ../../link firmware/src/maclink
    python3 -m venv venv && venv/bin/pip install platformio esptool
    bin/x4sim build
