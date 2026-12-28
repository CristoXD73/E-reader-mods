#!/usr/bin/env python3
"""Create a sparse disk image with the same size and 12-partition layout as the real Kobo."""
import os, struct, sys, uuid, zlib
SEC = 512
TOTAL_KIB = 15335424                      # mmcblk0 in hardware-report.txt
PARTS_KIB = [512, 1024, 1024, 49152, 4096, 1024, 1024, 10240, 49152, 1048576, 1048576, 13093824]
LINUX = uuid.UUID("0FC63DAF-8483-4772-8E79-3D69D8477DE4")
FAT = uuid.UUID("EBD0A0A2-B9E5-4433-87C0-68B6B72699C7")

def main(path):
    total = TOTAL_KIB * 1024 // SEC
    entries, lba = b"", 2048
    for n, kib in enumerate(PARTS_KIB, 1):
        size = kib * 1024 // SEC
        kind = FAT if n == 12 else LINUX
        name = ("onboard" if n == 12 else f"p{n}").encode("utf-16-le").ljust(72, b"\0")
        entries += kind.bytes_le + uuid.uuid4().bytes_le + struct.pack("<QQQ", lba, lba + size - 1, 0) + name
        print(f"p{n}: start {lba} sectors {size}")
        lba += size
    assert lba <= total - 34, "partitions do not fit"
    entries = entries.ljust(128 * 128, b"\0")
    guid = uuid.uuid4().bytes_le
    def header(me, other, table):
        def pack(crc):
            return struct.pack("<8sIIIIQQQQ16sQIII", b"EFI PART", 0x10000, 92, crc, 0, me, other,
                               34, total - 34, guid, table, 128, 128, zlib.crc32(entries))
        return pack(zlib.crc32(pack(0))).ljust(SEC, b"\0")
    mbr = bytearray(SEC)
    mbr[446:462] = struct.pack("<B3sB3sII", 0, b"\0\2\0", 0xEE, b"\xff\xff\xff", 1, total - 1)
    mbr[510:] = b"\x55\xaa"
    with open(path, "xb") as f:           # refuses to overwrite an existing disk
        f.truncate(total * SEC)
        f.write(bytes(mbr) + header(1, total - 1, 2) + entries)
        f.seek((total - 33) * SEC)
        f.write(entries + header(total - 1, 1, total - 33))

main(sys.argv[1])
