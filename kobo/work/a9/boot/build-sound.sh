# build-sound.sh : makes kobocodec (decoder starter), audio.primary.default.so (Android's sound driver) and kobosound (passes the sound on)
S=/Users/cristo/kobo-android/kobo/work; B=$S/a9/boot; L=$S/a9/lib; cd $B; Z="$S/v/bin/python3 -m ziglang"; D=/opt/homebrew/opt/e2fsprogs/sbin/debugfs
F="-mcpu=cortex_a7 -marm -O2 -fPIC -ffreestanding -fno-builtin -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-exceptions -fno-sanitize=all"
[ -f $L/libc.so ] || $D -R "dump /lib/libc.so $L/libc.so" $S/a9/slim/system9.img 2>/dev/null
$Z cc -target arm-linux-musleabi $F -c -o /tmp/kobocodec.o kobocodec.c &&
$Z ld.lld -pie -z max-page-size=4096 --hash-style=both --allow-shlib-undefined -dynamic-linker /system/bin/linker -e _start -s -o kobocodec /tmp/kobocodec.o $L/libstagefright_omx.so "$L/android.hardware.media.omx@1.0.so" $L/libhidltransport.so $L/libc.so
[ -f kobohal.c ] && $Z cc -target arm-linux-musleabi $F -shared -nostdlib -fvisibility=hidden -Wl,-z,max-page-size=4096 -Wl,-soname,audio.primary.default.so -o audio.primary.default.so kobohal.c
[ -f kobosound.c ] && $Z cc -target arm-linux-musleabihf -mcpu=cortex_a7 -static -Os -s -o kobosound kobosound.c
ls -la kobocodec audio.primary.default.so kobosound
# the real Kobo's version: ordinary Linux program (glibc 2.17 or newer). libpthread must be loaded first: Kobo's Bluetooth driver uses it without saying so
[ -f kobosound-bt.c ] && $Z cc -target arm-linux-gnueabihf.2.17 -mcpu=cortex_a7 -O2 -s -Wl,--no-as-needed -o kobosound-bt kobosound-bt.c -lpthread -ldl -lm && ls -la kobosound-bt
