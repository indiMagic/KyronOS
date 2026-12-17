#!/usr/bin/env python3
"""Check a native Pod binary's header and write it out with its CRC-32 filled in."""
import struct
import sys
import zlib

HEADER = struct.Struct("<IHHHHIIIIIIIII32s")  # must match include/kyron/pod.h
MAGIC = 0x444F504B
CRC_OFFSET = 44
ICON_BYTES = 96 * 96 * 2


def pack(image: bytes) -> tuple[bytes, str]:
    """Return the image with its CRC set, and a one-line summary."""
    if len(image) < HEADER.size:
        raise ValueError("file is shorter than a Pod header")
    (magic, version, _arch, _major, _minor, flash, size, icon, ram, ram_size,
     stack, heap, entry, _crc, name) = HEADER.unpack_from(image)
    if magic != MAGIC or version != 2:
        raise ValueError("not a version 2 Pod image")
    if size != len(image):
        raise ValueError(f"header says {size} bytes, file has {len(image)}")
    if not flash + HEADER.size <= (entry & ~1) < flash + size or not entry & 1:
        raise ValueError("entry point is outside the image or not Thumb")
    if icon < HEADER.size or icon + ICON_BYTES > size:
        raise ValueError("icon is missing or outside the image")
    if stack + heap > ram_size:
        raise ValueError("memory sizes are inconsistent")
    if name[-1] != 0:
        raise ValueError("name is too long")

    out = bytearray(image)
    struct.pack_into("<I", out, CRC_OFFSET, 0)
    crc = zlib.crc32(out)
    struct.pack_into("<I", out, CRC_OFFSET, crc)
    text = name.split(b"\0")[0].decode()
    return bytes(out), (f"{text}: {size} bytes of flash at 0x{flash:08X}, {ram_size} bytes of RAM "
                        f"(stack {stack}, heap {heap}), CRC {crc:08X}")


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: kpod-pack.py <pod.bin> <pod.kpod>", file=sys.stderr)
        return 2
    try:
        with open(sys.argv[1], "rb") as f:
            out, summary = pack(f.read())
    except (OSError, ValueError) as error:
        print(f"kpod-pack: {error}", file=sys.stderr)
        return 1
    with open(sys.argv[2], "wb") as f:
        f.write(out)
    print(summary)
    return 0


if __name__ == "__main__":
    sys.exit(main())
