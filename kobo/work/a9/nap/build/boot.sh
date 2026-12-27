#!/bin/zsh
# boot.sh [HOGMB] : start Android in the private simulator as the real Kobo would, wait for boot_completed
cd ${0:A:h}/..; K=(python3 bin/kobosim)
$K push work/a9/tools/hog /tmp/hog >/dev/null; $K sh "chmod 755 /tmp/hog; /tmp/hog ${1:-75} >/tmp/hog.log 2>&1 & sleep 1; cat /tmp/hog.log; sh /mnt/onboard/.adds/android9/start-android.sh"
for i in {1..40}; do $K sh 'sleep 5; grep -q boot_completed=1 /tmp/a9boot.log' && break; done
$K sh 'grep -aE "System now ready|boot_completed=1|FAILED" /tmp/a9boot.log | cut -c1-100; cat /tmp/start-android.log'
