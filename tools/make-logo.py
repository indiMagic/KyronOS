#!/usr/bin/env python3
"""Draw the EmbrinOS logo: docs/brand/*.png and the boot picture of the kernel.

Needs Microsoft Edge (renders the shapes and the Inter lettering) and Pillow.
"""
import os
import pathlib
import subprocess
import tempfile
import time

from PIL import Image, ImageChops

ROOT = pathlib.Path(__file__).resolve().parents[1]
BRAND = ROOT / "docs" / "brand"
SPLASH = ROOT / "kernel" / "services" / "splash" / "logo.c"
EDGE = pathlib.Path(os.environ["ProgramFiles(x86)"]) / "Microsoft/Edge/Application/msedge.exe"
BLUE, NAVY, WHITE = "#0B5FFF", "#0C1D3A", "#FFFFFF"


def mark(colour):
    """Four tiles of side 88 with a gap of 16; the first has its corner cut."""
    def tile(x, y):
        return f'<rect x="{x}" y="{y}" width="88" height="88" rx="10"/>'

    first = "M0,31 L31,0 H78 Q88,0 88,10 V78 Q88,88 78,88 H10 Q0,88 0,78 Z"
    return (f'<svg width="192" height="192" viewBox="0 0 192 192" fill="{colour}">'
            f'<path d="{first}"/>{tile(104, 0)}{tile(0, 104)}{tile(104, 104)}</svg>')


def page(mark_colour, text_colour, stacked):
    font = (ROOT / "docs" / "guide" / "Inter.ttf").as_uri()
    layout = ("flex-direction:column;gap:56px" if stacked else "flex-direction:row;gap:48px")
    return (f'<!DOCTYPE html><meta charset="utf-8"><style>'
            f'@font-face{{font-family:Inter;src:url({font});font-weight:100 900}}'
            f'body{{margin:0;width:100vw;height:100vh;display:flex;align-items:center;'
            f'justify-content:center;{layout}}}'
            f'div{{font:400 {80 if stacked else 144}px/1 Inter;letter-spacing:-.015em;'
            f'color:{text_colour}}}b{{font-weight:650}}svg{{display:block;flex:none}}</style>'
            f'{mark(mark_colour)}<div><b>Embrin</b>OS</div>')


def wait_for(path):
    size = -1
    for _ in range(100):
        time.sleep(0.2)
        if path.exists() and path.stat().st_size == size and size > 0:
            return
        size = path.stat().st_size if path.exists() else -1
    raise RuntimeError("Edge wrote no picture")


def render(name, html, size, clear=True):
    """Screenshot html at twice the size, trimmed to what is drawn."""
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        source = pathlib.Path(folder) / "logo.html"
        source.write_text(html, encoding="utf-8")
        shot = pathlib.Path(folder) / "shot.png"
        subprocess.run([str(EDGE), "--headless=new", "--disable-gpu", "--no-first-run", "--allow-file-access-from-files",
                        f"--user-data-dir={folder}/profile", "--force-device-scale-factor=2",
                        "--default-background-color=00000000" if clear else "--hide-scrollbars",
                        f"--window-size={size[0]},{size[1]}", f"--screenshot={shot}",
                        source.as_uri()], check=True, capture_output=True, timeout=60)
        wait_for(shot)  # Edge may return before the file is there
        picture = Image.open(shot).convert("RGBA")
    box = picture.getchannel("A").getbbox()
    picture = picture.crop(box)
    picture.save(BRAND / name)
    return picture


def boot_picture(picture):
    """The stacked logo, 240 rows high on white, as runs of one colour."""
    width = round(picture.width * 240 / picture.height)
    small = picture.resize((width, 240), Image.LANCZOS)
    flat = Image.new("RGBA", small.size, "white")
    flat.alpha_composite(small)
    runs = []
    for y in range(240):
        x = 0
        while x < width:
            start = x
            r, g, b, _ = flat.getpixel((x, y))
            value = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
            while x < width:
                r, g, b, _ = flat.getpixel((x, y))
                if ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3) != value:
                    break
                x += 1
            if value != 0xFFFF:
                runs.append((start, y, x - start, value))
    rows = "".join(f"    {{{x}, {y}, {n}, 0x{c:04X}}},\n" for x, y, n, c in runs)
    SPLASH.write_text(
        "/* Written by tools/make-logo.py: the EmbrinOS logo on white, as runs of pixels. */\n"
        '#include "splash.h"\n\n'
        f"const uint16_t splash_logo_width = {width}, splash_logo_height = 240;\n\n"
        f"const splash_run_t splash_logo[] = {{\n{rows}}};\n\n"
        f"const uint32_t splash_logo_runs = {len(runs)};\n", newline="\n")
    print(f"boot picture {width}x240, {len(runs)} runs, {len(runs) * 8} bytes")


def main():
    BRAND.mkdir(exist_ok=True)
    stacked = render("logo.png", page(BLUE, NAVY, True), (700, 500))
    render("logo-horizontal.png", page(BLUE, NAVY, False), (1100, 300))
    render("logo-horizontal-white.png", page(WHITE, WHITE, False), (1100, 300))
    render("mark.png", mark(BLUE).replace("<svg", '<svg style="display:block;margin:20px"'), (260, 260))
    boot_picture(stacked)


if __name__ == "__main__":
    main()
