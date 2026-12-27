#!/bin/zsh
# fresh.sh [args of start-android.sh] : power-off start of the private simulator with the nap files, real-Kobo memory
cd ${0:A:h}/..; bin/k sh '[ -f /tmp/a9boot.pid ] && { kill $(cat /tmp/a9boot.pid); i=0; while [ -f /tmp/a9boot.pid ] && [ $i -lt 30 ]; do sleep 1; i=$((i+1)); done; }; sleep 2; tail -1 /tmp/a9boot.log | cut -c1-80; tail -2 /tmp/start-android.log' 2>/dev/null
bin/k stop; bin/k start || exit 1; sleep 28
for f in a9boot a9touch android.conf kobo-settings.sh start-android.sh zram.sh; do bin/k push work/a9/boot/$f /mnt/onboard/.adds/android9/$f >/dev/null || exit 1; done
bin/k push work/a9/tools/hog /tmp/hog >/dev/null; bin/k push build/naptest.sh /tmp/naptest.sh >/dev/null
bin/k sh "chmod 755 /tmp/hog; /tmp/hog 75 >/tmp/hog.log 2>&1 & sleep 1; cat /tmp/hog.log; pidof nickel; grep -E 'MemAvail' /proc/meminfo; sh /mnt/onboard/.adds/android9/start-android.sh $*"
