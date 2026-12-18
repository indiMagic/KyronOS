#!/usr/bin/env python3
"""Build every EmbrinOS PDF with the logo and cover of docs/BRANDING.md.

  python tools/make-docs.py

Needs Microsoft Edge and PyMuPDF. The specification has no source text: its original is kept in
docs/source and gets a new cover and the logo on each page.
"""
import pathlib
import re
import subprocess
import tempfile

import fitz

ROOT = pathlib.Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"
GUIDE = DOCS / "guide"
AUTHOR, COMPANY, EMAIL = "Indeep Sidhu", "Codewave Labs, Canada", "indeep@indeepsidhu.com"
DATE = "17 December 2026"


def screens(names):
    cells = "".join(f'<img src="img/{n}.png" alt="">' for n in names)
    return f'<div class="cv-screens cv-{len(names)}">{cells}</div>'


LAYERS = """<div class="cv-layers">
<div class="a"><b>User programs</b><span>Pods: sandboxed apps on external flash</span></div>
<div class="k"><b>Kernel</b><span>FreeRTOS, KGate, services: the same on every board</span></div>
<div class="h"><b>Hardware</b><span>Drivers for one microcontroller and board</span></div></div>"""


def cover(kind, title, lead, version, art):
    return f"""<section class="cv">
<div class="cv-tiles"><i></i><i></i><i></i><i></i></div>
<img class="cv-logo" src="../brand/logo-horizontal-white.png" alt="EmbrinOS">
<div class="cv-kind">{kind}</div>
<h1>{title}</h1>
<p class="cv-lead">{lead}</p>
{art}
<div class="cv-foot">
<div><span>Author</span><b>{AUTHOR}</b></div>
<div><span>Company</span><b>{COMPANY}</b></div>
<div><span>Email</span><b>{EMAIL}</b></div>
<div><span>Release</span><b>{version}<br>{DATE}</b></div>
</div>
</section>"""


COVERS = {
    "guide.html": cover("Guide", "The EmbrinOS<br>Guide",
                        "What it is, what has been built, how to use it and how to make your own apps.",
                        "Guide 2.0", screens(["home1"])),
    "sdk.html": cover("Developer kit", "Software<br>Development Kit",
                      "Write, build, sign and install apps for EmbrinOS on the STM32H747I-DISCO.",
                      "SDK 0.10", screens(["calculator", "paint", "skyglide", "sound"])),
    "srs-cover.html": cover("KY-SRS-001", "Software<br>Requirements<br>Specification",
                            "Two boards, one kernel, sandboxed apps. Written when EmbrinOS was named "
                            "KyronOS; the text keeps that name.", "Version 2.0", LAYERS),
}


def print_pdf(source, out):
    subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                    str(GUIDE / "build-pdf.ps1"), "-Source", source, "-Out", out], check=True)


def specification():
    with tempfile.TemporaryDirectory() as folder:
        page = GUIDE / "srs-cover.html"
        page.write_text('<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">'
                        '<title>EmbrinOS SRS</title><link rel="stylesheet" href="../brand/cover.css">'
                        '<style>@page{size:letter;margin:0}body{margin:0}.cv{width:215.9mm;height:279.4mm}'
                        '.cv .cv-kind{margin-top:22mm}</style></head><body>\n'
                        + COVERS["srs-cover.html"] + "\n</body></html>\n", encoding="utf-8")
        made = DOCS / "srs-cover.pdf"
        print_pdf(page.name, made.name)
        page.unlink()
        spec = fitz.open(DOCS / "source" / "KyronOS_SRS-original.pdf")
        front = fitz.open(made)
        spec.delete_page(0)
        for sheet in spec:  # the logo, small, at the middle of the bottom margin
            middle, foot = sheet.rect.width / 2, sheet.rect.height
            sheet.insert_image(fitz.Rect(middle - 40, foot - 34, middle + 40, foot - 18),
                               filename=str(DOCS / "brand" / "logo-horizontal.png"))
        spec.insert_pdf(front, start_at=0, to_page=0)
        spec.set_metadata({"title": "EmbrinOS Software Requirements Specification v2.0",
                           "author": f"{AUTHOR}, {COMPANY}"})
        out = pathlib.Path(folder) / "spec.pdf"
        spec.save(out, garbage=3, deflate=True)
        spec.close()
        front.close()
        made.unlink()
        (DOCS / "KyronOS_SRS.pdf").write_bytes(out.read_bytes())


def main():
    for source, out in (("guide.html", "EmbrinOS_Guide.pdf"), ("sdk.html", "EmbrinOS_SDK.pdf")):
        path = GUIDE / source
        text = path.read_text(encoding="utf-8")
        text, found = re.subn(r"<!--cover-->.*?<!--/cover-->",
                              lambda _: f"<!--cover-->\n{COVERS[source]}\n<!--/cover-->", text,
                              flags=re.S)
        assert found == 1, source
        path.write_text(text, encoding="utf-8", newline="\n")
        print_pdf(source, out)
    specification()


if __name__ == "__main__":
    main()
