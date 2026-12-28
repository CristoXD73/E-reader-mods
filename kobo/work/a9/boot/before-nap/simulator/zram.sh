#!/bin/sh
# zram.sh [MB] : compressed swap in memory for Android on the Kobo. Run as root before a9boot.
# Kobo's kernel has zram built in (lzo) but nothing switches it on. Android's idle memory compresses to
# about a third, so MB of swap costs roughly MB/3 of real memory, capped at MAXMB below.
# Also sets what Android itself uses with zram: swap rather than drop code (swappiness 100), and read
# back one page at a time (page-cluster 0: compressed pages need no read-ahead).
# zram.sh off : switch it off and put the Kobo's settings back.   Default MB: 256.
Z=/sys/block/zram0; D=/dev/zram0; MB=${1:-256}; MAXMB=110
if [ "$MB" = off ]; then
    swapoff $D 2>/dev/null; echo 1 > $Z/reset; echo 60 > /proc/sys/vm/swappiness; echo 3 > /proc/sys/vm/page-cluster; exit 0
fi
grep -q "^$D " /proc/swaps && { echo "zram already on"; exit 0; }
[ -b $D ] || { echo "no zram in this kernel"; exit 1; }
echo 1 > $Z/reset
echo lzo > $Z/comp_algorithm
echo $((MAXMB * 1024 * 1024)) > $Z/mem_limit
echo $((MB * 1024 * 1024)) > $Z/disksize || exit 1
# Kobo's busybox has no mkswap, so write its header by hand: version 1 and the last page number at
# byte 1024, the signature at the end of the first 4 KB page. The rest of a fresh zram disk is zeros.
le32() { printf "$(printf '\\%03o\\%03o\\%03o\\%03o' $(($1 & 255)) $(($1 >> 8 & 255)) $(($1 >> 16 & 255)) $(($1 >> 24 & 255)))"; }
{ le32 1; le32 $((MB * 256 - 1)); } | dd of=$D bs=1 seek=1024 conv=notrunc 2>/dev/null
printf SWAPSPACE2 | dd of=$D bs=1 seek=4086 conv=notrunc 2>/dev/null
swapon $D || exit 1
echo 100 > /proc/sys/vm/swappiness
echo 0 > /proc/sys/vm/page-cluster
grep "^$D " /proc/swaps
