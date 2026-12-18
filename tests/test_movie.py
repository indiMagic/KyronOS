"""The .emv packer of tools/movie.py, with made-up pictures and sound."""
import io
import pathlib
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tools"))
import movie  # noqa: E402


class Packing(unittest.TestCase):
    def test_pictures_are_split_at_their_ends(self):
        stream = io.BytesIO(b"\xff\xd8one\xff\xd9\xff\xd8two\xff\x00\xff\xd9")
        self.assertEqual(list(movie.pictures(stream)),
                         [b"\xff\xd8one\xff\xd9", b"\xff\xd8two\xff\x00\xff\xd9"])

    def test_sound_runs_ahead_and_nothing_is_lost(self):
        sound = bytes(range(256)) * 750  # one second
        jpegs = [b"\xff\xd8" + bytes([i]) * (i + 1) + b"\xff\xd9" for i in range(24)]
        with tempfile.TemporaryDirectory() as folder:
            raw, out = pathlib.Path(folder, "s"), pathlib.Path(folder, "m")
            raw.write_bytes(sound)
            with open(raw, "rb") as s, open(out, "wb") as o:
                self.assertEqual(movie.pack(o, iter(jpegs), s, 24), 24)
            data = out.read_bytes()
        magic, w, h, fps, _, frames, rate, sound_frames, largest, _ = movie.HEADER.unpack_from(data)
        self.assertEqual((magic, w, h, fps, frames, rate), (b"EMV1", 768, 432, 24, 24, 48000))
        self.assertEqual((sound_frames, largest), (48000, max(map(len, jpegs))))
        at, heard = movie.HEADER.size, b""
        for i, jpeg in enumerate(jpegs):
            sound_bytes, jpeg_bytes = struct.unpack_from("<II", data, at)
            at += 8
            heard += data[at:at + sound_bytes]
            at += sound_bytes
            self.assertEqual(data[at:at + jpeg_bytes], jpeg)
            at += (jpeg_bytes + 3) // 4 * 4
            self.assertGreaterEqual(len(heard) // 4, min(48000, (i + 1) * 2000 + 19200))
        self.assertEqual((at, heard), (len(data), sound))


if __name__ == "__main__":
    unittest.main()
