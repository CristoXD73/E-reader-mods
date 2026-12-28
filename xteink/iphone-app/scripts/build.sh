#!/bin/sh
# Repeatable simulator and Mac builds. Run from anywhere.
set -e
ROOT="$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)"
IOS="$ROOT/ios"
DERIVED="$IOS/DerivedData"
cd "$IOS"
xcodegen generate
DEST_ID="${SIMULATOR_UDID:-}"
if [ -z "$DEST_ID" ]; then
  DEST_ID="$(xcrun simctl list devices | awk -F '[()]' '/iPhone 16 Pro Max/ && /Booted|Shutdown|Creating/ {print $2; exit}')"
fi
if [ -z "$DEST_ID" ]; then
  DEST_ID="$(xcrun simctl create "iPhone 16 Pro Max" com.apple.CoreSimulator.SimDeviceType.iPhone-16-Pro-Max com.apple.CoreSimulator.SimRuntime.iOS-27-2)"
fi
echo "Building iOS for simulator $DEST_ID"
xcodebuild -project Xteink.xcodeproj -scheme Xteink -configuration Debug \
  -destination "id=$DEST_ID" -derivedDataPath "$DERIVED" \
  CODE_SIGNING_ALLOWED=NO build
echo "Building Mac app"
xcodebuild -project Xteink.xcodeproj -scheme XteinkMac -configuration Debug \
  -destination "platform=macOS" -derivedDataPath "$DERIVED" \
  CODE_SIGN_IDENTITY="-" CODE_SIGNING_ALLOWED=YES build
echo "iOS app: $DERIVED/Build/Products/Debug-iphonesimulator/Xteink.app"
echo "Mac app: $DERIVED/Build/Products/Debug/Xteink.app"
