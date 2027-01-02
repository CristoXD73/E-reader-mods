#!/bin/bash
# test_pins_names.sh FEED.xml ...   checks names and feeds, with the compiler watching every access to memory
set -e
F=/root/x4-opt/firmware; H=/mnt/c/Users/YOU/Xteink-Simulator/source; J=$(find /root/x4-newsim /root/x4-opt/firmware/.pio -type d -path '*ArduinoJson/src' 2>/dev/null | head -1)
mkdir -p /tmp/pinsinc/activities; rm -rf /tmp/pinsinc/activities/pins; cp -r $H/pins /tmp/pinsinc/activities/pins
g++ -std=gnu++20 -g -O1 -fsanitize=address,undefined -DSIMULATOR -I/tmp/pinsinc -I$F/src -I$F/lib/Manga/src -I"$J" $H/test_pins_names.cpp /tmp/pinsinc/activities/pins/PinFeed.cpp $F/src/manga/WebPages.cpp -o /tmp/pins_names
/tmp/pins_names "$@"
