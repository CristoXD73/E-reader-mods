#!/bin/zsh
cd ${0:A:h}/..; PY=/Users/cristo/kobo-android/kobo/work/v/bin/python3
echo "== touches before"; bin/act swipe 536 1200 536 500; bin/act swipe 536 500 536 1200
echo -n "home -> reader: "; $PY build/shots.py 5 a -- tap 536 1402 | head -1; bin/k tap 870 541 >/dev/null
echo "== network from the Kobo side while Android naps"; bin/k sh 'ip rule | head -4; wget -q -O - http://connectivitycheck.gstatic.com/generate_204 -T 8 && echo "web: ok" || echo "web: FAILED $?"; ping -c1 -W3 10.0.2.2 | tail -2 | head -1; ip route; ip addr show wlan0 | grep -E "inet |state"'
echo "== power button twice while the reader is in front"; bin/k power; sleep 6; bin/k screenshot build/p1.png >/dev/null; bin/k power; sleep 5; bin/k screenshot build/p2.png >/dev/null
echo -n "wake -> Audible: "; $PY build/shots.py 4 d -- sh 'sh /mnt/onboard/.adds/android9/start-android.sh' | tail -1
bin/act swipe 536 1200 536 500; bin/act swipe 536 500 536 1200
bin/a9 'dumpsys power | grep mWakefulness=; ping -c1 -W3 10.0.2.2 | tail -2 | head -1; dumpsys connectivity | grep -m1 "Active default"'
echo "== power button in Android: off, on"; bin/k power; sleep 3; bin/a9 'dumpsys power | grep mWakefulness='; bin/k power; sleep 3; bin/a9 'dumpsys power | grep mWakefulness='
bin/act swipe 536 1200 536 500
bin/k sh 'grep -a "boot: nap" /tmp/a9boot.log | tail -2; grep -aE "PowerManagerService: (Going|Sleep|Doz|Wak)" /tmp/a9boot.log | tail -5 | cut -c1-110; grep -acE "ANR in|FATAL EXC|Fatal signal" /tmp/a9boot.log'
