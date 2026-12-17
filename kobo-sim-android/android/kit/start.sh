#!/bin/sh
# Starts the Android hello test in the background, from memory.
D=/mnt/onboard/.adds/android9
cp "$D/a9hello" /tmp/a9hello && chmod 755 /tmp/a9hello && exec /tmp/a9hello "$D" </dev/null >/dev/null 2>&1
