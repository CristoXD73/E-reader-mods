#!/bin/sh
# Android check for Kobo. Reads system information and writes ONE report file.
# It starts nothing, stops nothing and changes no settings.
# Serial numbers, network names and addresses are left out.
PATH="/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin:$PATH"
R="${CHK_ROOT:-}"                       # only set when testing on a computer
OUT="${CHK_OUT:-/mnt/onboard/.adds/androidcheck}"
[ -d "$OUT" ] || { echo "The report folder is missing."; exit 0; }
T="$OUT/report.tmp"
h() { echo; echo "##### $1"; }
show() { if [ -r "$R$1" ]; then cat "$R$1" 2>/dev/null; else echo "(missing) $1"; fi; }
{
echo "android-check 1"
h version;      show /proc/version
h uptime;       show /proc/uptime
h cpu;          show /proc/cpuinfo | grep -v -i '^serial'
h memory;       show /proc/meminfo
h swaps;        show /proc/swaps
h vm;           for f in overcommit_memory swappiness min_free_kbytes; do echo "$f $(show /proc/sys/vm/$f)"; done
h zram;         for f in disksize comp_algorithm mem_used_total; do echo "$f $(show /sys/block/zram0/$f)"; done
h filesystems;  show /proc/filesystems
h misc;         show /proc/misc
h modules;      show /proc/modules | awk '{print $1,$2,$3,$4}'
h partitions;   show /proc/partitions
h mounts;       show /proc/mounts | awk '{print $1,$2,$3,$4}'
h space;        [ -z "$R" ] && df -k 2>/dev/null
h cgroups;      show /proc/cgroups
h namespaces;   ls "$R/proc/self/ns" 2>/dev/null
h selinux;      show /sys/fs/selinux/enforce
h sound;        show /proc/asound/cards; show /proc/asound/pcm
h screen;       for f in name virtual_size bits_per_pixel stride rotate; do echo "$f $(show /sys/class/graphics/fb0/$f)"; done
h input;        show /proc/bus/input/devices | grep -E '^(N|H):'
h devices;      ls -l "$R/dev" 2>/dev/null | grep -i -E 'binder|ashmem|stp|bt|wmt|fb|snd|loop|zram|uinput|uhid|tun|fuse|tee|ion|mali|hwtcon|input|shm' | awk '{print $1,$3,$4,$5,$6,$NF}'
h bluetooth;    for d in /bin /sbin /usr/bin /usr/sbin /usr/local/bin /usr/local/Kobo /usr/lib; do ls "$R$d" 2>/dev/null | grep -i -E 'blue|btmtk|mtkbt|btservice|a2dp|^bsa|alsa|libasound|pulse' | sed "s|^|$d/|"; done
h programs;     for p in chroot unshare mount losetup mkswap swapon busybox modprobe; do if [ -n "$R" ]; then echo "$p test"; else command -v $p >/dev/null 2>&1 && echo "$p yes" || echo "$p no"; fi; done
h using_memory
# Program name and memory in kB, biggest first. No command lines.
for s in "$R"/proc/[0-9]*/status; do [ -r "$s" ] && awk '/^Name:/{n=$2} /^VmRSS:/{r=$2} /^VmSwap:/{w=$2} END{if(r)print r,w+0,n}' "$s" 2>/dev/null; done | sort -rn | head -n 25
h config
if [ -r "$R/proc/config.gz" ]; then zcat "$R/proc/config.gz" 2>/dev/null || gunzip -c "$R/proc/config.gz" 2>/dev/null || echo "(could not unpack)"
else echo "(missing) /proc/config.gz"; fi
echo; echo "##### end"
} > "$T" 2>/dev/null
if [ -s "$T" ] && mv "$T" "$OUT/report"; then sync; echo "Done. Plug the Kobo into your Mac and tell Claude."
else echo "The check could not save its report."; fi
exit 0
