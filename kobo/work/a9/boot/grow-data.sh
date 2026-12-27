#!/bin/sh
# grow-data.sh [MB] : make Android's storage (data9.img, 1 GB at first) bigger, by default to 2048 MB, for apps like Chrome.
# Only while Android is stopped. Checks the file system first (e2fsck), then lengthens the file and grows the file system into it
# (resize2fs). Both tools are Android's own, run from system9.img, which is mounted read-only for the purpose. Nothing is deleted.
D=/mnt/onboard/.adds/android9; S=/tmp/a9grow; N=${1:-2048}; I=$D/data9.img
[ -f /tmp/a9boot.pid ] && kill -0 "$(cat /tmp/a9boot.pid)" 2>/dev/null && { echo "Android is running: stop it first."; exit 1; }
for b in /sys/block/loop*/loop/backing_file; do grep -q 'data9.img' "$b" 2>/dev/null && { echo "data9.img is still in use ($b)."; exit 1; }; done
have=$(( $(wc -c < $I) / 1048576 )); [ $have -ge $N ] && { echo "data9.img is already $have MB."; exit 0; }
free=$(df -k /mnt/onboard | awk 'NR==2{print int($4/1024)}'); [ $free -gt $((N - have + 500)) ] || { echo "Only $free MB free on the Kobo."; exit 1; }
undo(){ umount $S/dev $S/proc $S/data $S/system 2>/dev/null; rmdir $S/dev $S/proc $S/data $S/system $S 2>/dev/null; }
# a small root in /tmp with system9.img as /system (Android's programs look for /system/bin/linker), this folder as /data
mkdir -p $S/system $S/data $S/proc $S/dev && mount -o loop,ro $D/system9.img $S/system && mount --bind $D $S/data && mount -t proc proc $S/proc && mount --bind /dev $S/dev || { undo; echo "Could not prepare Android's tools."; exit 1; }
echo "Checking Android's storage..."; chroot $S /system/bin/e2fsck -f -y /data/data9.img; r=$?
[ $r -le 1 ] || { undo; echo "The check found problems it could not mend ($r): nothing was changed."; exit 1; }
echo "Lengthening it from $have to $N MB..."; dd if=/dev/zero of=$I bs=1048576 seek=$have count=$((N - have)) conv=notrunc 2>/dev/null && sync || { undo; echo "Could not lengthen the file."; exit 1; }
chroot $S /system/bin/resize2fs /data/data9.img; r=$?; sync; undo
[ $r = 0 ] && echo "Android's storage is now $N MB." || { echo "resize2fs failed ($r)."; exit 1; }
