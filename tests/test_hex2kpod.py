"""Host tests for tools/hex2kpod.py. Run: python -m unittest discover tests"""
import importlib.util
import pathlib
import unittest

path = pathlib.Path(__file__).resolve().parents[1] / "tools" / "hex2kpod.py"
spec = importlib.util.spec_from_file_location("hex2kpod", path)
hex2kpod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hex2kpod)


def record(kind, offset, data=b""):
    body = bytes([len(data), offset >> 8, offset & 0xFF, kind]) + data
    return ":" + (body + bytes([-sum(body) & 0xFF])).hex().upper()


class HexTest(unittest.TestCase):
    def test_addresses_and_gaps(self):
        text = "\n".join([record(4, 0, b"\x97\x00"), record(0, 0x10, b"ab"),
                          record(0, 0x14, b"cd"), record(1, 0)])
        self.assertEqual(hex2kpod.read_hex(text), (0x97000010, b"ab\0\0cd"))

    def test_damage_is_rejected(self):
        good = record(0, 0, b"ab")
        for text in (good, good[:-2] + "00\n" + record(1, 0), "hello", record(1, 0),
                     good + "\n" + record(4, 0, b"\x10\x00") + "\n" + good + "\n" + record(1, 0)):
            with self.subTest(text=text), self.assertRaises(ValueError):
                hex2kpod.read_hex(text)


if __name__ == "__main__":
    unittest.main()
