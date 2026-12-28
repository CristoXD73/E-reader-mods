#!/bin/sh
# headphones.sh watch | off | list : Bluetooth headphones for Audible (or a GBA game: WHILE=file to watch instead of a9boot.pid), while Kobo's reader is paused.
# Kobo's Bluetooth service (mtkbtd, "com.kobo.mtk.bluedroid") is a program of its own and takes these commands over D-Bus; the names and their order come from the
# service itself and from kobo.koplugin's notes. Pairing new headphones is done once, in Kobo's own Bluetooth menu. This only switches on and connects what is paired.
# NEVER load the radio's drivers here: if anything but Kobo's reader does that, the first power-on crashes the Kobo. No /dev/stpbt = the reader has not done it yet.
L=/tmp/start-android.log; S=com.kobo.mtk.bluedroid; MINE=/tmp/a9bt.mine; A=/org/bluez/hci0
say(){ echo "$(cut -d' ' -f1 /proc/uptime) headphones: $*" >> $L; }
d(){ t=$1; shift; dbus-send --system --print-reply --reply-timeout=$t "$@" 2>&1; }
running(){ d 3000 --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner string:$S | grep -q 'boolean true'; }   # asking the service itself would start it
power(){ d 8000 --dest=$S $A org.freedesktop.DBus.Properties.Set string:org.bluez.Adapter1 string:Powered variant:boolean:$1 >/dev/null; }
powered(){ running && d 3000 --dest=$S $A org.freedesktop.DBus.Properties.Get string:org.bluez.Adapter1 string:Powered | grep -q 'boolean true'; }
# the paired ones, one a line: PATH CONNECTED NAME
list(){ running || return; d 5000 --dest=$S / org.freedesktop.DBus.ObjectManager.GetManagedObjects | awk '
    function out(){ if(p!=""&&pa=="true") print p, (c=="true"?"yes":"no"), n; p=""; pa=c=n=k="" }
    /object path "/ { out(); split($0,q,"\""); if(q[2]~/\/dev_[0-9A-Fa-f_]+$/) p=q[2]; next }
    /variant/ { if(k=="Paired") pa=$NF; else if(k=="Connected") c=$NF; else if(k=="Name"){ split($0,q,"\""); n=q[2] } k=""; next }
    /^ *string "/ { split($0,q,"\""); k=q[2] } END { out() }'; }
on(){ [ -e /dev/stpbt ] || { say "Bluetooth has not been used since the Kobo was switched on: connect them once in Kobo's own menu"; return 1; }
    powered && return 0; d 15000 --dest=$S / com.kobo.bluetooth.BluedroidManager1.On >/dev/null; power true; sleep 1
    powered && { : > $MINE; say "Bluetooth switched on"; return 0; }; say "Bluetooth did not switch on"; return 1; }
case $1 in
list) list;;
off) [ -f $MINE ] && { rm -f $MINE; running && { power false; d 8000 --dest=$S / com.kobo.bluetooth.BluedroidManager1.Off >/dev/null; say "Bluetooth switched off again"; }; };;   # only if it was switched on here
watch) on || exit 1; was=; try=0; while [ -f ${WHILE:-/tmp/a9boot.pid} ] || [ $try -lt 4 ]; do
        l=$(list); if [ -z "$l" ]; then [ "$was" = none ] || say "none are paired: pair them once in Kobo's own Bluetooth menu"; was=none; try=$((try+1)); sleep 20; continue; fi
        if echo "$l" | grep -q '^[^ ]* yes'; then [ "$was" = yes ] || say "connected"; was=yes; try=0; sleep 20; continue; fi
        [ "$was" = yes ] && say "the connection is gone"; was=no; try=$((try+1))
        for p in $(echo "$l" | cut -d' ' -f1); do r=$(d 12000 --dest=$S $p org.bluez.Device1.Connect); case $r in
            *AlreadyConnected*) list | grep -q "^$p yes" || { d 3000 --dest=$S $A org.bluez.Adapter1.StartDiscovery >/dev/null; sleep 5; d 3000 --dest=$S $A org.bluez.Adapter1.StopDiscovery >/dev/null; };;   # a left-over of the last connection: a search clears it
            *Error*) [ $try -le 3 ] && say "try $try: $(echo "$r" | head -n 1 | cut -c1-110)";; esac; sleep 3; list | grep -q '^[^ ]* yes' && break; done
        [ $try -lt 8 ] && sleep 5 || sleep 45; done;;
*) echo "headphones.sh watch | off | list"; exit 1;; esac
exit 0
