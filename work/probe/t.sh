SH=$1; F=$(mktemp -d); mkdir -p $F/proc/{1,22,333,sys/vm,self/ns,bus/input,asound} $F/sys/class/graphics/fb0 $F/sys/block/zram0 $F/dev $F/usr/sbin $F/out
printf 'processor : 0\nmodel name : ARMv7\nSerial : SECRETSERIAL\n' > $F/proc/cpuinfo
printf 'MemTotal: 500000 kB\nMemAvailable: 300000 kB\n' > $F/proc/meminfo
echo "console=ttyS0 androidboot.serialno=SECRETSERIAL" > $F/proc/cmdline
printf 'I: Bus\nN: Name="touch"\nU: Uniq=SECRETSERIAL\nH: Handlers=event1\n' > $F/proc/bus/input/devices
printf 'Name:\tnickel\nVmRSS:\t 120000 kB\nVmSwap:\t 5 kB\n' > $F/proc/22/status; printf 'Name:\tinit\nVmRSS:\t 900 kB\n' > $F/proc/1/status; printf 'Name:\tkthread\n' > $F/proc/333/status
printf 'CONFIG_ANDROID=y\nCONFIG_ASHMEM=y\n' | gzip > $F/proc/config.gz; echo hwtcon > $F/sys/class/graphics/fb0/name; touch $F/dev/binder $F/dev/ashmem $F/usr/sbin/mtkbtd
find $F -type f ! -path '*/out/*' -exec shasum {} + | sort > $F.before
CHK_ROOT=$F CHK_OUT=$F/out $SH ./check.sh; find $F -type f ! -path '*/out/*' -exec shasum {} + | sort | cmp - $F.before && echo "PASS nothing else changed"
ls $F/out; grep -c SECRET $F/out/report | sed 's/^/secrets in report: /'; grep -A3 -E '##### (using_memory|config|cpu|bluetooth|input|memory)' $F/out/report; tail -1 $F/out/report
echo "-- folder missing:"; CHK_ROOT=$F CHK_OUT=$F/none $SH ./check.sh
