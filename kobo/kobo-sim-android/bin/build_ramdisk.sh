#!/bin/bash
# Rebuild device/ramdisk.gz for Kobo's own 4.9.77 kernel (one add-on driver, the rest is built in).
set -e; cd "$(dirname "$0")/.."; cp guest/init build/rd/init; chmod 755 build/rd/init; mkdir -p build/rd/guest; cp guest/{start,ui,setup,hwconfig,links,sleeper} build/rd/guest/
(cd build/rd && find . | cpio -o -H newc --quiet | gzip -1) > device/ramdisk-real.gz
