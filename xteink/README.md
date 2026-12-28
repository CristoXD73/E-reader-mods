# Xteink X4 Pro

[CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader) 2.1.0 with my own changes, plus a simulator and tools to control the reader from a Mac.

**Just want to try it?** [Download the Mac simulator](https://github.com/CristoXD73/E-reader-mods/releases/tag/x4-pro-simulator-v1.0). No reader or building needed.

**Newest complete code:** see [`SOURCE.md`](SOURCE.md) for the full reader software and the iPhone app.

## What's here

| File or folder | What it is |
|---|---|
| [`firmware-changes.diff`](firmware-changes.diff) | My changes to CrossPoint |
| [`freeink-sdk-changes.diff`](freeink-sdk-changes.diff) | My changes to the screen and hardware library |
| [`simulator-changes.diff`](simulator-changes.diff) | My changes to the CrossPoint simulator |
| [`link/`](link/) | The Wi-Fi link between the reader and the Mac |
| [`bin/`](bin/) | Command-line tools (below) |
| [`tools/`](tools/) | Makes the dictionary, the Wordle word list and picture books |
| [`ARRIVAL.md`](ARRIVAL.md) | Backup, unlock check and install steps, with my notes on each feature |
| [`OPTIMIZATIONS.md`](OPTIMIZATIONS.md) | Notes on speed and memory work that isn't in the diffs yet |

## Tools

| Command | What it does |
|---|---|
| `bin/x4` | Controls the real reader over Wi-Fi: files, screenshots, taps, settings, updates |
| `bin/x4sim` | Starts and controls the simulator |
| `bin/x4build` | Builds the firmware for the real reader |
| `bin/x4install` | Installs it by cable the first time |
| `bin/x4link` | Sends EPUB books through the reader's Calibre Transfer screen |

`bin/x4 help` and `bin/x4sim help` list every command.

## Build it yourself

These steps are for a Mac with [Homebrew](https://brew.sh). Run them inside the `xteink` folder:

```sh
brew install sdl2-compat

# Get CrossPoint and its simulator
git clone --depth 1 --branch 2.1.0 --recurse-submodules --shallow-submodules https://github.com/crosspoint-reader/crosspoint-reader firmware
git clone https://github.com/crosspoint-reader/crosspoint-simulator simulator
git -C simulator checkout 841f1db

# Add my changes
git -C simulator apply ../simulator-changes.diff
git -C firmware apply ../firmware-changes.diff
git -C firmware/freeink-sdk apply ../../freeink-sdk-changes.diff
ln -s ../sim.ini firmware/platformio.local.ini
ln -s ../../link firmware/src/maclink

# Build the simulator
python3 -m venv venv && venv/bin/pip install platformio esptool
bin/x4sim build
```

Open it with `bin/x4sim start`, or double-click the `X4 Pro.app` that the build makes. Its memory card is the `sdcard` folder. Add a book with `bin/x4sim add book.epub`.

### Before you install on a real reader

- Follow [`ARRIVAL.md`](ARRIVAL.md) first. It shows how to check for a lock and make a full backup.
- `bin/x4install` is set to my own reader. Change `SERIAL` near the top of the file to match yours.
- `bin/x4build` expects its Python tools in `pio/venv313`, so adjust that path to your setup.
- The first build creates `link/link.key`, the secret that lets your Mac control the reader. Never share that file or the firmware you build, because the key is inside both.

## Add a feature

- **Add-on:** put a folder in `sdcard/plugins/` and switch it on under Settings > Connectivity > Plugins. No firmware build needed. See `firmware/docs/sd-plugins.md`.
- **New screen:** edit `firmware/src`, then run `bin/x4sim build` and `bin/x4sim restart`. See `firmware/docs/contributing/touch-and-ui.md`.

## What the simulator can't show

- **Memory limits.** It always reports plenty of free memory.
- **Real speed.** Only the screen delays are imitated. Everything else runs much faster on a Mac.
- **Hardware.** No ghosting, battery drain, Bluetooth or real Wi-Fi, and the front light only looks roughly right.
