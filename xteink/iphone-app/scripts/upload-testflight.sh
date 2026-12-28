#!/bin/sh
# Archive, export, and upload the iPhone app to TestFlight.
# Reads credentials from the environment. Never prints the private key.
# See SIGNING.md.
set -eu

ROOT="$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)"
IOS="$ROOT/ios"
BUILD="$IOS/build"
KEY_ID="${ASC_KEY_ID:-}"
ISSUER_ID="${ASC_ISSUER_ID:-}"
TEAM_ID="${DEVELOPMENT_TEAM:-}"
APP_ID="${ASC_APP_ID:-}"
BUNDLE_ID="${ASC_BUNDLE_ID:-app.xteink.companion}"
WORKDIR="${ASC_WORKDIR:-$(mktemp -d /tmp/xteink-asc.XXXXXX)}"
KEY_PATH="$WORKDIR/AuthKey_${KEY_ID}.p8"
ARCHIVE="$BUILD/Xteink.xcarchive"
EXPORT_DIR="$BUILD/export"
IPA="$EXPORT_DIR/Xteink.ipa"

cleanup() {
  if [ "${ASC_KEEP_WORKDIR:-}" != "1" ]; then
    rm -rf "$WORKDIR"
  fi
}
trap cleanup EXIT

need() {
  eval "val=\${$1:-}"
  if [ -z "$val" ]; then
    echo "Set $1 before running this script." >&2
    exit 1
  fi
}

need ASC_KEY_ID
need ASC_ISSUER_ID
need DEVELOPMENT_TEAM

mkdir -p "$WORKDIR" "$BUILD"
chmod 700 "$WORKDIR"

python3 - "$KEY_PATH" <<'PY'
import os, re, sys
from pathlib import Path

out = Path(sys.argv[1])
raw = os.environ.get("ASC_PRIVATE_KEY", "")
path = os.environ.get("ASC_KEY_PATH", "")
if path:
    raw = Path(path).read_text()
if not raw:
    raise SystemExit("Set ASC_PRIVATE_KEY or ASC_KEY_PATH to the App Store Connect .p8 key.")
text = raw.replace("\r\n", "\n").replace("\r", "\n").strip()
begin = "-----BEGIN PRIVATE KEY-----"
end = "-----END PRIVATE KEY-----"
if begin not in text or end not in text:
    raise SystemExit("The App Store Connect key is missing PEM BEGIN/END markers.")
body = re.sub(r"\s+", "", text.split(begin, 1)[1].split(end, 1)[0])
if not body or not re.fullmatch(r"[A-Za-z0-9+/=]+", body):
    raise SystemExit("The App Store Connect key body is not valid base64.")
wrapped = "\n".join(body[i:i + 64] for i in range(0, len(body), 64))
out.write_text(f"{begin}\n{wrapped}\n{end}\n")
os.chmod(out, 0o600)
PY

if ! openssl pkey -in "$KEY_PATH" -noout >/dev/null 2>&1; then
  echo "The App Store Connect private key is invalid." >&2
  exit 1
fi

AUTH=(
  -allowProvisioningUpdates
  -authenticationKeyPath "$KEY_PATH"
  -authenticationKeyID "$KEY_ID"
  -authenticationKeyIssuerID "$ISSUER_ID"
)

echo "Generating the Xcode project"
(cd "$IOS" && xcodegen generate)

echo "Archiving a signed Release build"
rm -rf "$ARCHIVE"
xcodebuild -project "$IOS/Xteink.xcodeproj" -scheme Xteink -configuration Release \
  -destination "generic/platform=iOS" -archivePath "$ARCHIVE" \
  "${AUTH[@]}" \
  DEVELOPMENT_TEAM="$TEAM_ID" CODE_SIGN_STYLE=Automatic archive

EXPORT_PLIST="$WORKDIR/ExportOptions.plist"
cp "$ROOT/scripts/ExportOptions.plist" "$EXPORT_PLIST"
/usr/libexec/PlistBuddy -c "Add :teamID string $TEAM_ID" "$EXPORT_PLIST" >/dev/null 2>&1 \
  || /usr/libexec/PlistBuddy -c "Set :teamID $TEAM_ID" "$EXPORT_PLIST"

echo "Exporting an App Store Connect IPA"
rm -rf "$EXPORT_DIR"
mkdir -p "$EXPORT_DIR"
if ! xcodebuild -exportArchive -archivePath "$ARCHIVE" -exportPath "$EXPORT_DIR" \
  -exportOptionsPlist "$EXPORT_PLIST" "${AUTH[@]}"; then
  echo "Automatic export failed. Retrying with a local distribution identity if one is already installed."
  if ! security find-identity -v -p codesigning | grep -q "iPhone Distribution"; then
    echo "No iPhone Distribution identity is installed, and cloud-managed distribution signing is unavailable." >&2
    echo "Create a distribution certificate and App Store profile, then export again. Do not revoke existing certificates." >&2
    exit 1
  fi
  /usr/libexec/PlistBuddy -c "Set :signingStyle manual" "$EXPORT_PLIST"
  /usr/libexec/PlistBuddy -c "Add :signingCertificate string iPhone Distribution" "$EXPORT_PLIST" >/dev/null 2>&1 \
    || /usr/libexec/PlistBuddy -c "Set :signingCertificate iPhone Distribution" "$EXPORT_PLIST"
  /usr/libexec/PlistBuddy -c "Add :provisioningProfiles dict" "$EXPORT_PLIST" >/dev/null 2>&1 || true
  PROFILE_NAME="${ASC_PROFILE_NAME:-Xteink Companion App Store}"
  /usr/libexec/PlistBuddy -c "Add :provisioningProfiles:$BUNDLE_ID string $PROFILE_NAME" "$EXPORT_PLIST" >/dev/null 2>&1 \
    || /usr/libexec/PlistBuddy -c "Set :provisioningProfiles:$BUNDLE_ID $PROFILE_NAME" "$EXPORT_PLIST"
  xcodebuild -exportArchive -archivePath "$ARCHIVE" -exportPath "$EXPORT_DIR" \
    -exportOptionsPlist "$EXPORT_PLIST" "${AUTH[@]}"
fi

echo "Validating the IPA"
xcrun altool --validate-app -f "$IPA" -t ios \
  --apiKey "$KEY_ID" --apiIssuer "$ISSUER_ID" --p8-file-path "$KEY_PATH"

echo "Uploading the IPA"
xcrun altool --upload-app -f "$IPA" -t ios \
  --apiKey "$KEY_ID" --apiIssuer "$ISSUER_ID" --p8-file-path "$KEY_PATH"

if [ -n "$APP_ID" ]; then
  echo "Uploaded. Processing continues in App Store Connect for app $APP_ID."
else
  echo "Uploaded. Processing continues in App Store Connect."
fi
echo "This script does not submit the build for App Store review or external beta review."
