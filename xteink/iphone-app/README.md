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
5. Wake the reader, or wait until it joins Wi-Fi, then tap Connect. Use **Control** for the live screen, taps, swipes, Home, Wake and Sleep.

Find cannot read Apple Find My history. When the reader is reachable over Wi-Fi or heard over Bluetooth, the app records this device's own place as the last known location. If nothing has been recorded yet, Find shows an empty state.

Pictures are fitted to the 480 × 800 screen on the device. EPUB, PDF, TXT, CBZ and fonts are sent as they are. Word and HTML are saved as text. The file and photo pickers are the system pickers.

## What cannot run on the phone

**Bluetooth wake.** The sleeping reader listens for a Bluetooth advertisement that carries manufacturer data. iOS and macOS apps may advertise only a name and service IDs, so this app cannot send that call. Options: wake the reader yourself, wait for its Wi-Fi nap, or change the reader software later so it accepts a wake the phone is allowed to send.

**Find My location history.** The old lookup asked Apple through a Docker container and an Apple sign-in. An iPhone cannot run that container, and Apple gives apps no public API for this DIY Find My key. Nearby, the app can hear the reader's own Bluetooth signal after the public key is imported. When the reader is reachable or heard, the app stores this device's own location on the phone.

## Signing and installing on the iPhone

See [SIGNING.md](SIGNING.md). This repo does not contain Apple credentials.

## Secrets

Never commit `link.key`, Find My `private.key`, Apple credentials, or real location history.
