#!/bin/sh
# start-android.sh : starts Android on the Kobo. The Kobo's own reader is closed first: it would take a third of the memory, and then Audible needs
# 7 to 17 seconds for a touch instead of 1. When Android is switched off (hold the power button, "Power off"), the Kobo restarts as a normal Kobo.
# Nothing starts by itself.   start-android.sh --pause : only pause the reader (for quick tests in the simulator)
# Wi-Fi: the menu button asks Kobo's reader to connect, and this waits for it. Bluetooth headphones: headphones.sh connects the ones that are paired.
D=$(cd "$(dirname "$0")" && pwd); L=/tmp/start-android.log; N=wlan0
say(){ echo "$*"; echo "$(cut -d' ' -f1 /proc/uptime) $*" >> $L; }
# Kobo switches Wi-Fi off when nobody uses it. Only its reader can switch it on again, so the reader must not be paused before it has done that.
link() { [ "$(cat /sys/class/net/$N/carrier 2>/dev/null)" = 1 ]; }
waitwifi() { link && return 0; i=0; while ! link && [ $i -lt $1 ]; do sleep 1; i=$((i+1)); done; link || { say "No Wi-Fi after $i seconds: only downloaded books will work."; return 1; }
    j=0; while ! ip -4 addr show $N | grep -q "inet " && [ $j -lt 5 ] && { [ ! -d /sim ] || [ -f /tmp/simwifi ]; }; do sleep 1; j=$((j+1)); done; sleep 2; say "Wi-Fi is on after $((i+j)) seconds."; }   # with an address the reader is done with it, too
# a second tap while this is waiting must not start everything twice
BUSY=/tmp/a9start.pid; [ -z "$A9_OWN" ] && [ -f $BUSY ] && kill -0 "$(cat $BUSY)" 2>/dev/null && { say "Audible is already on its way."; exit 0; }
# Android is napping (see a9boot.c): wake it. That takes a few seconds instead of a whole start.
if [ -f /tmp/a9boot.pid ] && kill -0 "$(cat /tmp/a9boot.pid)" 2>/dev/null; then
    [ "$(cat /tmp/a9boot.state 2>/dev/null)" = nap ] && { link && { kill -USR2 "$(cat /tmp/a9boot.pid)"; say "Waking Android."; exit 0; }
        say "Waking Android when Wi-Fi is on."; ( trap '' HUP; waitwifi 12; kill -USR2 "$(cat /tmp/a9boot.pid)" ) </dev/null >/dev/null 2>&1 & echo $! > $BUSY; exit 0; }
    say "Android is already running."; exit 0
fi
for f in a9boot a9screen android.conf system9.img data9.img libkobogfx.so; do [ -s "$D/$f" ] || { say "Missing file: $f. Android was not started."; exit 1; }; done
if [ -d /sim ]; then                                     # the simulator: its network card plays the part of the Wi-Fi chip
    [ -d /sys/class/net/eth0 ] && ip link set eth0 name $N; [ -f /tmp/simwifi ] || ip link set $N up 2>/dev/null      # /tmp/simwifi: a test plays the part of Kobo's reader
else                                                     # the real Kobo: Kobo's own Wi-Fi and Bluetooth programs stay on and Android uses them
    b=$(cat /sys/class/power_supply/b*/capacity 2>/dev/null | head -n 1); [ -n "$b" ] && [ "$b" -lt 15 ] && { say "Battery at $b%. Charge first."; exit 1; }
fi
PAUSE=; [ "$1" = --pause ] && PAUSE=1
# The menu that started this belongs to the reader, which is closed below: from here on run on our own, or we would be closed with it
# The menu is quiet when this ends well and shows the last message when it does not. The very first start makes the swap file (13 seconds with nothing to see): say so.
if [ -z "$A9_OWN" ]; then R=0; [ -f /.a9swap ] || [ "$1" = --close ] || R=1
    if ls "$D"/install/[!.]*.apk >/dev/null 2>&1; then R=1; say "First start: Android sets itself up, installs Audible and starts once more. About 5 to 10 minutes, once. Please wait."
    else [ $R = 1 ] && say "First start: 15 seconds longer. Please wait." || say "Starting Android."; fi
    export A9_OWN=1; setsid sh "$D/$(basename "$0")" "$@" </dev/null >/dev/null 2>&1 & exit $R; fi
trap '' HUP PIPE; echo $$ > $BUSY
# The installer (install-windows, -mac, -linux) leaves the app to install (Audible) in install/: move it into Android's own storage. kobo-settings.sh installs it
# at this start and deletes it then. A file that does not fit stays where it is.
INST=; if ls "$D"/install/[!.]*.apk >/dev/null 2>&1; then M=/tmp/a9data; mkdir -p $M; INST=1
    if mount -o loop,noatime "$D/data9.img" $M; then mkdir -p $M/kobo/install
        for f in "$D"/install/[!.]*.apk; do cp "$f" $M/kobo/install/ && sync && rm -f "$f" && say "To install: ${f##*/}" || { rm -f "$M/kobo/install/${f##*/}"; say "No room for ${f##*/} in Android's storage"; }; done
        sync; umount $M; else say "Could not open Android's storage to install the apps in install/"; fi
fi
waitwifi 15
# The Kobo's processor saves power by default (governor "interactive"). Full speed for the N seconds of a start or a waking up, then back to what it was.
fast() { for g in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do [ -w $g ] || return; o=$(cat $g); [ "$o" = performance ] && continue; echo performance > $g; ( sleep $1; echo $o > $g ) & done; } 2>/dev/null
fast 100
# The normal way first; if the Kobo is still here after 40 seconds (2 in the simulator, whose first program ignores it), force it, so the screen never stays dead
restart() { sync; reboot; W=40; [ -d /sim ] && W=2; sleep $W; sync; mount -o remount,ro /mnt/onboard 2>/dev/null; sync; reboot -f; }
if [ ! -d /sim ] || [ -S /tmp/audio.a2dp_ctrl ]; then    # sound to the Bluetooth headphones (in the simulator only with the stand-in headphones, fakebt)
    cp "$D/kobosound-bt" /tmp/kobosound-bt && chmod 755 /tmp/kobosound-bt && { killall kobosound-bt 2>/dev/null; /tmp/kobosound-bt </dev/null >/dev/null 2>>$L & }
    sh "$D/headphones.sh" watch </dev/null >/dev/null 2>&1 & HP=$!
    sleep 1
fi
# USB headphones in the USB-C port (usbaudio.sh, a9usb.ko): the port becomes a host while nothing powers it. Not in the simulator: it has no such port.
[ -d /sim ] || [ ! -f "$D/usbaudio.ok" ] || { sh "$D/usbaudio.sh" watch </dev/null >/dev/null 2>&1 & UA=$!; }
usbaudio_off() { [ -n "$UA" ] && { kill $UA 2>/dev/null; sh "$D/usbaudio.sh" off; UA=; }; }
# Android's network program (netd) puts its own routing rules in place of the Kobo's and leaves them when it stops: then nothing on the Kobo reaches
# the network (the reader, the Wi-Fi link). Once Android is gone: back to the Kobo's own rules.
kobo_rules() { for p in $(ip rule | cut -d: -f1 | grep -v '^0$'); do ip rule del pref $p 2>/dev/null; done; ip rule add pref 32766 from all lookup main 2>/dev/null; ip rule add pref 32767 from all lookup default 2>/dev/null; }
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
"$D/a9boot" "$D" || { savelog; killall -CONT dhcpcd 2>/dev/null; killall kobosound-bt 2>/dev/null; [ -n "$HP" ] && { kill $HP 2>/dev/null; sh "$D/headphones.sh" off; }; usbaudio_off; kobo_rules; say "Android did not start."; killall -CONT nickel sickel 2>/dev/null; [ -n "$NAP" ] && { sh "$D/zram.sh" off; swapoff $SWAP; }; [ -z "$PAUSE" ] && { restart; }; exit 1; }
# a9boot writes its number a moment after it returns: wait for that first, or this would tidy up while Android is still starting
( i=0; while [ ! -f /tmp/a9boot.pid ] && [ $i -lt 30 ]; do sleep 1; i=$((i+1)); done
  ( i=0; while [ $i -lt 12 ]; do i=$((i+1)); sleep 20; [ -f /tmp/a9boot.pid ] && [ "$(cat /tmp/a9boot.state)" != nap ] || break; savelog; done ) &
  # The paused reader has not been touched for longest, so it is what Linux moves to the storage first. After that, compressed memory for Android itself.
  [ -n "$NAP" ] && { i=0; while [ $(awk '/SwapTotal/{t=$2} /SwapFree/{print int((t-$2)/1024)}' /proc/meminfo) -lt 50 ] && [ $i -lt 45 ] && [ -f /tmp/a9boot.pid ]; do sleep 1; i=$((i+1)); done; sh "$D/zram.sh" >> $L 2>&1; }
  S=awake; P=; while [ -f /tmp/a9boot.pid ]; do sleep 1; n=$(cat /tmp/a9boot.state 2>/dev/null); [ "$n" = "$S" ] && continue; S=$n
      if [ "$n" = nap ]; then say "Android naps."; killall kobosound-bt 2>/dev/null; [ -n "$HP" ] && { kill $HP 2>/dev/null; sh "$D/headphones.sh" off & }; usbaudio_off; killall -CONT dhcpcd 2>/dev/null
          ip rule add from all lookup main pref 5000 2>/dev/null               # Android's network rules stay; this puts the Kobo's own in front of them
          # Android took the Kobo's address away. Kobo's network program notices when it goes on, gives everything up and stays there: Wi-Fi is on, but the
          # reader has no internet ("no internet connection" in Discover). So it has to log in again (dhcpcd -n), until there is a way out.
          # Only when Wi-Fi is on: if the reader switched it off (saving power), it also switches it on again by itself.
          ( i=0; while [ $i -lt 10 ]; do sleep 2; i=$((i+1)); [ "$(cat /tmp/a9boot.state 2>/dev/null)" = nap ] || exit; link || continue
              ip route show table main | grep -q "^default" && { echo "$(cut -d' ' -f1 /proc/uptime) nap: the reader has internet again (check $i)" >> $L; exit; }
              if pidof dhcpcd >/dev/null; then dhcpcd -n $N; elif [ $i -ge 4 ]; then dhcpcd -t 30 $N; fi </dev/null >/dev/null 2>&1; done
            echo "$(cut -d' ' -f1 /proc/uptime) nap: $(link && echo "Wi-Fi is on, but the reader has NO internet address" || echo "Wi-Fi was switched off by the reader")" >> $L ) &
          # when the reader is back on its feet: everything Android had in compressed memory goes to the storage too, and the reader gets room
          ( sleep 12; renice -n 10 $(sh -c "echo \$PPID") >/dev/null 2>&1; swapoff /dev/zram0 2>/dev/null && echo 1 > /sys/block/zram0/reset; "$D/a9boot" squeeze 120; echo "$(cut -d' ' -f1 /proc/uptime) nap: $(awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo) MB free for the reader" >> $L; savelog ) & P=$!
      elif [ "$n" = awake ]; then fast 15; say "Android is awake."; [ -n "$P" ] && kill $P 2>/dev/null; killall swapoff 2>/dev/null; P=; ip rule del from all lookup main pref 5000 2>/dev/null; killall -STOP dhcpcd 2>/dev/null
          ip -4 addr flush dev $N 2>/dev/null                                 # Android slept through the change: without its address it asks for a new one at once and is online again
          sh "$D/zram.sh" >> $L 2>&1
          if [ ! -d /sim ] || [ -S /tmp/audio.a2dp_ctrl ]; then /tmp/kobosound-bt </dev/null >/dev/null 2>>$L & sh "$D/headphones.sh" watch </dev/null >/dev/null 2>&1 & HP=$!; fi
          [ -d /sim ] || [ ! -f "$D/usbaudio.ok" ] || { sh "$D/usbaudio.sh" watch </dev/null >/dev/null 2>&1 & UA=$!; }
      fi; done
  kobo_rules; killall kobosound-bt 2>/dev/null; [ -n "$HP" ] && { kill $HP 2>/dev/null; sh "$D/headphones.sh" off; }; usbaudio_off; killall -CONT dhcpcd 2>/dev/null; sh "$D/zram.sh" off; [ -n "$NAP" ] && swapoff $SWAP; say "Android stopped."
  savelog
  # The first start after an install ends by itself once Android is set up and the apps are in (kobo-settings.sh leaves kobo/restart): start again.
  if [ -n "$INST" ] && [ -n "$PAUSE" ] && mount -o loop,noatime "$D/data9.img" $M 2>/dev/null; then F=; [ -f $M/kobo/restart ] && F=1 && rm -f $M/kobo/restart; sync; umount $M
      [ -n "$F" ] && { say "Android is set up: starting it again."; rm -f $BUSY; A9_OWN= setsid sh "$D/start-android.sh" </dev/null >/dev/null 2>&1 & exit 0; }; fi
  [ -z "$PAUSE" ] && restart ) </dev/null >/dev/null 2>&1 &
exit 0
