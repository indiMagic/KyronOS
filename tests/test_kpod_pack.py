"""Host tests for tools/kpod-pack.py. Run: python -m unittest discover tests"""
import importlib.util
import pathlib
import unittest
import zlib

path = pathlib.Path(__file__).resolve().parents[1] / "tools" / "kpod-pack.py"
spec = importlib.util.spec_from_file_location("kpod_pack", path)
kpod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(kpod)

FLASH = 0x97000000


def image(**changes):
    size = kpod.HEADER.size + kpod.ICON_BYTES + 16
    fields = dict(magic=kpod.MAGIC, version=2, arch=1, major=0, minor=2, flash=FLASH, size=size,
                  icon=kpod.HEADER.size, ram=0xD0400000, ram_size=4096, stack=1024, heap=1024,
                  entry=FLASH + size - 15, crc=0, name=b"Test")
    fields.update(changes)
    return kpod.HEADER.pack(*fields.values()) + bytes(kpod.ICON_BYTES + 16)


class PackTest(unittest.TestCase):
    def test_crc_is_filled_in(self):
        out, _ = kpod.pack(image())
        stored = int.from_bytes(out[44:48], "little")
        self.assertEqual(stored, zlib.crc32(out[:44] + bytes(4) + out[48:]))

    def test_bad_headers_are_rejected(self):
        for change in (dict(magic=0), dict(size=10), dict(entry=FLASH + 0x100000 + 1),
                       dict(entry=FLASH + kpod.HEADER.size), dict(icon=100000),
                       dict(stack=8192), dict(name=b"x" * 32)):
            with self.subTest(change=change), self.assertRaises(ValueError):
                kpod.pack(image(**change))

    def test_short_file_is_rejected(self):
        with self.assertRaises(ValueError):
            kpod.pack(b"KPOD")


if __name__ == "__main__":
    unittest.main()
