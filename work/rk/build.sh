set -e; python3 mkdtb.py "$1" $(stat -f %z "$2"); dtc -q -I dts -O dtb sim.dts -o sim.dtb
../v/bin/python -m ziglang cc -target arm-freestanding-eabi -mcpu=cortex_a7 -nostdlib -static -Wl,-T,stub.ld stub.S -o kobo-kernel.elf
