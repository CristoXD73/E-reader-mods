#!/bin/bash
# Installs Android with Audible on a Kobo Clara Colour. Run it: right-click > "Run as a Program", or in a terminal: bash install-linux.sh
# Needs, in the same folder or in Downloads: Kobo-Android-files.zip (from the same release) and an Audible app file (.apk) you got yourself.
# Changes nothing in the Kobo's own system: it only adds the folders .adds/android9 and the menu file .adds/nm/audible.
# Android's storage (.adds/android9/data9.img: your sign-in and downloads) is kept when it is there already.
cd "$(dirname "$0")" || exit 1
# Started from a file manager without a window: open one
if [ ! -t 0 ] && [ -z "$KOBO_TERM" ]; then export KOBO_TERM=1
    for t in x-terminal-emulator gnome-terminal konsole xfce4-terminal mate-terminal kgx xterm; do command -v $t >/dev/null || continue
        case $t in gnome-terminal|kgx) exec $t -- bash "$0";; *) exec $t -e bash "$0";; esac; done; fi
close() { echo; read -r -p "Press Return to close this window. " _; exit "$1"; }
fail() { printf '\n*** %s\n' "$*"; close 1; }
echo "Android with Audible for the Kobo Clara Colour: installer for Linux"
echo "=================================================================="

# Zip tools: unzip, or else Python, which nearly every Linux has
DL=$(xdg-user-dir DOWNLOAD 2>/dev/null); [ -d "$DL" ] || DL=$HOME/Downloads
if command -v unzip >/dev/null; then
    zlist() { unzip -Z1 "$1"; }; zsize() { unzip -l "$1" "${2:-*}" | tail -n 1 | awk '{print $1}'; }; ztest() { unzip -tq "$1" >/dev/null 2>&1; }
    zput() { if [ -n "$3" ]; then unzip -oq "$1" -x "$3" -d "$2"; else unzip -oq "$1" -d "$2"; fi; }
elif command -v python3 >/dev/null; then
    zlist() { python3 -c 'import sys,zipfile; print("\n".join(zipfile.ZipFile(sys.argv[1]).namelist()))' "$1"; }
    zsize() { python3 -c 'import sys,zipfile; print(sum(i.file_size for i in zipfile.ZipFile(sys.argv[1]).infolist() if sys.argv[2] in ("*",i.filename)))' "$1" "${2:-*}"; }
    ztest() { python3 -c 'import sys,zipfile; sys.exit(zipfile.ZipFile(sys.argv[1]).testzip() is not None)' "$1" 2>/dev/null; }
    zput() { python3 -c 'import sys,zipfile; z=zipfile.ZipFile(sys.argv[1]); z.extractall(sys.argv[2],[n for n in z.namelist() if n!=sys.argv[3]])' "$1" "$2" "$3"; }
else fail "This needs 'unzip' or 'python3'. Install one of them (for example: sudo apt install unzip), then run this again."; fi

# 1. The files from the release
ZIP=$(ls -t "$PWD"/Kobo-Android-files*.zip "$DL"/Kobo-Android-files*.zip 2>/dev/null | head -n 1)
[ -n "$ZIP" ] || fail "Kobo-Android-files.zip was not found. Download it from the release page into Downloads (or next to this installer), then run this again."
echo "Checking $(basename "$ZIP")..."; ztest "$ZIP" || fail "$(basename "$ZIP") is damaged or not finished downloading. Download it again."
echo "Files: $ZIP"

# 2. The Kobo (/proc/mounts writes a space as \040): already open, or opened here (without a password: udisksctl, as the file manager does)
find_kobo() { while read -r _ m _; do m=$(printf '%b' "$m"); [ -f "$m/.kobo/version" ] && { echo "$m"; return; }; done < /proc/mounts; }
K=$(find_kobo); said=
while [ -z "$K" ]; do
    d=$(readlink -f /dev/disk/by-label/KOBOeReader 2>/dev/null)
    if [ -b "$d" ] && command -v udisksctl >/dev/null; then udisksctl mount -b "$d" >/dev/null 2>&1; sleep 1; K=$(find_kobo); [ -n "$K" ] && break; fi
    [ -z "$said" ] && { echo; echo "Connect the Kobo with its USB cable and tap \"Connect\" on its screen. Waiting for it..."; said=1; }
    sleep 2; K=$(find_kobo); done
[ -w "$K" ] || fail "The Kobo at $K cannot be written to. Open it in the file manager first, then run this again."
V=$(tr -d '\r\n ' < "$K/.kobo/version")
case "$V" in *393) ;; *) fail "The Kobo at $K is not a Kobo Clara Colour (its code is ${V##*-}). This only works on the Clara Colour.";; esac
echo "Kobo: Clara Colour, firmware $(echo "$V" | cut -d, -f3), at $K"
[ -d "$K/.adds/nm" ] || fail "NickelMenu is not on this Kobo. It adds the Audible button to the Kobo's menu.
    Install it first (https://pgaskin.net/NickelMenu/), let the Kobo restart, then run this again."

# 3. The Audible app
A="$K/.adds/android9"; KEEP=; [ -f "$A/data9.img" ] && KEEP=1
APK=$(ls -t "$PWD"/*.apk "$DL"/*.apk 2>/dev/null | grep -i audible | head -n 1)
if [ -z "$APK" ]; then
    if command -v zenity >/dev/null; then APK=$(zenity --file-selection --title="Choose the Audible app file (.apk)" --file-filter="*.apk" 2>/dev/null)
    elif command -v kdialog >/dev/null; then APK=$(kdialog --getopenfilename "$DL" "*.apk" 2>/dev/null)
    else echo; read -r -p "Drag the Audible app file (.apk) here, or type its path, then press Return: " APK; APK=${APK//\'/}; APK=${APK%" "}; fi
fi
if [ -z "$APK" ]; then [ -n "$KEEP" ] || fail "The Audible app file (.apk) is needed for a new install."
    echo "No Audible app file: only Android's files are updated, the Audible on the Kobo stays."
else
    [ -f "$APK" ] || fail "$APK was not found."
    L=$(zlist "$APK" 2>/dev/null) || fail "$(basename "$APK") is not an Android app file."
    echo "$L" | grep -qx "AndroidManifest.xml" || fail "$(basename "$APK") is not an Android app file."
    echo "$L" | grep -q "^lib/" && ! echo "$L" | grep -q "^lib/armeabi-v7a/" && fail "$(basename "$APK") has no version for the Kobo's processor (armeabi-v7a). Get the file that lists armeabi-v7a."
    echo "Audible app: $APK"
fi

# 4. Room
need=$(( $(zsize "$ZIP") / 1024 ))
[ -n "$KEEP" ] && need=$((need - $(zsize "$ZIP" .adds/android9/data9.img) / 1024))
[ -n "$APK" ] && need=$((need + $(du -k "$APK" | cut -f1)))
[ -f "$A/system9.img" ] && need=$((need - $(du -k "$A/system9.img" | cut -f1)))
free=$(df -Pk "$K" | awk 'NR==2{print $4}')
[ "$free" -gt $((need + 51200)) ] || fail "Not enough room on the Kobo: $((need/1024)) MB needed, $((free/1024)) MB free. Delete some books and try again."

# 5. Copy
echo; [ -n "$KEEP" ] && echo "Android is on this Kobo already: its storage (your sign-in and downloads) is kept, the rest is updated."
echo "Copying to the Kobo. This takes a few minutes; do not unplug it..."
zput "$ZIP" "$K" "${KEEP:+.adds/android9/data9.img}" || fail "Copying failed. Check the cable and the room on the Kobo, then run this again."
if [ -n "$APK" ]; then mkdir -p "$A/install" && cp "$APK" "$A/install/audible.apk" || fail "Copying the Audible app failed."; fi
echo "Writing everything to the Kobo..."; sync

# 6. Check
echo "Checking the copies..."
BAD=$(cd "$A" && sha256sum -c files.sha256 2>&1 | grep -v ': OK$')
[ -z "$BAD" ] || fail "These files did not copy correctly: $BAD
    Run this again."
[ -n "$KEEP" ] || [ "$(stat -c %s "$A/data9.img")" = "$(zsize "$ZIP" .adds/android9/data9.img)" ] || fail "data9.img did not copy correctly. Run this again."
[ -z "$APK" ] || cmp -s "$APK" "$A/install/audible.apk" || fail "The Audible app did not copy correctly. Run this again."
echo "All files are on the Kobo and correct."

# 7. Done
dev=$(awk -v m="$K" '{gsub(/\\040/," ",$2)} $2==m{print $1; exit}' /proc/mounts)
if command -v udisksctl >/dev/null && udisksctl unmount -b "$dev" >/dev/null 2>&1; then udisksctl power-off -b "$dev" >/dev/null 2>&1; echo "The Kobo was ejected: you can unplug it."
else echo "Eject the Kobo in the file manager, then unplug it."; fi
cat <<'T'

On the Kobo:
  1. Switch Wi-Fi on and connect your Bluetooth headphones (the Kobo has no speaker).
  2. Open the NickelMenu menu and tap "Audible".
  3. The first start sets Android up, installs Audible and restarts Android once: about 5 to 10 minutes.
     Then sign in to Audible. Later starts take about 20 seconds.
To remove it: delete the folder .adds/android9 and the file .adds/nm/audible on the Kobo.
T
close 0
