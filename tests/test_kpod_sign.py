"""Host tests for tools/kpod-sign.py. Run: python -m unittest discover tests
With "--make DIR" it writes sign_vector.h for tests/test_sign.c, using a throw-away key."""
import importlib.util
import pathlib
import sys
import unittest

from cryptography.hazmat.primitives.asymmetric import ec

path = pathlib.Path(__file__).resolve().parents[1] / "tools" / "kpod-sign.py"
spec = importlib.util.spec_from_file_location("kpod_sign", path)
sign = importlib.util.module_from_spec(spec)
spec.loader.exec_module(sign)


class SignTest(unittest.TestCase):
    def test_signature_is_added_once(self):
        key = ec.generate_private_key(ec.SECP256R1())
        once = sign.signed(b"x" * 300, key)
        self.assertEqual(len(once), 300 + sign.TRAILER)
        self.assertEqual(len(sign.signed(once, key)), len(once))
        self.assertEqual(sign.strip(once), b"x" * 300)


def make(folder: str) -> None:
    key = ec.generate_private_key(ec.SECP256R1())
    data = sign.signed(bytes(range(256)) * 3 + b"end", key)
    public = sign.public_c(key).split('#include "sign.h"\n')[1]
    body = ",".join(str(b) for b in data)
    pathlib.Path(folder, "sign_vector.h").write_text(f"{public}static uint8_t file[] = {{{body}}};\n")


if __name__ == "__main__":
    if sys.argv[1:2] == ["--make"]:
        make(sys.argv[2])
    else:
        unittest.main()
