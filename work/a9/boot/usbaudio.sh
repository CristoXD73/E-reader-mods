#!/bin/sh
# usbaudio.sh watch | off | test : USB headphones in the Kobo's USB-C port (a USB-C to 3.5 mm adapter with its own sound chip, or USB-C earphones).
# The port is normally a "device" (charging, computer). a9usb.ko (work/ks/usb) makes it a host that gives 5 V; then the kernel's USB sound driver
# makes the headphones a sound card, and kobosound-bt plays Android's sound to it (before Bluetooth). Rules, so that 5 V never meets a charger or computer:
#   - a host only while the port has no power of its own (a9usb.ko refuses otherwise as well)
#   - a host with nothing plugged in: every few seconds the 5 V goes off for a moment, to see whether a charger or computer came instead; if so: back
#   - headphones pulled out: the same look at once
#   - the battery starts charging while a host (the Kobo charging from its own 5 V): back to normal, and no more tries until Android starts again
# watch: while Android runs (started by start-android.sh, like headphones.sh), or while the file $WHILE is there (the GBA player's sound.sh)   off: back to normal now
# test: one try for a first look, log in /tmp/a9usb-test.log: waits for the cable to come out, becomes a host, plays three notes on headphones
D=$(cd "$(dirname "$0")" && pwd); L=/tmp/start-android.log; P=/proc/a9usb
say(){ echo "$(cut -d' ' -f1 /proc/uptime) usb-headphones: $*" >> ${LOG:-$L}; }
st(){ cat $P 2>/dev/null; }
mode(){ st | cut -d' ' -f1; }
mv(){ v=$(st | sed -n 's/.*mv=\([-0-9]*\).*/\1/p'); echo ${v:--1}; }
pw(){ st | sed -n 's/.*power=\([-0-9]*\).*/\1/p'; }
bat(){ echo "battery $(cat /sys/class/power_supply/bd71827_bat/status 2>/dev/null) $(( $(cat /sys/class/power_supply/bd71827_bat/current_now 2>/dev/null || echo 0) / 1000 )) mA"; }
charging(){ [ "$(cat /sys/class/power_supply/bd71827_bat/status 2>/dev/null)" = Charging ]; }
devices(){ ls /sys/bus/usb/devices 2>/dev/null | grep -v -e '^usb' -e ':'; }          # what is plugged in (not the port itself, not its parts)
names(){ for x in $(devices); do f=/sys/bus/usb/devices/$x; echo "$(cat $f/manufacturer 2>/dev/null) $(cat $f/product 2>/dev/null) ($(cat $f/idVendor 2>/dev/null):$(cat $f/idProduct 2>/dev/null))"; done | tr '\n' ';'; }
load(){ [ -e $P ] || insmod "$D/a9usb.ko" 2>/dev/null; [ -e $P ]; }
free_port(){ [ "$(pw)" = 0 ] && [ "$(mv)" -ge 0 ] && [ "$(mv)" -lt 3000 ]; }          # nothing powers the port
host(){ free_port && echo host > $P 2>/dev/null; }
device(){ case "$(mode)" in host*) echo device > $P 2>/dev/null;; esac; }
cab(){ st | sed -n 's/.*cable=\([-0-9]*\).*/\1/p'; }
# someone else's 5 V on the port? Only while a host with nothing plugged in: our 5 V off, watch the voltage fall (it takes a moment), ours on again.
# 0 = yes (then the port stays without our 5 V), 1 = no
look(){ echo vbus0 > $P 2>/dev/null || return 1; i=0; while [ $i -lt 15 ]; do usleep 100000; [ "$(mv)" -lt 3000 ] && break; i=$((i+1)); done
    [ -n "$LOOKLOG" ] && say "look: $(mv) mV after $((i*100)) ms with our 5 V off"
    echo vbus1 > $P 2>/dev/null && return 1; say "power on the port ($(mv) mV): a charger or computer"; return 0; }

case $1 in
watch)
    # The Kobo cannot power the port itself (its 5 V switch, GPIO 27, is wired to nothing: 25 mV measured on 2026-12-17), so headphones only work
    # with outside power: a USB-C splitter with a charging port and a charger on it, the headphones on the splitter. Then the port has power but no
    # computer; after 5 s of that, try being a host on that power ("hostext") for 6 s. Headphones there: stay. Nothing: back to normal charging, and
    # no new try until the power goes away and comes back.
    load || { say "the port switch (a9usb.ko) did not load"; exit 1; }
    trap 'device; exit 0' TERM INT; had=; tried=; since=
    while [ -f ${WHILE:-/tmp/a9boot.pid} ]; do
        if [ "$(mode)" = hostext ]; then
            if [ -n "$(devices)" ]; then [ -z "$had" ] && say "plugged in: $(names)"; had=1
            else [ -n "$had" ] && say "pulled out: back to normal charging"; device; had=; tried=1; fi
            sleep 2; continue; fi
        if [ "$(pw)" != 0 ] || [ "$(mv)" -ge 3000 ]; then
            if [ -z "$tried" ] && [ "$(cab)" != 1 ]; then
                t=$(cut -d. -f1 /proc/uptime); since=${since:-$t}
                if [ $((t - since)) -ge 5 ]; then tried=1
                    if echo hostext > $P 2>/dev/null; then say "outside power, no computer: a host on that power, looking for headphones"
                        i=0; while [ $i -lt 12 ] && [ -z "$(devices)" ]; do usleep 500000; i=$((i+1)); done
                        [ -z "$(devices)" ] && { say "no headphones on the splitter: back to normal charging"; device; }; fi; fi; fi
        else tried=; since=; fi
        sleep 2
    done
    device;;
off) [ -e $P ] && { device; rmmod a9usb 2>/dev/null; }; :;;
test)
    LOG=/tmp/a9usb-test.log; LOOKLOG=1; : > $LOG
    load || { say "a9usb.ko did not load"; exit 1; }
    say "start: $(st); $(bat)"; say "waiting up to 20 minutes for the cable to be pulled out"
    i=0; while [ $i -lt 1200 ] && ! free_port; do sleep 1; i=$((i+1)); done
    free_port || { say "the cable stayed in: nothing done"; rmmod a9usb; exit 1; }
    sleep 2; say "cable out: $(st); $(bat)"
    host || { say "host refused: $(st)"; rmmod a9usb; exit 1; }
    sleep 2; say "host: $(st); $(bat); plugged in: $(names)"
    dmesg | grep -iE "xhci|usb|mtu3|ssusb|a9usb|snd|vbus|bd7182|charg" | tail -30 >> $LOG
    t=0; played=0; had=; looked=
    while [ $t -lt 240 ]; do
        if charging; then say "the battery charges from the port's own 5 V: $(st); $(bat)"; break; fi
        d=$(devices)
        if [ -n "$d" ] && [ -z "$had" ]; then had=1; say "plugged in: $(names)"; dmesg | grep -iE "usb|snd|audio" | tail -12 >> $LOG; fi
        if [ -n "$had" ] && [ -z "$d" ]; then say "pulled out"; break; fi
        if [ -z "$d" ] && [ $((t % 5)) = 4 ]; then look && { say "stopped: power on the port"; break; }; fi
        if [ $played -lt 3 ] && ls /sys/class/sound/ 2>/dev/null | grep -q '^pcmC.*p$'; then
            [ $played = 0 ] && { sleep 1; say "sound card: $(cat /proc/asound/cards | tr -s ' ' | tr '\n' '|')"; cat /proc/asound/card*/stream0 2>/dev/null | head -30 >> $LOG; }
            "$D/kobosound-bt" --tone 2>>$LOG; played=$((played+1)); sleep 2; fi
        [ $((t % 15)) = 0 ] && say "t=$t s: $(st); $(bat)"
        sleep 1; t=$((t+1))
    done
    device; sleep 2; say "back to normal: $(st); $(bat)"; rmmod a9usb; say "test over";;
*) echo "usbaudio.sh watch | off | test"; exit 1;;
esac
exit 0
