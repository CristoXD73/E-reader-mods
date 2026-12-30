# Full source

This is the one place for the newest code. [How it works](DOCUMENTATION.md) explains the parts, and [What changed](CHANGES.md) lists the versions.

| Folder | What it is | Version |
|---|---|---|
| [`reader-source/`](reader-source/) | The complete reader software | 2.1.0-ours6, build 1230.0335 |
| [`iphone-app/`](iphone-app/) | Xteink Companion for iPhone | 0.1.0, build 9 |

The older `firmware-changes.diff`, `freeink-sdk-changes.diff` and `link/` are kept for the simulator steps in the [README](README.md).

## Build the reader software

Use a folder path without spaces.

1. **Put your existing `link.key` in `reader-source/link/` first.** If it is missing, the build makes a new key, and a reader updated with that build will refuse every computer and phone that has the old one.
2. In `reader-source/firmware`, run `pio run -e x4pro_ours`.
3. Install `.pio/build/x4pro_ours/firmware.bin` with `x4 update`.

Never share `link.key`, `LinkKey.generated.h` or the built `firmware.bin`. The key is inside all three.

## Build the iPhone app

Open `iphone-app/ios/Xteink.xcodeproj` in Xcode and choose your own team.

The reader software is based on [CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader) and [FreeInk](https://github.com/Free-Ink/freeink-sdk). Their licences are in their folders.
