# Xteink

One standalone app for the Xteink X4 Pro: **Send to Xteink** and **Find my Xteink**, on iPhone and Mac.

The phone or Mac talks to the reader itself. It does not need a Windows PC, a gateway, or the Python servers.

## What you need on this Mac

- Xcode 27 with the iOS 27 simulator
- [XcodeGen](https://github.com/yonaskolb/XcodeGen) (`xcodegen`)

## Build and run

```sh
./scripts/build.sh
./scripts/run-simulator.sh   # iPhone 16 Pro Max simulator
./scripts/run-mac.sh         # Mac app
```

`scripts/build.sh` regenerates `ios/Xteink.xcodeproj` from `ios/project.yml`, then builds the iOS simulator app and the Mac app.

## Live use

1. Import the reader's link key under **Link**. Paste the 64-character key or import `link.key`. It is stored in the Keychain.
2. Optionally rename the reader under **Link**. The name is kept across launches.
3. Optionally type the reader's address if broadcast discovery cannot hear it.
4. Import the Find My public key to listen for the reader nearby. Import the private key if you have it; it stays in the Keychain.
5. Tap Connect. A sleeping reader is called over Bluetooth, see below. Use **Control** for the live screen, taps, swipes, Home, Wake and Sleep.

Find cannot read Apple Find My history. When the reader is reachable over Wi-Fi or heard over Bluetooth, the app records this device's own place as the last known location. If nothing has been recorded yet, Find shows an empty state.

Pictures are fitted to the 480 × 800 screen on the device. EPUB, PDF, TXT, CBZ and fonts are sent as they are. Word and HTML are saved as text. The file and photo pickers are the system pickers.

## Waking a sleeping reader

The app calls over Bluetooth with a 16-byte service name made from the link key and the time. It needs reader software 1230.0217 or newer, which listens every 10 seconds in the first half hour of sleep and every 30 seconds after that. On the cable the reader stays on Wi-Fi. While it is called, a paired page turner waits; it gets the radio back a minute after the app has gone.

## Apps

**Browse > Apps** shows them one by one (`AppReels.swift`) or as a grid (`AppsView.swift`). The clips are `ReaderApps/clips/NAME-N.png`. The small apps can be sent, but the reader software cannot open them yet.

## What cannot run on the phone

**Find My location history.** The old lookup asked Apple through a Docker container and an Apple sign-in. An iPhone cannot run that container, and Apple gives apps no public API for this DIY Find My key. Nearby, the app can hear the reader's own Bluetooth signal after the public key is imported. When the reader is reachable or heard, the app stores this device's own location on the phone.

## Signing and installing on the iPhone

See [SIGNING.md](SIGNING.md). This repo does not contain Apple credentials.

## Secrets

Never commit `link.key`, Find My `private.key`, Apple credentials, or real location history.
