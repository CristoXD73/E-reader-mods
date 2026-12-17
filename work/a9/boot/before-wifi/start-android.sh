#!/bin/sh
# start-android.sh : starts Android on the Kobo. The Kobo's own reader is closed first: it would take a third of the memory, and then Audible needs
# 7 to 17 seconds for a touch instead of 1. When Android is switched off (hold the power button, "Power off"), the Kobo restarts as a normal Kobo.
# Nothing starts by itself.   start-android.sh --pause : only pause the reader (for quick tests in the simulator)
# Before starting, in the Kobo's own menus: switch Wi-Fi on, and connect your Bluetooth headphones.
D=$(cd "$(dirname "$0")" && pwd); L=/tmp/start-android.log; N=wlan0
say(){ echo "$*"; echo "$(cut -d' ' -f1 /proc/uptime) $*" >> $L; }
# Android is napping (see a9boot.c): wake it. That takes a few seconds instead of a whole start.
if [ -f /tmp/a9boot.pid ] && kill -0 "$(cat /tmp/a9boot.pid)" 2>/dev/null; then
    [ "$(cat /tmp/a9boot.state 2>/dev/null)" = nap ] && { kill -USR2 "$(cat /tmp/a9boot.pid)"; say "Waking Android."; exit 0; }
    say "Android is already running."; exit 0
fi
for f in a9boot a9screen android.conf system9.img data9.img libkobogfx.so; do [ -s "$D/$f" ] || { say "Missing file: $f. Android was not started."; exit 1; }; done
if [ -d /sim ]; then                                     # the simulator: its network card plays the part of the Wi-Fi chip
    [ -d /sys/class/net/eth0 ] && ip link set eth0 name $N
else                                                     # the real Kobo: Kobo's own Wi-Fi and Bluetooth programs stay on and Android uses them
    [ "$(cat /sys/class/net/$N/carrier 2>/dev/null)" = 1 ] || say "Wi-Fi is off: only downloaded books will work."
    b=$(cat /sys/class/power_supply/b*/capacity 2>/dev/null | head -n 1); [ -n "$b" ] && [ "$b" -lt 15 ] && { say "Battery at $b%. Charge first."; exit 1; }
fi
PAUSE=; [ "$1" = --pause ] && PAUSE=1
# The menu that started this belongs to the reader, which is closed below: from here on run on our own, or we would be closed with it
# The menu is quiet when this ends well and shows the last message when it does not. The very first start makes the swap file (13 seconds with nothing to see): say so.
if [ -z "$A9_OWN" ]; then R=0; [ -f /.a9swap ] || [ "$1" = --close ] || R=1
    [ $R = 1 ] && say "First start: 15 seconds longer. Please wait." || say "Starting Android."
    export A9_OWN=1; setsid sh "$D/$(basename "$0")" "$@" </dev/null >/dev/null 2>&1 & exit $R; fi
trap '' HUP PIPE
# The Kobo's processor saves power by default (governor "interactive"). Full speed for the N seconds of a start or a waking up, then back to what it was.
fast() { for g in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do [ -w $g ] || return; o=$(cat $g); [ "$o" = performance ] && continue; echo performance > $g; ( sleep $1; echo $o > $g ) & done; } 2>/dev/null
fast 100
# The normal way first; if the Kobo is still here after 40 seconds (2 in the simulator, whose first program ignores it), force it, so the screen never stays dead
restart() { sync; reboot; W=40; [ -d /sim ] && W=2; sleep $W; sync; mount -o remount,ro /mnt/onboard 2>/dev/null; sync; reboot -f; }
if [ ! -d /sim ] || [ -S /tmp/audio.a2dp_ctrl ]; then    # sound to the Bluetooth headphones (in the simulator only with the stand-in headphones, fakebt)
    cp "$D/kobosound-bt" /tmp/kobosound-bt && chmod 755 /tmp/kobosound-bt && { killall kobosound-bt 2>/dev/null; /tmp/kobosound-bt </dev/null >/dev/null 2>>$L & }
    sleep 1
fi
# With a swap file the reader need not be closed: it is paused and its memory moves to the storage. Then Android can nap, and the reader is back at once.
# The file is on the Kobo's own system part (729 MB free), not on the part that a computer sees over USB. Without room for it: as before, close the reader.
SWAP=/.a9swap; NAP=
[ "$1" = --close ] || { sh "$D/zram.sh" off; sh "$D/zram.sh" file $SWAP 512 >> $L 2>&1 && NAP=1 && PAUSE=1; }
if [ -n "$NAP" ]; then
    killall -STOP sickel 2>/dev/null; killall -STOP nickel 2>/dev/null; echo 100 > /proc/sys/vm/swappiness
fi
if [ -z "$PAUSE" ]; then                                 # first the programs that would start the others again, then the reader; it gets 10 seconds to save
    for p in hindenburg sickel-launcher.sh adobehost-launcher.sh fontickel-launcher.sh fickel-launcher.sh; do killall $p 2>/dev/null; done
    for i in $(ps | grep -E "[a-z]-launcher.sh" | grep -vE "mtkbtd|grep" | awk '{print $1}'); do kill $i 2>/dev/null; done
    killall sickel fickel strickel fontickel adobehost 2>/dev/null; killall nickel 2>/dev/null
    i=0; while pidof nickel >/dev/null && [ $i -lt 10 ]; do sleep 1; i=$((i+1)); done; killall -9 nickel 2>/dev/null; sync
fi
killall -STOP dhcpcd 2>/dev/null                         # Android asks for its own address; two programs doing that would undo each other's work
[ -n "$NAP" ] || { sh "$D/zram.sh" off; sh "$D/zram.sh" >> $L 2>&1; }; sync; echo 3 > /proc/sys/vm/drop_caches
say "Memory free: $(awk "/MemAvailable/{print int(\$2/1024)}" /proc/meminfo) MB"
# What happened is written to the storage while Android starts, at every nap and at the end: after a start that got stuck, the log is all there is.
# (When a computer has the storage, $D is not there and nothing is written.)
savelog() { [ -f "$D/a9boot" ] || return; cp $L "$D/last-start.log"; tail -c 3000000 /tmp/a9boot.log | nice -n 15 gzip > "$D/last-android.new" && mv "$D/last-android.new" "$D/last-android.log.gz"; sync; } 2>/dev/null
rm -f "$D/last-start.log" "$D/last-android.log.gz"
"$D/a9boot" "$D" || { savelog; killall -CONT dhcpcd 2>/dev/null; killall kobosound-bt 2>/dev/null; say "Android did not start."; killall -CONT nickel sickel 2>/dev/null; [ -n "$NAP" ] && { sh "$D/zram.sh" off; swapoff $SWAP; }; [ -z "$PAUSE" ] && { restart; }; exit 1; }
# a9boot writes its number a moment after it returns: wait for that first, or this would tidy up while Android is still starting
( i=0; while [ ! -f /tmp/a9boot.pid ] && [ $i -lt 30 ]; do sleep 1; i=$((i+1)); done
  ( i=0; while [ $i -lt 12 ]; do i=$((i+1)); sleep 20; [ -f /tmp/a9boot.pid ] && [ "$(cat /tmp/a9boot.state)" != nap ] || break; savelog; done ) &
  # The paused reader has not been touched for longest, so it is what Linux moves to the storage first. After that, compressed memory for Android itself.
  [ -n "$NAP" ] && { i=0; while [ $(awk '/SwapTotal/{t=$2} /SwapFree/{print int((t-$2)/1024)}' /proc/meminfo) -lt 50 ] && [ $i -lt 45 ] && [ -f /tmp/a9boot.pid ]; do sleep 1; i=$((i+1)); done; sh "$D/zram.sh" >> $L 2>&1; }
  S=awake; P=; while [ -f /tmp/a9boot.pid ]; do sleep 1; n=$(cat /tmp/a9boot.state 2>/dev/null); [ "$n" = "$S" ] && continue; S=$n
      if [ "$n" = nap ]; then say "Android naps."; killall kobosound-bt 2>/dev/null; killall -CONT dhcpcd 2>/dev/null
          ip rule add from all lookup main pref 5000 2>/dev/null               # Android's network rules stay; this puts the Kobo's own in front of them
          # when the reader is back on its feet: everything Android had in compressed memory goes to the storage too, and the reader gets room
          ( sleep 3; swapoff /dev/zram0 2>/dev/null && echo 1 > /sys/block/zram0/reset; "$D/a9boot" squeeze 120; echo "$(cut -d' ' -f1 /proc/uptime) nap: $(awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo) MB free for the reader" >> $L; savelog ) & P=$!
      elif [ "$n" = awake ]; then fast 15; say "Android is awake."; [ -n "$P" ] && kill $P 2>/dev/null; killall swapoff 2>/dev/null; P=; ip rule del from all lookup main pref 5000 2>/dev/null; killall -STOP dhcpcd 2>/dev/null; sh "$D/zram.sh" >> $L 2>&1
          if [ ! -d /sim ] || [ -S /tmp/audio.a2dp_ctrl ]; then /tmp/kobosound-bt </dev/null >/dev/null 2>>$L & fi
      fi; done
  ip rule del from all lookup main pref 5000 2>/dev/null; killall kobosound-bt 2>/dev/null; killall -CONT dhcpcd 2>/dev/null; sh "$D/zram.sh" off; [ -n "$NAP" ] && swapoff $SWAP; say "Android stopped."
  savelog; [ -z "$PAUSE" ] && restart ) </dev/null >/dev/null 2>&1 &
exit 0
