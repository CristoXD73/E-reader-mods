#!/bin/bash
# Builds mGBA 0.10.5 (work/gba/dl/mgba-0.10.5, MPL-2.0) for the Kobo: 32-bit ARM, static, musl -> work/gba/build/libmgba.a
set -e; cd "$(dirname "$0")/../../.."
S=work/gba/dl/mgba-0.10.5; B=work/gba/build; mkdir -p $B/gen/mgba $B/obj
cat > $B/gen/mgba/flags.h <<'F'
#ifndef FLAGS_H
#define FLAGS_H
#define M_CORE_GBA
#define M_CORE_GB
#define MINIMAL_CORE 1
#define DISABLE_THREADING
#define HAVE_LOCALTIME_R
#define HAVE_STRDUP
#define HAVE_STRNDUP
#define HAVE_STRLCPY
#define HAVE_LOCALE
#endif
F
cat > $B/gen/version.c <<'F'
#include <mgba/core/version.h>
MGBA_EXPORT const char* const gitCommit = "0.10.5";
MGBA_EXPORT const char* const gitCommitShort = "0.10.5";
MGBA_EXPORT const char* const gitBranch = "0.10.5";
MGBA_EXPORT const int gitRevision = -1;
MGBA_EXPORT const char* const binaryName = "mgba";
MGBA_EXPORT const char* const projectName = "mGBA";
MGBA_EXPORT const char* const projectVersion = "0.10.5";
F
L=""
for f in bitmap-cache cache-set cheats config core directories input interface lockstep log map-cache mem-search rewind serialize sync tile-cache timing; do L="$L $S/src/core/$f.c"; done
for f in circle-buffer configuration convolve crc32 formatting gbk-table hash memory patch-fast patch-ips patch-ups patch ring-fifo string table text-codec vfs; do L="$L $S/src/util/$f.c"; done
for f in vfs-dirent vfs-fd vfs-mem vfs-fifo; do L="$L $S/src/util/vfs/$f.c"; done
L="$L $(ls $S/src/gba/*.c $S/src/gba/cart/*.c $S/src/gba/extra/*.c $S/src/gba/cheats/*.c $S/src/gb/*.c $S/src/gb/renderers/*.c $S/src/gb/sio/*.c $S/src/gb/extra/*.c $S/src/arm/*.c $S/src/sm83/*.c)"
L="$L $S/src/gba/renderers/cache-set.c $S/src/gba/renderers/common.c $S/src/gba/renderers/software-bg.c $S/src/gba/renderers/software-mode0.c $S/src/gba/renderers/software-obj.c $S/src/gba/renderers/video-software.c"
L="$L $S/src/gba/sio/gbp.c $S/src/gba/sio/joybus.c $S/src/gba/sio/lockstep.c"
L="$L $S/src/third-party/inih/ini.c $S/src/third-party/blip_buf/blip_buf.c $S/src/platform/posix/memory.c $B/gen/version.c"
cat > $B/cc1.sh <<F
#!/bin/bash
o=$B/obj/\$(echo "\$1" | sed "s|^.*/src/||; s|^.*/gen/|gen/|; s|/|_|g; s|\\.c\$|.o|")
[ "\$o" -nt "\$1" ] && exit 0
work/v/bin/python3 -m ziglang cc -target arm-linux-musleabihf -mcpu=cortex_a7 -O2 -ffunction-sections -fdata-sections -w -std=gnu11 -DBUILD_STATIC -DMGBA_STANDALONE -D_GNU_SOURCE -DHAVE_LOCALE -DHAVE_LOCALTIME_R -DHAVE_STRDUP -DHAVE_STRNDUP -DHAVE_STRLCPY -DM_CORE_GBA -DM_CORE_GB -DMINIMAL_CORE=1 -DDISABLE_THREADING -I$B/gen -I$S/include -I$S/src -c "\$1" -o "\$o" 2>\$o.err || echo "FAILED \$1: \$(head -c 400 \$o.err)"
F
chmod +x $B/cc1.sh
echo $L | tr ' ' '\n' | grep . | xargs -P 8 -n 1 $B/cc1.sh
rm -f $B/libmgba.a; work/v/bin/python3 -m ziglang ar rcs $B/libmgba.a $B/obj/*.o; ls -la $B/libmgba.a
