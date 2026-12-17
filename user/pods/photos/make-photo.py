#!/usr/bin/env python3
"""Draws the sample photo.png: a lake at sunset. Needs Pillow."""
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

W, H, SHORE = 1600, 864, 560
random.seed(7)


def mix(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


def bands(draw, top, bottom, stops):
    for y in range(top, bottom):
        t = (y - top) / (bottom - top) * (len(stops) - 1)
        i = min(int(t), len(stops) - 2)
        draw.line([0, y, W, y], fill=mix(stops[i], stops[i + 1], t - i))


def ridge(draw, base, height, step, colour):
    points = [(x, base - height * random.uniform(0.35, 1.0)) for x in range(-step, W + 2 * step, step)]
    draw.polygon(points + [(W + step, SHORE), (-step, SHORE)], fill=colour)


sky = Image.new('RGB', (W, H))
d = ImageDraw.Draw(sky)
bands(d, 0, SHORE, [(28, 42, 84), (96, 82, 132), (226, 124, 108), (255, 198, 122)])
d.ellipse([990, 300, 1170, 480], fill=(255, 232, 170))
ridge(d, SHORE - 40, 300, 180, (118, 84, 122))
ridge(d, SHORE - 10, 220, 130, (74, 56, 96))
ridge(d, SHORE, 110, 70, (38, 34, 62))

water = sky.crop((0, 0, W, SHORE)).transpose(Image.FLIP_TOP_BOTTOM).crop((0, 0, W, H - SHORE))
water = water.filter(ImageFilter.GaussianBlur(3))
sky.paste(Image.blend(water, Image.new('RGB', water.size, (14, 24, 52)), 0.3), (0, SHORE))
for _ in range(260):
    y = random.randint(SHORE + 6, H - 1)
    x = random.gauss(1080, 40 + (y - SHORE) * 0.5)
    length = random.randint(12, 60)
    d.line([x - length / 2, y, x + length / 2, y], fill=(255, 208, 140), width=3)

for x in list(range(20, 420, 46)) + list(range(1420, 1600, 50)):
    tall = random.randint(110, 230)
    base = H - random.randint(20, 110)
    for k in range(4):
        y = base - tall + k * tall // 5
        half = 18 + k * 12
        d.polygon([(x, y), (x - half, y + tall // 3), (x + half, y + tall // 3)], fill=(12, 16, 28))
    d.rectangle([x - 5, base - tall // 4, x + 5, H], fill=(12, 16, 28))
d.polygon([(0, H), (0, H - 90), (260, H - 60), (520, H)], fill=(12, 16, 28))
d.polygon([(W, H), (W, H - 100), (1420, H - 50), (1250, H)], fill=(12, 16, 28))

sky.resize((800, 432), Image.LANCZOS).save(Path(__file__).with_name('photo.png'))
