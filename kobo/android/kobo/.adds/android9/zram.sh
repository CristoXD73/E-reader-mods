#!/bin/sh
# zram.sh [MB] : compressed swap in memory for Android on the Kobo. Run as root before a9boot.
# Kobo's kernel has zram built in (lzo) but nothing switches it on. Android's idle memory compresses to
# about a third, so MB of swap costs roughly MB/3 of real memory, capped at MAXMB below.
# Also sets what Android itself uses with zram: swap rather than drop code (swappiness 100), and read
# back one page at a time (page-cluster 0: compressed pages need no read-ahead).
# zram.sh file PATH MB : a swap file on the storage, used after zram is full and for everything that sleeps (made once; needs MB + 150 MB free space)
# zram.sh off : switch it off and put the Kobo's settings back.   Default MB: 256.
Z=/sys/block/zram0; D=/dev/zram0; MB=${1:-256}; MAXMB=110
# Kobo's busybox has no mkswap, so write its header by hand: version 1 and the last page number at
# byte 1024, the signature at the end of the first 4 KB page. The rest of a fresh zram disk is zeros.
le32() { printf "$(printf '\\%03o\\%03o\\%03o\\%03o' $(($1 & 255)) $(($1 >> 8 & 255)) $(($1 >> 16 & 255)) $(($1 >> 24 & 255)))"; }
head_() { { le32 1; le32 $(($2 * 256 - 1)); } | dd of=$1 bs=1 seek=1024 conv=notrunc 2>/dev/null; printf SWAPSPACE2 | dd of=$1 bs=1 seek=4086 conv=notrunc 2>/dev/null; }
if [ "$MB" = file ]; then
    F=$2; S=$3; grep -q "^$F " /proc/swaps && exit 0
    if [ "$(ls -l $F 2>/dev/null | awk '{print $5}')" != $((S * 1048576)) ]; then      # (not wc -c: busybox would read all of it)
        rm -f $F; [ "$(df -m "$(dirname $F)" | awk 'NR==2{print $4}')" -ge $((S + 150)) ] || { echo "no room for a swap file"; exit 1; }
        dd if=/dev/zero of=$F bs=1M count=$S 2>/dev/null && chmod 600 $F || { rm -f $F; echo "swap file not made"; exit 1; }
    fi
    head_ $F $S; swapon -p 1 $F || exit 1; grep "^$F " /proc/swaps; exit 0
fi
if [ "$MB" = off ]; then
    swapoff $D 2>/dev/null; echo 1 > $Z/reset; echo 60 > /proc/sys/vm/swappiness; echo 3 > /proc/sys/vm/page-cluster; exit 0
fi
grep -q "^$D " /proc/swaps && { echo "zram already on"; exit 0; }
[ -b $D ] || { echo "no zram in this kernel"; exit 1; }
echo 1 > $Z/reset
echo lzo > $Z/comp_algorithm
echo $((MAXMB * 1024 * 1024)) > $Z/mem_limit
echo $((MB * 1024 * 1024)) > $Z/disksize || exit 1
head_ $D $MB
swapon -p 10 $D || exit 1
echo 100 > /proc/sys/vm/swappiness
echo 0 > /proc/sys/vm/page-cluster
grep "^$D " /proc/swaps
