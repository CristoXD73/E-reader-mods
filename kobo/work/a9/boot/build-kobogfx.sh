# build-kobogfx.sh : makes libkobogfx.so (LD_PRELOAD graphics stand-in) and libGLES_android.so (no-driver EGL)
S=/Users/cristo/kobo-android/kobo/work; B=$S/a9/boot; cd $B
zc() { $S/v/bin/python3 -m ziglang cc -target arm-linux-musleabi -mfloat-abi=softfp -mfpu=neon-vfpv4 -marm -O2 -fPIC -shared -nostdlib -ffreestanding -fno-builtin -fomit-frame-pointer -fvisibility=hidden -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-exceptions -Wl,-z,max-page-size=4096 "$@"; }
zc -Wl,-soname,libdl.so -fvisibility=default -o stub/libdl.so stubdl.c
zc -Wl,-soname,libkobogfx.so -o libkobogfx.so kobogfx.c stub/libdl.so
# the installed one was tested with Audible's sign-in page: only rebuild it when its source changed
[ koboegl.c -nt libGLES_android.so ] && zc -Wl,-soname,libGLES_android.so -o libGLES_android.so koboegl.c
