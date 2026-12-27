cd /Users/cristo/kobo-android/kobo; n=0; : > build/idle.txt
while [ $n -lt 56 ]; do i=0; while [ $i -lt 60 ]; do i=$((i+1)); sleep 1; done; n=$((n+1))
o=$(python3 bin/kobosim sh 'echo "$(cut -d. -f1 /proc/uptime) light $(cat /sys/class/backlight/lm3630a_led/brightness) android $([ -f /tmp/a9boot.pid ] && echo on || echo off) avail $(awk "/MemAvail/{print int(\$2/1024)}" /proc/meminfo) sleep $(grep -acE "Sleeping|Dozing|Going to sleep" /tmp/a9boot.log) anr $(grep -acE "ANR in|FATAL" /tmp/a9boot.log) load $(cut -d" " -f1-3 /proc/loadavg)"' 2>&1 | tail -1); echo "$(date +%H:%M) $o" >> build/idle.txt
case "$o" in *"android off"*|*"No answer"*) break;; esac; done; tail -4 build/idle.txt
