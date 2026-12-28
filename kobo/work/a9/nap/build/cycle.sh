#!/bin/zsh
# cycle.sh N NAPSECONDS : nap and wake N times, using the reader in between; times both directions and the first touch after waking
cd ${0:A:h}/..; PY=/Users/cristo/kobo-android/kobo/work/v/bin/python3
for n in {1..$1}; do
  echo "== round $n"; echo -n "home -> reader: "; $PY build/shots.py 5 a -- tap 536 1402 | head -1
  bin/k tap 870 541 >/dev/null; sleep 1                                     # closes Kobo's "Critical Error" box (the X)
  echo -n "reader, My Books: "; $PY build/shots.py 4 b -- tap 320 1392 | head -1; echo -n "reader, Home: "; $PY build/shots.py 4 c -- tap 105 1392 | head -1
  sleep $2; bin/k sh 'tail -1 /tmp/start-android.log'
  echo -n "wake -> Audible: "; $PY build/shots.py 3 d -- sh 'sh /mnt/onboard/.adds/android9/start-android.sh' | tail -1
  bin/act swipe 900 600 200 600; bin/act swipe 200 600 900 600
done
bin/k sh 'grep -a "boot: nap\|boot: .*ended" /tmp/a9boot.log | tail -20; grep -aE "ANR in|FATAL EXC|WATCHDOG|Fatal signal" /tmp/a9boot.log | cut -c1-140 | tail -5; cat /proc/swaps; grep -E "MemFree|MemAvail" /proc/meminfo'
