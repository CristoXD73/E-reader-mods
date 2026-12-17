D=/mnt/onboard/.adds/android9; rm -f $D/system9.img $D/audible.apk $D/screen.raw $D/hello* $D/a9hello $D/show.sh $D/start.sh $D/wifi.xml
ip link set eth0 up; ip addr add 10.0.2.15/24 dev eth0 2>/dev/null; sleep 1
for f in "$@"; do wget -q -O $D/$f http://10.0.2.2:47990/$f && echo "$f $(wc -c < $D/$f)" || echo "FAIL $f"; done
ip addr del 10.0.2.15/24 dev eth0; ip link set eth0 down; sync; echo done
