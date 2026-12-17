"""Host tests for tools/kpod-pack.py. Run: python -m unittest discover tests"""
import importlib.util
import pathlib
import unittest
import zlib

path = pathlib.Path(__file__).resolve().parents[1] / "tools" / "kpod-pack.py"
spec = importlib.util.spec_from_file_location("kpod_pack", path)
kpod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(kpod)

LOAD = 0xD0400000


def image(**changes):
    size = kpod.HEADER.size + 16
    fields = dict(magic=kpod.MAGIC, version=1, arch=1, major=0, minor=1, load=LOAD,
                  size=size, mem=size + 1024, entry=LOAD + kpod.HEADER.size + 1,
                  top=LOAD + size + 1024, stack=1024, crc=0, name=b"Test")
    fields.update(changes)
    return kpod.HEADER.pack(*fields.values()) + bytes(16)


class PackTest(unittest.TestCase):
    def test_crc_is_filled_in(self):
        out, _ = kpod.pack(image())
        stored = int.from_bytes(out[36:40], "little")
        self.assertEqual(stored, zlib.crc32(out[:36] + bytes(4) + out[40:]))

    def test_bad_headers_are_rejected(self):
        for change in (dict(magic=0), dict(size=10), dict(entry=LOAD + 0x10000 + 1),
                       dict(entry=LOAD + kpod.HEADER.size), dict(mem=10), dict(name=b"x" * 32)):
            with self.subTest(change=change), self.assertRaises(ValueError):
                kpod.pack(image(**change))

    def test_short_file_is_rejected(self):
        with self.assertRaises(ValueError):
            kpod.pack(b"KPOD")


if __name__ == "__main__":
    unittest.main()
