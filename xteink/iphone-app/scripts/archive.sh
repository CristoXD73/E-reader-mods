#!/bin/sh
# Archive a signed iPhone build. Needs a development team and signing assets.
# See SIGNING.md. Does not invent credentials.
set -e
ROOT="$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)"
IOS="$ROOT/ios"
cd "$IOS"
xcodegen generate
if [ -z "$DEVELOPMENT_TEAM" ]; then
  echo "Set DEVELOPMENT_TEAM to your Apple Developer Team ID."
  exit 1
fi
xcodebuild -project Xteink.xcodeproj -scheme Xteink -configuration Release \
  -destination "generic/platform=iOS" -archivePath "$IOS/build/Xteink.xcarchive" \
  DEVELOPMENT_TEAM="$DEVELOPMENT_TEAM" CODE_SIGN_STYLE=Automatic archive
echo "Archive: $IOS/build/Xteink.xcarchive"
echo "Export with an ExportOptions.plist, then upload to TestFlight or install ad hoc."
