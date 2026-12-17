#!/usr/bin/env python3
"""Draws the 96x96 Pod icons: flat colours, no gradients. Needs Pillow."""
import math
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
BLACK, CARD, RAISED, GREY = (0, 0, 0), (24, 24, 24), (72, 72, 74), (142, 142, 147)
WHITE, BLUE, GREEN = (255, 255, 255), (10, 132, 255), (48, 209, 88)
ORANGE, RED, YELLOW = (255, 159, 10), (255, 69, 58), (255, 214, 10)


def icon(name, background, draw):
    image = Image.new('RGB', (384, 384), background)
    draw(ImageDraw.Draw(image))
    image.resize((96, 96), Image.LANCZOS).save(ROOT / 'user' / 'pods' / name / 'icon.png')


def star(cx, cy, r):
    return [(cx + (r if i % 2 == 0 else r * 0.42) * math.sin(i * math.pi / 5),
             cy - (r if i % 2 == 0 else r * 0.42) * math.cos(i * math.pi / 5)) for i in range(10)]


def calculator(d):
    d.rounded_rectangle([56, 50, 328, 118], 20, fill=CARD)
    for row in range(3):
        for col in range(3):
            x, y = 56 + col * 96, 146 + row * 68
            d.rounded_rectangle([x, y, x + 80, y + 54], 27, fill=ORANGE if col == 2 else RAISED)


def bricks(d):
    for row, colour in enumerate((RED, ORANGE, YELLOW)):
        for col in range(3):
            x, y = 50 + col * 98, 66 + row * 46
            d.rounded_rectangle([x, y, x + 88, y + 34], 8, fill=colour)
    d.ellipse([178, 236, 212, 270], fill=WHITE)
    d.rounded_rectangle([124, 300, 260, 328], 14, fill=WHITE)


def trail(d):
    d.line([80, 304, 80, 208, 208, 208, 208, 96, 304, 96], fill=GREEN, width=46, joint='curve')
    d.ellipse([276, 268, 332, 324], fill=RED)


def paint(d):
    for x, y, colour in ((132, 124, RED), (238, 104, ORANGE), (292, 196, YELLOW), (222, 282, GREEN),
                         (112, 244, BLUE)):
        d.ellipse([x - 44, y - 44, x + 44, y + 44], fill=colour)


def stopwatch(d):
    d.rectangle([170, 34, 214, 70], fill=WHITE)
    d.ellipse([62, 68, 322, 328], outline=WHITE, width=22)
    d.line([192, 198, 256, 134], fill=ORANGE, width=20)
    d.ellipse([172, 178, 212, 218], fill=ORANGE)


def tictac(d):
    for p in (142, 242):
        d.line([p, 56, p, 328], fill=GREY, width=12)
        d.line([56, p, 328, p], fill=GREY, width=12)
    for x, y in ((92, 92), (192, 192), (292, 292)):
        for sign in (1, -1):
            d.line([x - 28, y - 28 * sign, x + 28, y + 28 * sign], fill=BLUE, width=20)
    for x, y in ((292, 92), (92, 292)):
        d.ellipse([x - 34, y - 34, x + 34, y + 34], outline=ORANGE, width=18)


def memory(d):
    d.rounded_rectangle([54, 84, 188, 300], 24, fill=WHITE)
    d.rounded_rectangle([198, 84, 332, 300], 24, fill=WHITE)
    d.polygon(star(121, 192, 52), fill=ORANGE)
    d.polygon(star(265, 192, 52), fill=ORANGE)


def stars(d):
    d.ellipse([240, 70, 326, 156], fill=(124, 116, 108))
    d.ellipse([276, 104, 302, 130], fill=(92, 85, 80))
    d.polygon(star(94, 104, 36), fill=YELLOW)
    d.polygon([(160, 290), (192, 356), (224, 290)], fill=ORANGE)
    d.polygon([(192, 146), (268, 298), (192, 268), (116, 298)], fill=WHITE)


def sound(d):
    for i, h in enumerate((56, 116, 210, 146, 244, 96, 66)):
        x = 62 + i * 40
        d.rounded_rectangle([x, 192 - h // 2, x + 22, 192 + h // 2], 11, fill=RED)


def chip(d):
    for k in range(4):
        p = 126 + k * 44
        for box in ((p - 7, 52, p + 7, 100), (p - 7, 284, p + 7, 332), (52, p - 7, 100, p + 7),
                    (284, p - 7, 332, p + 7)):
            d.rectangle(box, fill=CARD)
    d.rounded_rectangle([90, 90, 294, 294], 24, fill=CARD)
    d.line([118, 214, 158, 214, 182, 146, 214, 240, 236, 192, 268, 192], fill=GREEN, width=15, joint='curve')


def controls(d):
    d.ellipse([60, 60, 324, 324], fill=RAISED)
    for a in range(4):
        s, c = math.sin(a * math.pi / 2), -math.cos(a * math.pi / 2)
        d.polygon([(192 + s * 112, 192 + c * 112), (192 + s * 76 - c * 28, 192 + c * 76 + s * 28),
                   (192 + s * 76 + c * 28, 192 + c * 76 - s * 28)], fill=WHITE)
    d.ellipse([142, 142, 242, 242], fill=WHITE)


def photos(d):
    d.ellipse([226, 84, 296, 154], fill=YELLOW)
    d.polygon([(40, 300), (150, 150), (260, 300)], fill=GREEN)
    d.polygon([(160, 300), (260, 190), (344, 300)], fill=BLUE)


def dice(d):
    d.rounded_rectangle([72, 72, 312, 312], 48, fill=WHITE)
    for x, y in ((128, 128), (256, 128), (192, 192), (128, 256), (256, 256)):
        d.ellipse([x - 24, y - 24, x + 24, y + 24], fill=BLACK)


for name, background, draw in (
        ('calculator', BLACK, calculator), ('bricks', CARD, bricks), ('trail', BLACK, trail),
        ('paint', WHITE, paint), ('stopwatch', BLACK, stopwatch), ('tictac', CARD, tictac),
        ('memory', BLUE, memory), ('stars', BLACK, stars), ('sound', CARD, sound),
        ('chip', (174, 174, 178), chip), ('controls', (99, 99, 102), controls),
        ('photos', WHITE, photos), ('dice', RED, dice)):
    icon(name, background, draw)
