#!/bin/sh
# sound.sh start | stop : game sound while kgba plays (kgba runs it; it lives next to kgba in .adds/gba). Uses Android's helpers in .adds/android9:
#   kobosound-bt  takes the sound (socket @kobo-sound) and plays it on USB headphones, or else on Bluetooth headphones
#   usbaudio.sh   makes the USB-C port a host while nothing powers it, so USB headphones can go in (needs a9usb.ko, and usbaudio.ok once tried)
#   headphones.sh switches Bluetooth on and connects the paired headphones, if Kobo's reader has used Bluetooth since the Kobo started
# They run while /tmp/kgba.sound is there (WHILE=), as they do for Android while /tmp/a9boot.pid is there. Only what is started here is stopped here.
A=/mnt/onboard/.adds/android9; F=/tmp/kgba.sound; L=/tmp/start-android.log
case $1 in
start)
    [ -d $A ] || exit 0; : > $F
    if ! pidof kobosound-bt >/dev/null && cp $A/kobosound-bt /tmp/kobosound-bt 2>/dev/null && chmod 755 /tmp/kobosound-bt; then
        /tmp/kobosound-bt </dev/null >/dev/null 2>>$L & echo "ks $!" >> $F; fi
    [ -f $A/a9usb.ko ] && [ -f $A/usbaudio.ok ] && { WHILE=$F sh $A/usbaudio.sh watch </dev/null >/dev/null 2>&1 & echo "ua $!" >> $F; }
    WHILE=$F sh $A/headphones.sh watch </dev/null >/dev/null 2>&1 & echo "hp $!" >> $F;;
stop)
    [ -f $F ] || exit 0; ks=$(awk '$1=="ks"{print $2}' $F); ua=$(awk '$1=="ua"{print $2}' $F); hp=$(awk '$1=="hp"{print $2}' $F); rm -f $F
    [ -n "$ks" ] && kill $ks 2>/dev/null
    [ -n "$ua" ] && { kill $ua 2>/dev/null; sh $A/usbaudio.sh off; }
    [ -n "$hp" ] && { kill $hp 2>/dev/null; sh $A/headphones.sh off; };;
*) echo "sound.sh start | stop"; exit 1;;
esac
exit 0
