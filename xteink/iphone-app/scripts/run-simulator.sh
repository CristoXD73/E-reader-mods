#!/bin/sh
set -e
ROOT="$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)"
"$ROOT/scripts/build.sh"
DEST_ID="$(xcrun simctl list devices | awk -F '[()]' '/iPhone 16 Pro Max/ {print $2; exit}')"
xcrun simctl boot "$DEST_ID" 2>/dev/null || true
open -a Simulator --args -CurrentDeviceUDID "$DEST_ID" 2>/dev/null || open "/Applications/Xcode-27.2.app/Contents/Applications/DeviceHub.app" || true
xcrun simctl install "$DEST_ID" "$ROOT/ios/DerivedData/Build/Products/Debug-iphonesimulator/Xteink.app"
xcrun simctl launch "$DEST_ID" app.xteink.companion
