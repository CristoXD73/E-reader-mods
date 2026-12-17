#!/bin/zsh
# bench.sh NAME : cold start of the private simulator, recorded second by second -> build/b-NAME.txt
cd ${0:A:h}/..; N=$1; O=build/b-$N.txt
bin/k sh '[ -f /tmp/a9boot.pid ] && { kill $(cat /tmp/a9boot.pid); i=0; while [ -f /tmp/a9boot.pid ] && [ $i -lt 30 ]; do sleep 1; i=$((i+1)); done; }; sleep 1' >/dev/null 2>&1
bin/k stop >/dev/null; bin/k start >/dev/null || exit 1; bin/k sh 'while [ $(cut -d. -f1 /proc/uptime) -lt 30 ]; do sleep 1; done' >/dev/null
for f in a9boot a9touch a9screen android.conf kobo-settings.sh start-android.sh zram.sh libkobogfx.so; do bin/k push work/a9/boot/$f /mnt/onboard/.adds/android9/$f >/dev/null || exit 1; done
for f in work/a9/tools/hog build/naptest.sh build/rec.sh build/procs.sh; do bin/k push $f /tmp/$(basename $f) >/dev/null; done
bin/k sh "chmod 755 /tmp/hog; /tmp/hog 75 >/tmp/hog.log 2>&1 & sleep 1; sync; echo 3 > /proc/sys/vm/drop_caches; awk '{print (\$14+\$15)/100}' /proc/\$(pidof nickel)/stat > /tmp/yard; (sh /tmp/rec.sh > /tmp/rec.txt 2>&1 &); sh /mnt/onboard/.adds/android9/start-android.sh; cut -d' ' -f1 /proc/uptime > /tmp/t0" >/dev/null
for i in {1..60}; do bin/k sh 'i=0; while [ $i -lt 20 ]; do grep -q "first picture from .com.audible.application/com.audible.application.\(ftue\|MainNav\)" /tmp/a9boot.log 2>/dev/null && exit 0; sleep 0.5; i=$((i+1)); done; exit 1' && break; done
bin/k sh 'cut -d" " -f1 /proc/uptime > /tmp/t1; touch /tmp/rec.stop; echo "TAP -> VISIBLE: $(awk "{a[NR]=\$1} END{print a[2]-a[1]}" /tmp/t0 /tmp/t1) s"; echo "YARDSTICK (reader start, same work every time): $(cat /tmp/yard) s"; grep "Memory free" /tmp/start-android.log; grep -aE "boot: step|START u0|boot_completed=1" /tmp/a9boot.log | grep -v GC | cut -c1-110; grep -acE "ANR in|FATAL EXC" /tmp/a9boot.log; sh /tmp/procs.sh 16; cat /tmp/rec.txt; grep -E "MemAvail|SwapFree" /proc/meminfo' > $O
head -3 $O; grep -E "boot_completed|step (27|29|42|50|92)" $O | cut -c1-70; awk '/ user /{u+=$3;s+=$5;w+=$7;i+=$9;n++} END{printf "processor: %d%% programs, %d%% system, %d%% waiting for storage, %d%% idle over %d s\n",u/n,s/n,w/n,i/n,n}' $O; grep -E "^[0-9.]+ s \(kernel" $O | head -7
