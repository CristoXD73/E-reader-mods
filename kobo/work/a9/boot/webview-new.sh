#!/bin/sh
# webview-new.sh [APK] | --undo : put a newer Android web engine (Chromium's SystemWebView, 138 = the last for Android 9) into system9.img in
# place of the 2019 one (77), so pages that need a modern engine (Chess.com) work inside apps. Only while Android is stopped.
# The newer engine is bigger, so the image grows first: e2fsck, then resize2fs, Android's own tools, copied to /tmp so they do not run from the
# image being changed. The old engine is kept as .adds/chess/webview-77.apk; --undo puts it back. Nothing else in the image changes.
D=/mnt/onboard/.adds/android9; I=$D/system9.img; K=/mnt/onboard/.adds/chess; OLD=$K/webview-77.apk; NEW=${1:-$K/SystemWebView.apk}
T=/tmp/a9tools; M=/tmp/a9sys; W=app/webview/webview.apk
[ -f /tmp/a9boot.pid ] && kill -0 "$(cat /tmp/a9boot.pid)" 2>/dev/null && { echo "Android is running: stop it first."; exit 1; }
for b in /sys/block/loop*/loop/backing_file; do grep -q 'system9.img' "$b" 2>/dev/null && { echo "system9.img is still in use ($b)."; exit 1; }; done
done_(){ umount $M 2>/dev/null; for d in dev proc data; do umount $T/$d 2>/dev/null; done
    grep -q " $T/" /proc/mounts && { echo "Something is still attached under $T: left as it is."; return; }   # never delete through a mount
    rm -f $T/system/bin/* $T/system/lib/*; rmdir $T/system/bin $T/system/lib $T/system $T/data $T/proc $T/dev $T $M 2>/dev/null; }
put(){   # $1 = the apk to put in
    mount -o loop,rw $I $M || { done_; echo "Could not open system9.img for writing."; exit 1; }
    [ -f $OLD ] || cp $M/$W $OLD || { done_; echo "Could not keep the old engine."; exit 1; }
    rm -f $M/$W.new; c=$(md5sum < $M/$W); s=$(md5sum < "$1")
    [ "$c" = "$s" ] && { done_; echo "$(basename "$1") is already Android's web engine."; return 0; }
    # the one in the image goes only if a copy of it is kept outside: the 2019 one (webview-77.apk) or the new one (SystemWebView.apk)
    [ "$c" = "$(md5sum < $OLD)" ] || { [ -f "$NEW" ] && [ "$c" = "$(md5sum < "$NEW")" ]; } || { done_; echo "The engine in the image is not one I know: left as it is."; exit 1; }
    rm -f $M/$W && cp "$1" $M/$W && chmod 644 $M/$W; sync
    a=$(md5sum < "$1"); b=$(md5sum < $M/$W); done_
    [ "$a" = "$b" ] && echo "Done: $(basename "$1") is Android's web engine now." || { echo "The copy differs: run again."; exit 1; }
}
mkdir -p $M
if [ "$1" = "--undo" ]; then [ -f $OLD ] || { echo "No old engine kept."; exit 1; }; put $OLD; exit 0; fi
[ -s "$NEW" ] || { echo "Missing: $NEW"; exit 1; }
mount -o loop,ro $I $M || { done_; echo "Could not open system9.img."; exit 1; }
free=$(df -k $M | awk 'NR==2{print int($4/1024)}'); cur=$(( $(wc -c < $M/$W) / 1048576 )); new=$(( $(wc -c < "$NEW") / 1048576 ))
mkdir -p $T/system/bin $T/system/lib $T/data $T/proc $T/dev
for f in bin/e2fsck bin/resize2fs bin/linker lib/libext2fs.so lib/libext2_blkid.so lib/libext2_uuid.so lib/libext2_quota.so lib/libext2_com_err.so \
         lib/libext2_e2p.so lib/libc++.so lib/libc.so lib/libdl.so lib/libsparse.so lib/libz.so lib/libm.so lib/ld-android.so lib/libbase.so lib/liblog.so; do
    cp -p $M/$f $T/system/$f || { done_; echo "Could not copy Android's tool $f."; exit 1; }; done
umount $M
grow=$(( new - cur + 40 - free ))                                       # 40 MB to spare afterwards
if [ $grow -gt 0 ]; then
    grow=$(( (grow + 31) / 32 * 32 )); have=$(( $(wc -c < $I) / 1048576 ))
    room=$(df -k /mnt/onboard | awk 'NR==2{print int($4/1024)}'); [ $room -gt $((grow + 500)) ] || { done_; echo "Only $room MB free on the Kobo."; exit 1; }
    mount --bind $D $T/data && mount -t proc proc $T/proc && mount --bind /dev $T/dev || { done_; echo "Could not prepare Android's tools."; exit 1; }
    echo "Checking the system image..."; chroot $T /system/bin/e2fsck -f -y /data/system9.img; r=$?
    [ $r -le 1 ] || { done_; echo "The check found problems it could not mend ($r): nothing was changed."; exit 1; }
    echo "Making it $grow MB bigger..."; dd if=/dev/zero of=$I bs=1048576 seek=$have count=$grow conv=notrunc 2>/dev/null && sync || { done_; echo "Could not lengthen the file."; exit 1; }
    chroot $T /system/bin/resize2fs /data/system9.img || { done_; echo "resize2fs failed."; exit 1; }
    sync; umount $T/dev $T/proc $T/data
fi
put "$NEW"
