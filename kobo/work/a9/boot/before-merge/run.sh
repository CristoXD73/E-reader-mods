# run.sh SECONDS : rebuild, copy in, restart Android in the simulator, fetch the log
S=/Users/cristo/kobo-android/kobo/work; B=$S/a9/boot; D=/mnt/onboard/.adds/android9
$S/v/bin/python3 -m ziglang cc -target arm-linux-musleabihf -mcpu=cortex_a7 -static -Os -s -o $B/a9boot $B/a9boot.c 2>&1 | grep error
$S/v/bin/python3 -m ziglang cc -target arm-linux-musleabihf -mcpu=cortex_a7 -static -Os -s -o $B/a9screen $B/a9screen.c 2>&1 | grep error
python3 bin/kobosim sh '[ -f /tmp/a9boot.pid ] && kill $(cat /tmp/a9boot.pid); for i in 1 2 3 4 5 6 7 8 9 10; do [ -f /tmp/a9boot.pid ] || break; sleep 1; done; tail -2 /tmp/a9boot.log; cat /proc/sys/vm/overcommit_memory'
[ -n "$FRESH" ] && python3 bin/kobosim push $B/data9.img.gz $D/data9.img.gz >/dev/null && python3 bin/kobosim sh "cd $D; gunzip -c data9.img.gz > data9.img; rm data9.img.gz"
for f in a9boot a9screen android.conf manifest.xml $X; do python3 bin/kobosim push $B/$f $D/$f >/dev/null; done
python3 bin/kobosim sh "sync; echo 3 > /proc/sys/vm/drop_caches; grep MemAvail /proc/meminfo; [ -f $D/zram.sh ] && sh $D/zram.sh; $D/a9boot $D; sleep $1; ps -o pid,user,rss,comm 2>/dev/null | head -0; gzip -c /tmp/a9boot.log > /tmp/l.gz; grep -E 'MemAvail|^MemFree' /proc/meminfo"
python3 bin/kobosim pull /tmp/l.gz $B/l.gz >/dev/null; gunzip -c $B/l.gz > $B/log; wc -l $B/log
