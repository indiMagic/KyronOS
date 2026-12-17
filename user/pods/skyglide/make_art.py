#!/usr/bin/env python3
"""Paints Skyglide's original art and writes, into a folder, raw pixel files, art.c that links
them into the Pod's flash, and a contact sheet. Usage: make_art.py <output folder>

Backgrounds and foregrounds repeat seamlessly sideways: all noise wraps at the picture width."""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

BG_W, BG_H = 2000, 432      # the far panorama
FG_W, FG_H = 1400, 150      # the near strip along the bottom
TILT = 9                    # pictures of the craft, nose down to nose up
SS = 4                      # sprites are drawn this much larger, then reduced

rng = np.random.default_rng(7)


def rgb(c):
    return np.array(c, np.float32)


class Canvas:
    """A panorama painted at twice its size, periodic across."""

    def __init__(self, width, height):
        self.w, self.h = width * 2, height * 2
        self.X, self.Y = np.meshgrid(np.arange(self.w, dtype=np.float32), np.arange(self.h, dtype=np.float32))

    def noise(self, sx, sy, x=None, y=None):
        x, y = self.X if x is None else x, self.Y if y is None else y
        cells = max(1, int(round(self.w / sx)))
        g = rng.random((514, cells)).astype(np.float32)
        fx, fy = x * cells / self.w, y / sy
        ix, iy = np.floor(fx).astype(np.int32), np.floor(fy).astype(np.int32)
        tx, ty = fx - ix, fy - iy
        tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
        a, b, iy = ix % cells, (ix + 1) % cells, iy % 512
        top = g[iy, a] * (1 - tx) + g[iy, b] * tx
        low = g[iy + 1, a] * (1 - tx) + g[iy + 1, b] * tx
        return top * (1 - ty) + low * ty

    def fbm(self, sx, sy, octaves=5, x=None, y=None, gain=0.5):
        total, amp, norm = 0.0, 1.0, 0.0
        for _ in range(octaves):
            total = total + amp * self.noise(sx, sy, x, y)
            norm += amp
            amp, sx, sy = amp * gain, sx / 2, sy / 2
        return total / norm

    def line(self, scale, octaves=6, gain=0.5):
        v = self.fbm(scale, scale, octaves, self.X[0:1], self.Y[0:1] * 0 + 11.3, gain)[0]
        return (v - 0.5) * 2

    def sky(self, stops):
        img = np.zeros((self.h, self.w, 3), np.float32)
        for c in range(3):
            img[..., c] = np.interp(self.Y, [s[0] * self.h for s in stops], [s[1][c] for s in stops])
        return img

    def dist(self, cx, cy):
        dx = np.abs(self.X - cx)
        return np.hypot(np.minimum(dx, self.w - dx), self.Y - cy)

    def glow(self, img, cx, cy, radius, color, strength=1.0):
        a = np.exp(-(self.dist(cx, cy) / radius) ** 2) * strength
        return img + (rgb(color) - img) * a[..., None]

    def disc(self, img, cx, cy, r, color):
        a = np.clip(r - self.dist(cx, cy) + 0.5, 0, 1)
        return img + (rgb(color) - img) * a[..., None]

    def stars(self, img, count, depth):
        for _ in range(count):
            x, y = rng.integers(0, self.w - 3), int(rng.random() ** 1.3 * self.h * depth)
            patch = img[y:y + 2 + (rng.random() < 0.05), x:x + 2 + (rng.random() < 0.05)]
            patch += (255 - patch) * (rng.random() ** 3 * 0.9 + 0.1)
        return img

    def ridge(self, img, base, amp, color, scale, haze=None, amount=0.0, rim=None, snow=None):
        top = base * self.h - amp * self.h * self.line(scale, 7, 0.55)
        below = self.Y - top[None, :]
        mask = np.clip(below + 0.5, 0, 1)[..., None]
        body = np.zeros_like(img) + rgb(color)
        gully = self.fbm(50, 280, 5, self.X + below * 0.6 + 80 * self.fbm(170, 170, 3), self.Y)
        body *= (1 + np.clip(gully - 0.5, -0.25, 0.25) * 0.9)[..., None]
        if snow is not None:
            cover = np.clip((0.07 + 0.2 * (self.fbm(90, 90, 5) - 0.5) - below / (self.h * 0.6)) * 28, 0, 1)
            cover *= np.clip((base * self.h - self.Y) / 24 + 0.3, 0, 1)
            body += (rgb(snow) - body) * cover[..., None]
        if rim is not None:
            body += (rgb(rim) - body) * (np.clip(1 - below / 12, 0, 1) * 0.7)[..., None]
        if haze is not None:
            body += (rgb(haze) - body) * (np.clip(below / (self.h * amp * 2 + 80), 0, 1) * amount)[..., None]
        return img + (body - img) * mask

    def clouds(self, img, color, top, bottom, amount, sx, sy):
        mid, half = (top + bottom) / 2 * self.h, (bottom - top) / 2 * self.h
        band = np.clip(1 - np.abs((self.Y - mid) / half), 0, 1)
        a = np.clip((self.fbm(sx, sy, 6) - 0.48) * 4, 0, 1) * band * amount
        return img + (rgb(color) - img) * a[..., None]


def reduce(img, width, height):
    """Downsamples a periodic picture without a seam."""
    pad = 16
    wide = np.concatenate([img[:, -pad:], img, img[:, :pad]], axis=1)
    pil = Image.fromarray(np.clip(wide, 0, 255).astype(np.uint8))
    pil = pil.resize((width + pad, height), Image.LANCZOS)
    return pil.crop((pad // 2, 0, pad // 2 + width, height))


# ---- backgrounds ---------------------------------------------------------------------------------

def bg_valley(c):
    img = c.sky(((0, (52, 82, 168)), (0.34, (140, 130, 190)), (0.58, (250, 170, 140)), (0.74, (255, 220, 164))))
    img = c.clouds(img, (255, 206, 188), 0.04, 0.45, 0.85, 500, 80)
    img = c.glow(img, c.w * 0.3, c.h * 0.6, 260, (255, 240, 196), 0.95)
    img = c.disc(img, c.w * 0.3, c.h * 0.6, 54, (255, 250, 222))
    img = c.ridge(img, 0.66, 0.16, (132, 112, 160), 500, (246, 184, 160), 0.6, (255, 200, 180), (255, 226, 214))
    img = c.ridge(img, 0.76, 0.11, (90, 82, 130), 380, (224, 160, 160), 0.5, (240, 170, 160))
    img = c.ridge(img, 0.86, 0.09, (60, 66, 108), 300, (180, 130, 150), 0.35)
    return c.ridge(img, 0.97, 0.07, (38, 50, 80), 240, (120, 100, 130), 0.3)


def bg_harbour(c):
    img = c.sky(((0, (8, 8, 34)), (0.4, (40, 26, 88)), (0.68, (170, 56, 140)), (0.8, (255, 128, 128))))
    img = c.stars(img, 900, 0.4)
    img = c.glow(img, c.w * 0.7, c.h * 0.2, 170, (190, 170, 255), 0.45)
    img = c.disc(img, c.w * 0.7, c.h * 0.2, 48, (244, 238, 255))
    pil = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(pil)
    ground = int(c.h * 0.86)
    for depth, (body, lamp, tall, wide) in enumerate((((78, 46, 116), (255, 150, 190), 0.3, 70),
                                                     ((44, 28, 84), (120, 220, 255), 0.4, 96),
                                                     ((18, 14, 46), (255, 214, 140), 0.3, 120))):
        x = 0
        while x < c.w:
            w = int(wide * (0.6 + 0.8 * rng.random()))
            w = c.w - x if c.w - x < w + wide else w
            top = ground - int(c.h * tall * (0.35 + 0.85 * rng.random() ** 1.5))
            d.rectangle([x, top, x + w - 2, ground], fill=body)
            if rng.random() < 0.25:
                d.line([x + w // 2, top - 60, x + w // 2, top], fill=body, width=4)
                d.ellipse([x + w // 2 - 4, top - 66, x + w // 2 + 4, top - 58], fill=(255, 80, 90))
            cw, ch = 7 + depth * 2, 9 + depth * 2
            for wy in range(top + 12, ground - 16, ch + 10):
                for wx in range(x + 10, x + w - cw - 8, cw + 9):
                    if rng.random() < 0.3:
                        k = 0.5 + 0.5 * rng.random()
                        d.rectangle([wx, wy, wx + cw, wy + ch], fill=tuple(int(v * k) for v in lamp))
            x += w
    img = np.asarray(pil, np.float32).copy()
    h = ground
    depth = c.h - h
    wave = c.fbm(160, 6, 4) - 0.5
    src = np.clip(h - 1 - (c.Y[h:] - h) * 2.4 + wave[h:] * 30, 0, h - 1).astype(np.int32)
    xs = ((c.X[h:] + wave[h:] * 50).astype(np.int32)) % c.w
    img[h:] = img[src, xs] * (1 + wave[h:] * 0.9)[..., None] * 0.6 + rgb((10, 10, 36)) * 0.4
    return img


def bg_canyon(c):
    img = c.sky(((0, (70, 40, 110)), (0.3, (196, 76, 92)), (0.55, (255, 148, 72)), (0.75, (255, 214, 130))))
    img = c.clouds(img, (255, 130, 90), 0.02, 0.4, 0.8, 620, 40)
    img = c.glow(img, c.w * 0.55, c.h * 0.55, 300, (255, 232, 160), 0.95)
    img = c.disc(img, c.w * 0.55, c.h * 0.55, 92, (255, 244, 200))
    for base, amp, color, haze, amount in ((0.72, 0.16, (190, 98, 98), (255, 180, 130), 0.6),
                                           (0.83, 0.2, (150, 62, 60), (240, 140, 100), 0.4),
                                           (0.99, 0.24, (96, 34, 36), (180, 90, 70), 0.25)):
        top = base * c.h - amp * c.h * np.tanh(c.line(330, 5, 0.55) * 5)
        below = c.Y - top[None, :]
        mask = np.clip(below + 0.5, 0, 1)[..., None]
        strata = c.fbm(c.w / 2, 14, 4, c.X * 0.03, c.Y + 12 * c.fbm(200, 80, 3))
        body = (np.zeros_like(img) + rgb(color)) * (1 + (strata - 0.5) * 0.9)[..., None]
        body += (rgb((255, 170, 100)) - body) * (np.clip(1 - below / 14, 0, 1) * 0.8)[..., None]
        body += (rgb(haze) - body) * (np.clip(below / (c.h * 0.3), 0, 1) * amount)[..., None]
        img = img + (body - img) * mask
    return img


def bg_space(c):
    img = c.sky(((0, (2, 3, 14)), (0.6, (12, 8, 36)), (1, (26, 10, 52))))
    for color, strength in (((120, 50, 190), 0.75), ((24, 130, 180), 0.65), ((230, 80, 130), 0.4)):
        n = c.fbm(700, 400, 7, c.X + 300 * c.fbm(360, 360, 4), c.Y, 0.58)
        img += (rgb(color) - img) * (np.clip((n - 0.52) * 2.8, 0, 1) * strength)[..., None]
    img = c.stars(img, 3200, 0.999)
    cx, cy, R = c.w * 0.62, c.h * 0.4, 150.0
    dx, dy = (c.X - cx) / R, (c.Y - cy) / R
    u, v = dx * 0.94 - dy * 0.34, dx * 0.34 + dy * 0.94
    rr = np.hypot(u, v / 0.27)
    ring = np.clip((rr - 1.3) * 40, 0, 1) * np.clip((2.2 - rr) * 40, 0, 1) * (1 - 0.85 * ((rr > 1.74) & (rr < 1.84)))
    d2 = dx * dx + dy * dy
    body = np.clip((1 - np.sqrt(d2)) * R + 0.5, 0, 1)
    z = np.sqrt(np.clip(1 - d2, 0, 1))
    stripe = np.interp((v * 7 + 1.5 * c.fbm(130, 60, 5)) % 4, [0, 1, 2, 3, 4], [0, 1, 0.3, 0.8, 0])
    surface = rgb((60, 150, 190)) + (rgb((190, 240, 240)) - rgb((60, 150, 190))) * stripe[..., None]
    surface = surface * (0.08 + np.clip(-0.7 * dx - 0.45 * dy + 0.55 * z, 0, 1) * 1.05)[..., None]
    img = c.glow(img, cx, cy, R * 1.3, (120, 200, 255), 0.18)
    img = img + (surface - img) * body[..., None]
    bands = 0.55 + 0.45 * np.sin(rr * 46) * np.sin(rr * 17 + 1.7)
    ring_color = rgb((120, 120, 160)) + (rgb((226, 230, 255)) - rgb((120, 120, 160))) * bands[..., None]
    front = (v > 0) | (body < 0.5)
    img = img + (ring_color - img) * (ring * front * (0.5 + 0.4 * bands))[..., None]
    img = c.disc(img, c.w * 0.17, c.h * 0.24, 46, (200, 160, 150))
    return c.disc(img, c.w * 0.17 + 16, c.h * 0.24 + 9, 42, (20, 12, 40))


# ---- foregrounds: colour and coverage -------------------------------------------------------------

def strip(draw_shapes):
    """Draws at twice the size on a canvas that wraps: every shape is repeated one width away."""
    w, h = FG_W * 2, FG_H * 2
    pil = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(pil)

    def poly(points, color):
        for shift in (-w, 0, w):
            d.polygon([(x + shift, y) for x, y in points], fill=color)

    draw_shapes(poly, w, h)
    return pil.resize((FG_W, FG_H), Image.LANCZOS)


def fg_valley(poly, w, h):
    for tone, low, tall in (((30, 44, 62, 255), 214, 150), ((12, 22, 32, 255), 262, 128)):
        x = 0.0
        while x < w:
            t = tall * (0.45 + 0.65 * rng.random())
            foot = low + rng.random() * 34
            for i in range(10):
                k = (i + 1) / 10
                y, half = foot - t + t * k, t * 0.24 * k * (0.8 + 0.4 * rng.random())
                poly([(x, y - t * 0.16), (x - half, y + 3), (x + half, y + 3)], tone)
            x += 26 + rng.random() * 40
        poly([(0, low + 16), (w * 0.3, low + 26), (w * 0.62, low + 12), (w, low + 16), (w, h), (0, h)], tone)


def fg_harbour(poly, w, h):
    x = 0
    while x < w - 40:
        bw = int(90 + rng.random() * 160)
        bw = w - x if w - x < bw + 100 else bw
        top = int(190 + rng.random() * 80)
        poly([(x, top), (x + bw - 3, top), (x + bw - 3, h), (x, h)], (10, 9, 28, 255))
        neon = ((255, 60, 170, 255), (50, 230, 255, 255), (255, 196, 60, 255))[rng.integers(3)]
        poly([(x + 6, top), (x + bw - 9, top), (x + bw - 9, top + 5), (x + 6, top + 5)], neon)
        for _ in range(int(bw / 26)):
            wx, wy = x + 10 + rng.random() * (bw - 34), top + 18 + rng.random() * (h - top - 34)
            poly([(wx, wy), (wx + 9, wy), (wx + 9, wy + 13), (wx, wy + 13)], (255, 214, 150, 200))
        if rng.random() < 0.4:
            m = x + bw * 0.5
            poly([(m - 3, top - 80), (m + 3, top - 80), (m + 3, top), (m - 3, top)], (10, 9, 28, 255))
            poly([(m - 7, top - 90), (m + 7, top - 90), (m + 7, top - 78), (m - 7, top - 78)], (255, 70, 90, 255))
        x += bw


def fg_canyon(poly, w, h):
    x = 0.0
    while x < w:
        half, top = 30 + rng.random() * 70, 110 + rng.random() * 150
        lean = rng.random() * 30 - 15
        poly([(x - half, h), (x - half * 0.55, top + 40), (x - half * 0.3 + lean, top),
              (x + half * 0.35 + lean, top + 8), (x + half * 0.6, top + 60), (x + half, h)], (62, 20, 26, 255))
        poly([(x + lean, top + 6), (x + half * 0.35 + lean, top + 8), (x + half * 0.6, top + 60),
              (x + half, h), (x + half * 0.25, h)], (40, 12, 20, 255))
        x += 90 + rng.random() * 150
    poly([(0, 272), (w * 0.25, 260), (w * 0.55, 278), (w * 0.8, 262), (w, 272), (w, h), (0, h)], (48, 14, 20, 255))


def fg_space(poly, w, h):
    x = 0.0
    while x < w:
        for _ in range(3):
            half, tall = 9 + rng.random() * 22, 50 + rng.random() * 150
            cx, lean = x + rng.random() * 80 - 40, rng.random() * 60 - 30
            tip = (cx + lean, h - 20 - tall)
            poly([(cx - half, h), tip, (cx, h)], (66, 190, 214, 235))
            poly([(cx, h), tip, (cx + half, h)], (40, 96, 160, 235))
        x += 80 + rng.random() * 120
    ridge = [(i * w / 28, 262 + rng.random() * 26) for i in range(28)]
    ridge.append((w, ridge[0][1]))
    poly(ridge + [(w, h), (0, h)], (24, 18, 52, 255))


# ---- sprites --------------------------------------------------------------------------------------

def sprite(w, h, paint):
    pil = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    paint(ImageDraw.Draw(pil), pil)
    return pil.resize((w, h), Image.LANCZOS)


def halo(pil, cx, cy, radius, color, strength):
    a = np.zeros((pil.height, pil.width, 4), np.float32)
    y, x = np.mgrid[0:pil.height, 0:pil.width]
    a[..., :3] = color
    a[..., 3] = np.clip(1 - np.hypot(x - cx, y - cy) / radius, 0, 1) ** 2 * 255 * strength
    pil.alpha_composite(Image.fromarray(a.astype(np.uint8)))


def craft(d, pil):
    s = SS
    d.polygon([(8 * s, 16 * s), (26 * s, 30 * s), (14 * s, 34 * s)], fill=(236, 70, 70, 255))     # tail
    d.ellipse([12 * s, 26 * s, 90 * s, 46 * s], fill=(244, 246, 252, 255))                        # body
    d.chord([12 * s, 26 * s, 90 * s, 46 * s], 20, 160, fill=(188, 194, 214, 255))                 # belly
    d.polygon([(64 * s, 27 * s), (90 * s, 34 * s), (90 * s, 40 * s), (66 * s, 38 * s)], fill=(236, 70, 70, 255))
    d.ellipse([50 * s, 22 * s, 70 * s, 36 * s], fill=(60, 120, 200, 255))                         # canopy
    d.ellipse([55 * s, 24 * s, 63 * s, 29 * s], fill=(190, 226, 255, 255))
    d.polygon([(38 * s, 36 * s), (60 * s, 36 * s), (34 * s, 58 * s), (22 * s, 57 * s)], fill=(214, 56, 66, 255))
    d.line([(38 * s, 36 * s), (60 * s, 36 * s)], fill=(255, 170, 160, 255), width=2 * s)
    d.ellipse([88 * s, 20 * s, 93 * s, 52 * s], fill=(220, 226, 240, 120))                        # propeller


def balloon(d, pil):
    s = SS
    d.ellipse([6 * s, 2 * s, 66 * s, 66 * s], fill=(232, 82, 68, 255))
    d.ellipse([20 * s, 2 * s, 52 * s, 66 * s], fill=(255, 208, 90, 255))
    d.ellipse([30 * s, 2 * s, 42 * s, 66 * s], fill=(232, 82, 68, 255))
    d.ellipse([14 * s, 8 * s, 28 * s, 24 * s], fill=(255, 168, 150, 255))
    d.line([(20 * s, 60 * s), (29 * s, 78 * s)], fill=(60, 40, 40, 255), width=s)
    d.line([(52 * s, 60 * s), (43 * s, 78 * s)], fill=(60, 40, 40, 255), width=s)
    d.rounded_rectangle([27 * s, 76 * s, 45 * s, 89 * s], 3 * s, fill=(126, 78, 46, 255))


def drone(d, pil):
    s = SS
    halo(pil, 42 * s, 30 * s, 30 * s, (255, 60, 90), 0.5)
    d = ImageDraw.Draw(pil)
    for x in (4, 58):
        d.ellipse([x * s, 8 * s, (x + 22) * s, 13 * s], fill=(200, 220, 255, 170))
        d.line([((x + 11) * s, 11 * s), (42 * s, 28 * s)], fill=(120, 130, 160, 255), width=3 * s)
    d.rounded_rectangle([24 * s, 18 * s, 60 * s, 42 * s], 11 * s, fill=(70, 76, 104, 255))
    d.rounded_rectangle([28 * s, 20 * s, 56 * s, 27 * s], 3 * s, fill=(128, 138, 176, 255))
    d.ellipse([35 * s, 26 * s, 49 * s, 40 * s], fill=(20, 12, 24, 255))
    d.ellipse([38 * s, 29 * s, 46 * s, 37 * s], fill=(255, 70, 90, 255))


def boulder(base, light, crack):
    def paint(d, pil):
        s = SS
        angles = np.linspace(0, 2 * np.pi, 13)[:-1]
        radii = 28 + rng.random(12) * 7
        pts = [((37 + r * np.cos(a)) * s, (37 + r * np.sin(a)) * s) for a, r in zip(angles, radii)]
        d.polygon(pts, fill=base)
        d.polygon(pts[6:11] + [(37 * s, 37 * s)], fill=light)
        for _ in range(5):
            x, y, r = 18 + rng.random() * 34, 18 + rng.random() * 34, 2.5 + rng.random() * 5
            d.ellipse([(x - r) * s, (y - r) * s, (x + r) * s, (y + r) * s], fill=crack)
    return paint


def orb(d, pil):
    s = SS
    halo(pil, 22 * s, 22 * s, 22 * s, (255, 210, 70), 0.95)
    d = ImageDraw.Draw(pil)
    d.ellipse([12 * s, 12 * s, 32 * s, 32 * s], fill=(255, 206, 50, 255))
    d.ellipse([15 * s, 15 * s, 29 * s, 29 * s], fill=(255, 236, 130, 255))
    d.ellipse([17 * s, 16 * s, 23 * s, 22 * s], fill=(255, 255, 255, 255))


def shield(d, pil):
    s = SS
    halo(pil, 26 * s, 26 * s, 26 * s, (80, 210, 255), 0.9)
    d = ImageDraw.Draw(pil)
    d.polygon([(26 * s, 9 * s), (41 * s, 15 * s), (38 * s, 33 * s), (26 * s, 43 * s), (14 * s, 33 * s),
               (11 * s, 15 * s)], fill=(60, 170, 255, 255), outline=(255, 255, 255, 255), width=2 * s)
    d.line([(19 * s, 24 * s), (25 * s, 31 * s), (34 * s, 19 * s)], fill=(255, 255, 255, 255), width=4 * s)


# ---- output ---------------------------------------------------------------------------------------

def to565(a):
    """RGB888 to RGB565 with a little noise, so that skies do not show bands."""
    a = a.astype(np.float32)
    n = rng.random(a.shape[:2]) + rng.random(a.shape[:2]) - 1
    r = np.clip(a[..., 0] + n * 6, 0, 255).astype(np.uint16)
    g = np.clip(a[..., 1] + n * 3, 0, 255).astype(np.uint16)
    b = np.clip(a[..., 2] + n * 6, 0, 255).astype(np.uint16)
    return (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)).astype("<u2")


def main(out):
    os.makedirs(out, exist_ok=True)
    asm, decls = [], []

    def store(name, data, kind):
        path = os.path.join(out, name).replace("\\", "/")
        with open(path + ".bin", "wb") as f:
            f.write(data.tobytes())
        asm.append(f'    ".balign 4\\n.global art_{name}\\nart_{name}:\\n.incbin \\"{path}.bin\\"\\n"')
        decls.append(f"extern const {kind} art_{name}[];\n")

    def keep(name, picture):
        a = np.asarray(picture.convert("RGBA"))
        store(name + "_c", to565(a[..., :3]), "uint16_t")
        store(name + "_a", a[..., 3].copy(), "uint8_t")
        return f"{{{a.shape[1]}, {a.shape[0]}, art_{name}_c, art_{name}_a}}"

    def spans(name, picture):
        """Each row as runs: blank, solid or soft, so the game can skip and block-copy."""
        a = np.asarray(picture.convert("RGBA"))[..., 3]
        kind = np.where(a >= 248, 1, np.where(a > 7, 2, 0))
        runs, rows = [], []
        for line in kind:
            rows.append(len(runs))
            cuts = [0] + list(np.flatnonzero(np.diff(line)) + 1) + [len(line)]
            runs += [(int(line[s]) << 14) | int(e - s) for s, e in zip(cuts, cuts[1:])]
        rows.append(len(runs))
        store(name + "_runs", np.array(runs, "<u2"), "uint16_t")
        store(name + "_rows", np.array(rows, "<u4"), "uint32_t")

    sheet = Image.new("RGB", (1000, 1500), (40, 40, 40))
    backs, fronts = [], []
    for i, (paint_back, paint_front) in enumerate(((bg_valley, fg_valley), (bg_harbour, fg_harbour),
                                                   (bg_canyon, fg_canyon), (bg_space, fg_space))):
        back = reduce(paint_back(Canvas(BG_W, BG_H)), BG_W, BG_H)
        front = strip(paint_front)
        store(f"back{i}", to565(np.asarray(back)), "uint16_t")
        backs.append(f"art_back{i}")
        fronts.append(keep(f"front{i}", front))
        spans(f"front{i}", front)
        view = back.convert("RGBA")
        view.alpha_composite(front, (0, BG_H - FG_H))
        sheet.paste(view.convert("RGB").resize((1000, 216), Image.LANCZOS), (0, i * 220))
        print("world", i + 1)

    base = sprite(100, 64, craft)
    crafts = [keep(f"craft{i}", base.rotate((i - TILT // 2) * 6, Image.BICUBIC)) for i in range(TILT)]
    hazards = [keep("hazard0", sprite(72, 92, balloon)), keep("hazard1", sprite(84, 52, drone)),
               keep("hazard2", sprite(74, 74, boulder((150, 76, 62, 255), (206, 124, 88, 255), (110, 52, 48, 255)))),
               keep("hazard3", sprite(74, 74, boulder((104, 98, 124, 255), (170, 162, 190, 255), (72, 66, 94, 255))))]
    orb_s = keep("orb", sprite(44, 44, orb))
    shield_s = keep("shield", sprite(52, 52, shield))

    # The title picture: the first world with the craft in flight.
    scene = reduce(bg_valley(Canvas(BG_W, BG_H)), BG_W, BG_H).crop((200, 0, 1000, 432)).convert("RGBA")
    scene.alpha_composite(strip(fg_valley).crop((0, 0, 800, FG_H)), (0, 432 - FG_H))
    global SS
    SS = 12                                   # the same drawing, three times the size
    big = Image.new("RGBA", (1200, 768), (0, 0, 0, 0))
    craft(ImageDraw.Draw(big), big)
    big = big.resize((300, 192), Image.LANCZOS).rotate(12, Image.BICUBIC, expand=True)
    SS = 4
    scene.alpha_composite(big, (440, 96))
    store("title", to565(np.asarray(scene.convert("RGB"))), "uint16_t")
    sheet.paste(scene.convert("RGB"), (0, 890))
    for i, s in enumerate((sprite(100, 64, craft), sprite(72, 92, balloon), sprite(84, 52, drone), sprite(44, 44, orb),
                           sprite(52, 52, shield))):
        sheet.paste(s, (830, 900 + i * 100), s)

    with open(os.path.join(out, "art.c"), "w") as f:
        f.write('/* Made by make_art.py. */\n#include "art.h"\n\n' + "".join(decls)
                + '\n__asm__(".section .rodata.art,\\"a\\"\\n"\n' + "\n".join(asm) + '\n    ".text\\n");\n\n'
                + f"const uint16_t *const art_back[WORLDS] = {{{', '.join(backs)}}};\n"
                + f"const sprite_t art_front[WORLDS] = {{{', '.join(fronts)}}};\n"
                + f"const uint16_t *const art_runs[WORLDS] = {{{', '.join(f'art_front{i}_runs' for i in range(4))}}};\n"
                + f"const uint32_t *const art_rows[WORLDS] = {{{', '.join(f'art_front{i}_rows' for i in range(4))}}};\n"
                + f"const sprite_t art_craft[TILTS] = {{{', '.join(crafts)}}};\n"
                + f"const sprite_t art_hazard[WORLDS] = {{{', '.join(hazards)}}};\n"
                + f"const sprite_t art_orb = {orb_s};\n"
                + f"const sprite_t art_shield = {shield_s};\n"
                + "const uint16_t *const art_title_picture = art_title;\n")
    sheet.save(os.path.join(out, "sheet.png"))


if __name__ == "__main__":
    main(sys.argv[1])
