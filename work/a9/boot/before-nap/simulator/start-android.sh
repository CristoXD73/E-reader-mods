#!/bin/sh
# start-android.sh : starts Android on the Kobo. The Kobo's own reader is closed first: it would take a third of the memory, and then Audible needs
# 7 to 17 seconds for a touch instead of 1. When Android is switched off (hold the power button, "Power off"), the Kobo restarts as a normal Kobo.
# Nothing starts by itself.   start-android.sh --pause : only pause the reader (for quick tests in the simulator)
# Before starting, in the Kobo's own menus: switch Wi-Fi on, and connect your Bluetooth headphones.
D=$(cd "$(dirname "$0")" && pwd); L=/tmp/start-android.log; N=wlan0
say(){ echo "$*"; echo "$(cut -d' ' -f1 /proc/uptime) $*" >> $L; }
[ -f /tmp/a9boot.pid ] && kill -0 "$(cat /tmp/a9boot.pid)" 2>/dev/null && { say "Android is already running."; exit 0; }
for f in a9boot a9screen android.conf system9.img data9.img libkobogfx.so; do [ -s "$D/$f" ] || { say "Missing file: $f. Android was not started."; exit 1; }; done
if [ -d /sim ]; then                                     # the simulator: its network card plays the part of the Wi-Fi chip
    [ -d /sys/class/net/eth0 ] && ip link set eth0 name $N
else                                                     # the real Kobo: Kobo's own Wi-Fi and Bluetooth programs stay on and Android uses them
    [ "$(cat /sys/class/net/$N/carrier 2>/dev/null)" = 1 ] || say "Wi-Fi is off: only downloaded books will work."
    b=$(cat /sys/class/power_supply/b*/capacity 2>/dev/null | head -n 1); [ -n "$b" ] && [ "$b" -lt 15 ] && { say "Battery at $b%. Charge first."; exit 1; }
fi
PAUSE=; [ "$1" = --pause ] && PAUSE=1
# The menu that started this belongs to the reader, which is closed below: from here on run on our own, or we would be closed with it
if [ -z "$A9_OWN" ]; then say "Starting Android. The first picture comes after about 20 seconds."; export A9_OWN=1; setsid sh "$D/$(basename "$0")" "$@" </dev/null >/dev/null 2>&1 & exit 0; fi
trap '' HUP PIPE
# The normal way first; if the Kobo is still here after 40 seconds (2 in the simulator, whose first program ignores it), force it, so the screen never stays dead
restart() { sync; reboot; W=40; [ -d /sim ] && W=2; sleep $W; sync; mount -o remount,ro /mnt/onboard 2>/dev/null; sync; reboot -f; }
if [ ! -d /sim ] || [ -S /tmp/audio.a2dp_ctrl ]; then    # sound to the Bluetooth headphones (in the simulator only with the stand-in headphones, fakebt)
    cp "$D/kobosound-bt" /tmp/kobosound-bt && chmod 755 /tmp/kobosound-bt && { killall kobosound-bt 2>/dev/null; /tmp/kobosound-bt </dev/null >/dev/null 2>>$L & }
    sleep 1
fi
if [ -z "$PAUSE" ]; then                                 # first the programs that would start the others again, then the reader; it gets 10 seconds to save
    for p in hindenburg sickel-launcher.sh adobehost-launcher.sh fontickel-launcher.sh fickel-launcher.sh; do killall $p 2>/dev/null; done
    for i in $(ps | grep -E "[a-z]-launcher.sh" | grep -vE "mtkbtd|grep" | awk '{print $1}'); do kill $i 2>/dev/null; done
    killall sickel fickel strickel fontickel adobehost 2>/dev/null; killall nickel 2>/dev/null
    i=0; while pidof nickel >/dev/null && [ $i -lt 10 ]; do sleep 1; i=$((i+1)); done; killall -9 nickel 2>/dev/null; sync
fi
killall -STOP dhcpcd 2>/dev/null                         # Android asks for its own address; two programs doing that would undo each other's work
sh "$D/zram.sh" off; sh "$D/zram.sh" >> $L 2>&1; sync; echo 3 > /proc/sys/vm/drop_caches
say "Memory free: $(awk "/MemAvailable/{print int(\$2/1024)}" /proc/meminfo) MB"
"$D/a9boot" "$D" || { killall -CONT dhcpcd 2>/dev/null; killall kobosound-bt 2>/dev/null; say "Android did not start."; [ -z "$PAUSE" ] && { restart; }; exit 1; }
# a9boot writes its number a moment after it returns: wait for that first, or this would tidy up while Android is still starting
( i=0; while [ ! -f /tmp/a9boot.pid ] && [ $i -lt 30 ]; do sleep 1; i=$((i+1)); done
  while [ -f /tmp/a9boot.pid ]; do sleep 2; done; killall kobosound-bt 2>/dev/null; killall -CONT dhcpcd 2>/dev/null; sh "$D/zram.sh" off; say "Android stopped."
  [ -z "$PAUSE" ] && { cp $L "$D/last-start.log"; tail -c 400000 /tmp/a9boot.log | gzip > "$D/last-android.log.gz"; restart; } ) </dev/null >/dev/null 2>&1 &
exit 0
