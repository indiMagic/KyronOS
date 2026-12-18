"""Writes azure_certs.c for the Azure Pod: the DigiCert root that the hub's certificate chains to,
and this board's own certificate and private key. The device files are read from
~/.embrinos/azure/ and never stored in the repository.

    python tools/azure-certs.py out.c
"""
import pathlib
import sys

root = pathlib.Path(__file__).resolve().parent.parent
device = pathlib.Path.home() / ".embrinos" / "azure"
parts = [
    ("azure_root_ca", root / "third_party" / "certs" / "DigiCertGlobalRootG2.pem"),
    ("azure_device_cert", device / "device-cert.pem"),
    ("azure_device_key", device / "device-key.pem"),
]
lines = ["/* Made by tools/azure-certs.py. Do not edit and do not commit. */"]
for name, path in parts:
    if not path.exists():
        sys.exit(f"missing {path}")
    text = path.read_text().replace("\r\n", "\n")
    body = "".join(f'    "{l}\\n"\n' for l in text.strip().split("\n"))
    lines.append(f"const char {name}[] =\n{body};")
    lines.append(f"const unsigned {name}_size = sizeof {name};")
pathlib.Path(sys.argv[1]).write_text("\n".join(lines) + "\n")
