#!/bin/bash
# Waits up to 45 minutes for the Kobos to be plugged in; puts the new exit (farewell, quick and tap-safe) and the internet repair on each, checks, ejects.
cd /Users/cristo/kobo-android/kobo; F="a9boot a9screen a9touch start-android.sh"; done_=""; end=$((SECONDS+2700))
while [ $SECONDS -lt $end ]; do
  for R in /Volumes/KOBOeReader*; do [ -f "$R/.kobo/version" ] && [ -d "$R/.adds/android9" ] || continue
    id=$(cut -d, -f1 "$R/.kobo/version" | md5 | cut -c1-6); case " $done_ " in *" $id "*) continue;; esac; sleep 3
    B=kobo-backup-2026-12-14-before-bye/$id; mkdir -p $B; for f in $F; do cp "$R/.adds/android9/$f" $B/ 2>/dev/null; done
    ok=1; for f in $F; do cat work/a9/boot/$f > "$R/.adds/android9/$f" || ok=0; done; sync
    for f in $F; do cmp -s work/a9/boot/$f "$R/.adds/android9/$f" || { ok=0; echo "$id: $f differs"; }; done
    rm -f "$R/.adds/android9/android.raw" "$R"/.adds/android9/._*; sync
    echo "$(date +%H:%M) $id: $([ $ok = 1 ] && echo 'new exit + internet repair on it' || echo 'NOT complete')"; done_="$done_ $id"
    dev=$(mount | grep "on $R (" | cut -d' ' -f1); [ -n "$dev" ] && diskutil eject "$dev"
    case "$done_" in *3f3f2c*327337*|*327337*3f3f2c*) echo "both done"; exit 0;; esac; done
  sleep 2; done; echo "$(date +%H:%M) stopped waiting; done:$done_"
