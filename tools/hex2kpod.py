#!/usr/bin/env python3
"""Make a signed .kpod from the Intel HEX file of a Pod.

  hex2kpod.py app.hex [-o app.kpod] [--elf app.elf] [--no-sign]

The HEX file must be a Pod built with the EmbrinOS SDK: it starts with the Pod header. Firmware
written for the bare chip cannot be turned into a Pod. A HEX file does not say which words are
addresses, so without --elf (from the same build) the Menu can only install the app at the flash
address it was linked for.
"""
import argparse
import importlib.util
import pathlib
import struct
import sys

LIMIT = 16 * 1024 * 1024  # more than the Pod flash: a wider spread of addresses is not a Pod


def tool(name: str):
    """Another tool of this folder, as a module (their file names have a dash)."""
    # In hex2kpod.exe (tools/build-exe.ps1) they are unpacked into a folder of their own.
    folder = (pathlib.Path(sys._MEIPASS) / "tools" if getattr(sys, "frozen", False)
              else pathlib.Path(__file__).parent)
    path = folder / (name + ".py")
    spec = importlib.util.spec_from_file_location(name.replace("-", "_"), path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def read_hex(text: str) -> tuple[int, bytes]:
    """The lowest address and the bytes from there; gaps are zero, as objcopy -O binary has them."""
    chunks = []
    base = 0
    ended = False
    for number, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line:
            continue
        try:
            if ended or line[0] != ":":
                raise ValueError
            record = bytes.fromhex(line[1:])
            count, offset, kind = record[0], (record[1] << 8) | record[2], record[3]
            data = record[4:-1]
            if len(data) != count or sum(record) & 0xFF:
                raise ValueError
        except (ValueError, IndexError):
            raise ValueError(f"line {number} is not a valid HEX record") from None
        if kind == 0:
            chunks.append((base + offset, data))
        elif kind == 1:
            ended = True
        elif kind == 2:
            base = int.from_bytes(data, "big") << 4
        elif kind == 4:
            base = int.from_bytes(data, "big") << 16
        elif kind not in (3, 5):  # the start address is in the Pod header
            raise ValueError(f"line {number} has unknown record type {kind}")
    if not ended or not chunks:
        raise ValueError("the file is cut short or holds no data")
    low = min(at for at, _ in chunks)
    high = max(at + len(data) for at, data in chunks)
    if high - low > LIMIT:
        raise ValueError(f"data is spread from 0x{low:08X} to 0x{high:08X}: not a Pod")
    image = bytearray(high - low)
    for at, data in chunks:
        image[at - low:at - low + len(data)] = data
    return low, bytes(image)


def convert(text: str, elf: bytes | None = None) -> tuple[bytes, str]:
    """The unsigned .kpod contents and a one-line summary."""
    pack = tool("kpod-pack")
    low, image = read_hex(text)
    out, summary = pack.pack(image)
    linked = struct.unpack_from("<I", out, 12)[0]
    if linked != low:
        raise ValueError(f"the header says 0x{linked:08X} but the data starts at 0x{low:08X}")
    if elf is not None:
        offsets = pack.relocations(elf, out)
        out += pack.table(offsets)
        summary += f", movable ({len(offsets)} addresses)"
    else:
        summary += f", installs only at 0x{low:08X}"
    return out, summary


def main() -> int:
    parser = argparse.ArgumentParser(description="Make a signed .kpod from a Pod's HEX file.")
    parser.add_argument("hex", type=pathlib.Path)
    parser.add_argument("-o", "--output", type=pathlib.Path)
    parser.add_argument("--elf", type=pathlib.Path)
    parser.add_argument("--no-sign", action="store_true")
    args = parser.parse_args()
    output = args.output or args.hex.with_suffix(".kpod")
    try:
        out, summary = convert(args.hex.read_text("ascii"),
                               args.elf.read_bytes() if args.elf else None)
        if not args.no_sign:
            sign = tool("kpod-sign")
            if not sign.key_path().exists():
                raise ValueError(f"no signing key at {sign.key_path()} (or use --no-sign)")
            key = sign.load()
            if sign.public_c(key) != sign.PUBLIC.read_text():
                raise ValueError("the signing key does not match the public key in the kernel")
            out = sign.signed(out, key)
        output.write_bytes(out)
    except (OSError, ValueError) as error:
        print(f"hex2kpod: {error}", file=sys.stderr)
        return 1
    print(summary)
    print(f"{output}: {'NOT signed; the Menu will refuse it' if args.no_sign else 'signed'}")
    return 0


if __name__ == "__main__":
    try:
        status = main()
    finally:
        # A file dropped on the exe opens a window that would vanish before it can be read.
        if getattr(sys, "frozen", False) and len(sys.argv) <= 2 and sys.stdin and sys.stdin.isatty():
            input("Press Enter to close.")
    sys.exit(status)
