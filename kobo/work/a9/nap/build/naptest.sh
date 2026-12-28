D=/mnt/onboard/.adds/android9; F=/tmp/frz; m(){ grep -E "^(MemFree|MemAvailable|SwapFree|AnonPages|SwapTotal)" /proc/meminfo | awk '{printf "%s %d  ",$1,$2/1024}'; echo; }
up(){ cut -d' ' -f1 /proc/uptime; }
case $1 in
swap) [ -f $D/swap.img ] || dd if=/dev/zero of=$D/swap.img bs=1M count=${2:-384} 2>/dev/null; 
  le32() { printf "$(printf '\\%03o\\%03o\\%03o\\%03o' $(($1 & 255)) $(($1 >> 8 & 255)) $(($1 >> 16 & 255)) $(($1 >> 24 & 255)))"; }
  { le32 1; le32 $((384 * 256 - 1)); } | dd of=$D/swap.img bs=1 seek=1024 conv=notrunc 2>/dev/null; printf SWAPSPACE2 | dd of=$D/swap.img bs=1 seek=4086 conv=notrunc 2>/dev/null; sync
  swapon -p 5 $D/swap.img 2>&1 || swapon $D/swap.img; cat /proc/swaps;;
nap) mkdir -p $F; grep -q " $F cgroup" /proc/mounts || mount -t cgroup -o freezer none $F; mkdir -p $F/a9; echo "before:"; m
  P=$(cat /tmp/a9boot.pid)
  for r in 1 2; do for p in $(for q in /proc/[0-9]*; do [ -d $q/root/data/kobo ] && echo ${q#/proc/}; done | grep -vx $P); do echo $p > $F/a9/cgroup.procs 2>/dev/null; done; done; wc -l < $F/a9/cgroup.procs
  a=$(up); echo FROZEN > $F/a9/freezer.state; i=0; while [ "$(cat $F/a9/freezer.state)" != FROZEN ] && [ $i -lt 50 ]; do i=$((i+1)); sleep 0.1; echo FROZEN > $F/a9/freezer.state; done; echo "frozen: $(cat $F/a9/freezer.state) after $(echo "$(up) - $a" | bc 2>/dev/null) ($a -> $(up))";;
out) a=$(up); swapoff /dev/zram0; echo "zram emptied $a -> $(up)"; m; cat /proc/swaps;;
wake) a=$(up); echo THAWED > $F/a9/freezer.state; echo "$a -> $(up) $(cat $F/a9/freezer.state)"; m;;
mem) m; cat /proc/swaps;;
esac
