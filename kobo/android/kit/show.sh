#!/bin/sh
# Shows the result of the Android hello test.
D="${A9_DIR:-/mnt/onboard/.adds/android9}"; R="$D/hello-report"
[ -f "$R" ] || { echo "No result yet. Tap Android hello first."; exit 0; }
r=$(grep 'RESULT:' "$R" | tail -n 1 | sed 's/.*RESULT: //')
if [ "$r" = PASS ] && grep -q 'Hello from Android 9' "$R"; then echo "Hello from Android 9 on your Kobo!"; echo "The test passed. Plug into your Mac and tell Claude."
elif [ -n "$r" ]; then echo "The test did not pass: $r. Plug into your Mac and tell Claude."
else echo "Still running, or it stopped early. Wait a minute and tap again."; fi
exit 0
