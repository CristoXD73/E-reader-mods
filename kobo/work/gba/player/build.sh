#!/bin/bash
# kgba for the Kobo: mGBA (build-mgba.sh first) + the player -> work/gba/player/kgba
set -e; cd "$(dirname "$0")/../../.."; S=work/gba/dl/mgba-0.10.5; B=work/gba/build
[ -f $B/libmgba.a ] || work/gba/player/build-mgba.sh
work/v/bin/python3 -m ziglang cc -target arm-linux-musleabihf -mcpu=cortex_a7 -O2 -static -s -Wall -Wno-unused-function -Wno-unused-variable \
  -DBUILD_STATIC -DMGBA_STANDALONE -D_GNU_SOURCE -DHAVE_LOCALE -DHAVE_LOCALTIME_R -DHAVE_STRDUP -DHAVE_STRNDUP -DHAVE_STRLCPY -DM_CORE_GBA -DM_CORE_GB -DMINIMAL_CORE=1 -DDISABLE_THREADING \
  -I$B/gen -I$S/include -I$S/src -o work/gba/player/kgba work/gba/player/kgba.c $B/libmgba.a -lm -lpthread -Wl,--gc-sections
ls -la work/gba/player/kgba
