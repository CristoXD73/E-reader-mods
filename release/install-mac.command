#!/bin/bash
# Installs Android with Audible on a Kobo Clara Colour. Double-click this file.
# Needs, in the same folder or in Downloads: Kobo-Android-files.zip (from the same release) and an Audible app file (.apk) you got yourself.
# Changes nothing in the Kobo's own system: it only adds the folders .adds/android9 and the menu file .adds/nm/audible.
# Android's storage (.adds/android9/data9.img: your sign-in and downloads) is kept when it is there already.
cd "$(dirname "$0")" || exit 1
close() { echo; read -r -p "Press Return to close this window. " _; exit "$1"; }
fail() { printf '\n*** %s\n' "$*"; close 1; }
echo "Android with Audible for the Kobo Clara Colour: installer for Mac"
echo "================================================================"

# 1. The files from the release
ZIP=$(ls -t "$PWD"/Kobo-Android-files*.zip "$HOME"/Downloads/Kobo-Android-files*.zip 2>/dev/null | head -n 1)
[ -n "$ZIP" ] || fail "Kobo-Android-files.zip was not found. Download it from the release page into Downloads (or next to this installer), then run this again."
unzip -tq "$ZIP" >/dev/null 2>&1 || fail "$(basename "$ZIP") is damaged or not finished downloading. Download it again."
echo "Files: $ZIP"

# 2. The Kobo
find_kobo() { for v in /Volumes/*; do [ -f "$v/.kobo/version" ] && { echo "$v"; return; }; done; }
K=$(find_kobo)
if [ -z "$K" ]; then echo; echo "Connect the Kobo with its USB cable and tap \"Connect\" on its screen. Waiting for it..."
    while [ -z "$K" ]; do sleep 2; K=$(find_kobo); done; sleep 2; fi
V=$(tr -d '\r\n ' < "$K/.kobo/version")
case "$V" in *393) ;; *) fail "The Kobo at $K is not a Kobo Clara Colour (its code is ${V##*-}). This only works on the Clara Colour.";; esac
echo "Kobo: Clara Colour, firmware $(echo "$V" | cut -d, -f3), at $K"
[ -d "$K/.adds/nm" ] || fail "NickelMenu is not on this Kobo. It adds the Audible button to the Kobo's menu.
    Install it first (https://pgaskin.net/NickelMenu/), let the Kobo restart, then run this again."

# 3. The Audible app
A="$K/.adds/android9"; KEEP=; [ -f "$A/data9.img" ] && KEEP=1
APK=$(ls -t "$PWD"/*.apk "$HOME"/Downloads/*.apk 2>/dev/null | grep -i audible | head -n 1)
[ -n "$APK" ] || APK=$(osascript -e 'POSIX path of (choose file with prompt "Choose the Audible app file (.apk)" of type {"apk"})' 2>/dev/null)
if [ -z "$APK" ]; then [ -n "$KEEP" ] || fail "The Audible app file (.apk) is needed for a new install."
    echo "No Audible app file: only Android's files are updated, the Audible on the Kobo stays."
else
    L=$(unzip -l "$APK" 2>/dev/null) || fail "$(basename "$APK") is not an Android app file."
    echo "$L" | grep -q "AndroidManifest.xml" || fail "$(basename "$APK") is not an Android app file."
    echo "$L" | grep -q " lib/" && ! echo "$L" | grep -q " lib/armeabi-v7a/" && fail "$(basename "$APK") has no version for the Kobo's processor (armeabi-v7a). Get the file that lists armeabi-v7a."
    echo "Audible app: $APK"
fi

# 4. Room
need=$(unzip -l "$ZIP" | tail -n 1 | awk '{print int($1/1024)}')
[ -n "$KEEP" ] && need=$((need - $(unzip -l "$ZIP" .adds/android9/data9.img | tail -n 1 | awk '{print int($1/1024)}')))
[ -n "$APK" ] && need=$((need + $(du -k "$APK" | cut -f1)))
[ -f "$A/system9.img" ] && need=$((need - $(du -k "$A/system9.img" | cut -f1)))
free=$(df -k "$K" | awk 'NR==2{print $4}')
[ "$free" -gt $((need + 51200)) ] || fail "Not enough room on the Kobo: $((need/1024)) MB needed, $((free/1024)) MB free. Delete some books and try again."

# 5. Copy
echo; [ -n "$KEEP" ] && echo "Android is on this Kobo already: its storage (your sign-in and downloads) is kept, the rest is updated."
echo "Copying to the Kobo. This takes a few minutes; do not unplug it..."
if [ -n "$KEEP" ]; then unzip -oq "$ZIP" -x .adds/android9/data9.img -d "$K"; else unzip -oq "$ZIP" -d "$K"; fi || fail "Copying failed. Check the cable and the room on the Kobo, then run this again."
if [ -n "$APK" ]; then mkdir -p "$A/install" && cp -X "$APK" "$A/install/audible.apk" || fail "Copying the Audible app failed."; fi
rm -f "$A"/._* "$A"/install/._* "$K"/.adds/nm/._* 2>/dev/null; sync

# 6. Check
echo "Checking the copies..."
BAD=$(cd "$A" && shasum -a 256 -c files.sha256 2>&1 | grep -v ': OK$')
[ -z "$BAD" ] || fail "These files did not copy correctly: $BAD
    Run this again."
[ -n "$KEEP" ] || [ "$(stat -f %z "$A/data9.img")" = "$(unzip -l "$ZIP" .adds/android9/data9.img | tail -n 1 | awk '{print $1}')" ] || fail "data9.img did not copy correctly. Run this again."
[ -z "$APK" ] || cmp -s "$APK" "$A/install/audible.apk" || fail "The Audible app did not copy correctly. Run this again."
echo "All files are on the Kobo and correct."

# 7. Done
diskutil eject "$K" >/dev/null 2>&1 && echo "The Kobo was ejected: you can unplug it." || echo "Eject the Kobo in Finder, then unplug it."
cat <<'T'

On the Kobo:
  1. Switch Wi-Fi on and connect your Bluetooth headphones (the Kobo has no speaker).
  2. Open the NickelMenu menu and tap "Audible".
  3. The first start sets Android up, installs Audible and restarts Android once: about 5 to 10 minutes.
     Then sign in to Audible. Later starts take about 20 seconds.
To remove it: delete the folder .adds/android9 and the file .adds/nm/audible on the Kobo.
T
close 0
