#!/bin/bash
# Unpack the Kobo firmware onto the virtual system partition. Log: build/install.log
cd "$(dirname "$0")/.."; rm -f build/install.log
qemu-system-arm -M virt,highmem=off -cpu cortex-a7 -smp 2 -m 512 -display none -serial file:build/install.log -monitor none -nic none -no-reboot \
 -kernel device/vmlinuz -initrd device/ramdisk.gz -append "console=ttyAMA0 quiet sim.install" \
 -drive file=device/kobo.img,format=raw,if=none,id=d0 -device virtio-blk-pci,drive=d0 \
 -drive file=downloads/firmware/unzipped/KoboRoot.tgz,format=raw,if=none,id=d1,readonly=on -device virtio-blk-pci,drive=d1 </dev/null >build/qemu.log 2>&1 &
Q=$!
for i in $(seq 1 240); do
  caffeinate -t 1; kill -0 $Q 2>/dev/null || break
  grep -q 'install finished\|no system disk\|panic' build/install.log 2>/dev/null && { caffeinate -t 4; break; }
done
kill $Q 2>/dev/null; wait $Q 2>/dev/null
grep -q 'install finished' build/install.log && echo INSTALLED || echo FAILED
