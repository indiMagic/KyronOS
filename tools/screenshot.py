#!/usr/bin/env python3
"""Turn a raw 800x480 RGB565 framebuffer dump into a PNG: screenshot.py <dump.bin> <out.png>"""
import struct
import sys
import zlib

WIDTH, HEIGHT = 800, 480


def png(raw: bytes) -> bytes:
    rows = bytearray()
    for y in range(HEIGHT):
        rows.append(0)
        for (p,) in struct.iter_unpack("<H", raw[y * WIDTH * 2:(y + 1) * WIDTH * 2]):
            r, g, b = p >> 11, (p >> 5) & 63, p & 31
            rows += bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", WIDTH, HEIGHT, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(bytes(rows))) + chunk(b"IEND", b""))


if __name__ == "__main__":
    with open(sys.argv[1], "rb") as f:
        data = f.read()
    with open(sys.argv[2], "wb") as f:
        f.write(png(data))
