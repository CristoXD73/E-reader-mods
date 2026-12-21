#!/bin/sh
# chess.sh : opens Chess (Chess.com tuned for the e-ink screen: the app a9.chess in .adds/chess) on the Kobo's Android. From the Chess button in
# Kobo's menu (chess.nm). Android not running: it starts as with the Audible button, but opens Chess instead of Audible. Android napping: it wakes
# up and Chess comes to the front. Leaving works as with Audible: the round Home button.
D=/mnt/onboard/.adds/android9; APP=a9.chess/.Main; L=/tmp/start-android.log
say(){ echo "$*"; echo "$(cut -d' ' -f1 /proc/uptime) chess: $*" >> $L; }
# Android's own zygote: not one of its children, which carry the same name for a moment after they are made
zygote(){ for p in $(pidof zygote); do [ "$(cat /proc/$(awk '/^PPid/{print $2}' /proc/$p/status 2>/dev/null)/comm 2>/dev/null)" = zygote ] || { echo $p; return; }; done; }
# a command inside Android, with Android's tools and their settings (as bin/a9 does)
android(){ Z=$(zygote); [ -n "$Z" ] || return 1; E=$(tr '\0' '\n' < /proc/$Z/environ | grep -E '^(BOOTCLASSPATH|SYSTEMSERVERCLASSPATH|ANDROID_[A-Z_]*|EXTERNAL_STORAGE|PATH)=' | tr '\n' ' ')
    chroot /proc/$Z/root /system/bin/env $E /system/bin/sh -c "$1"; }
running(){ [ -f /tmp/a9boot.pid ] && kill -0 "$(cat /tmp/a9boot.pid)" 2>/dev/null; }
[ -f $D/start-android.sh ] || { say "Android is not on this Kobo."; exit 1; }
if running; then WAS=1; else WAS=; fi
sh $D/start-android.sh; R=$?          # 1: start-android.sh has a message for the menu to show (also "first start: please wait")
# The rest goes on in the background: the reader that started this is paused in a moment.
( trap '' HUP PIPE
  if [ -z "$WAS" ]; then
      # A new start: before Android has finished starting, tell it to open Chess rather than Audible (kobo-settings.sh reads kobo.open then)
      i=0; until [ -n "$(zygote)" ] || [ $i -ge 180 ]; do sleep 1; i=$((i+1)); done
      i=0; until android "setprop kobo.open $APP" 2>/dev/null || [ $i -ge 30 ]; do sleep 1; i=$((i+1)); done
      i=0; until [ "$(android 'getprop sys.boot_completed' 2>/dev/null)" = 1 ] || [ $i -ge 300 ]; do sleep 2; i=$((i+1)); done
      sleep 5
  else
      # napping: start-android.sh wakes it (at once, or when Wi-Fi is on); Chess comes to the front once it is awake
      i=0; until [ "$(cat /tmp/a9boot.state 2>/dev/null)" = awake ] || [ $i -ge 60 ]; do sleep 1; i=$((i+1)); done
  fi
  # Chess to the front (if kobo-settings.sh opened it already, this only brings it forward)
  android "am start -n $APP" 2>&1 | tail -n 1 | sed 's/^/chess: /' >> $L
) </dev/null >/dev/null 2>&1 &
exit $R
