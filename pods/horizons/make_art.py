#!/usr/bin/env python3
"""Paints the twelve Horizons artworks (original, computed from noise) and writes, into a folder,
raw RGB565 files, thumbnails, an icon-free art.c that links them into the Pod's flash, and a
contact sheet to look at. Usage: make_art.py <output folder>"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

W, H = 1600, 864                 # painted at twice the screen size, then reduced
VW, VH = 800, 432
TW, TH = 248, 140

X, Y = np.meshgrid(np.arange(W, dtype=np.float32), np.arange(H, dtype=np.float32))


def rgb(c):
    return np.array(c, np.float32)


def noise2(rng, scale_x, scale_y, x=X, y=Y):
    """Smooth value noise, 0..1, sampled at x, y."""
    g = rng.random((258, 258)).astype(np.float32)
    g[256:], g[:, 256:] = g[:2], g[:, :2]
    fx, fy = x / scale_x, y / scale_y
    ix, iy = np.floor(fx).astype(np.int32), np.floor(fy).astype(np.int32)
    tx, ty = fx - ix, fy - iy
    tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
    ix, iy = ix % 256, iy % 256
    a = g[iy, ix] * (1 - tx) + g[iy, ix + 1] * tx
    b = g[iy + 1, ix] * (1 - tx) + g[iy + 1, ix + 1] * tx
    return a * (1 - ty) + b * ty


def fbm(rng, sx, sy, octaves=5, x=X, y=Y, gain=0.5):
    total, amp, norm = 0.0, 1.0, 0.0
    for _ in range(octaves):
        total = total + amp * noise2(rng, sx, sy, x, y)
        norm += amp
        amp, sx, sy = amp * gain, sx / 2, sy / 2
    return total / norm


def line(rng, scale, octaves=6, gain=0.5):
    """A 1-D fractal profile across the picture, -1..1."""
    v = fbm(rng, scale, scale, octaves, X[0:1], Y[0:1] * 0 + 7.3, gain)[0]
    return (v - 0.5) * 2


def mix(img, color, alpha):
    a = np.clip(alpha, 0, 1)[..., None] if np.ndim(alpha) else alpha
    return img + (color - img) * a


def sky(stops):
    ys = [s[0] * H for s in stops]
    img = np.zeros((H, W, 3), np.float32)
    for c in range(3):
        img[..., c] = np.interp(Y, ys, [s[1][c] for s in stops])
    return img


def glow(img, cx, cy, radius, color, strength=1.0):
    d = np.hypot(X - cx, Y - cy)
    return mix(img, rgb(color), np.exp(-(d / radius) ** 2) * strength)


def disc(img, cx, cy, r, color):
    return mix(img, rgb(color), np.clip(r - np.hypot(X - cx, Y - cy) + 0.5, 0, 1))


def stars(img, rng, count, depth=0.75):
    for _ in range(count):
        x, y = rng.integers(3, W - 3), int(rng.random() ** 1.4 * H * depth)
        b = rng.random() ** 3 * 0.9 + 0.1
        size = 2 if rng.random() < 0.93 else 3
        patch = img[y:y + size, x:x + size]
        patch += (255 - patch) * b
    return img


def clouds(img, rng, color, top, bottom, amount, sx=420, sy=70):
    band = np.clip(1 - np.abs((Y - (top + bottom) / 2 * H) / ((bottom - top) / 2 * H)), 0, 1)
    n = fbm(rng, sx, sy, 6)
    return mix(img, rgb(color), np.clip((n - 0.48) * 4, 0, 1) * band * amount)


def ridge(img, rng, base, amp, color, scale=420, haze=None, haze_amount=0.0, snow=None,
          light=None, sharp=0.55, peak=None):
    """A mountain layer from a fractal skyline down to the bottom."""
    profile = line(rng, scale, 7, sharp)
    top = base * H - amp * H * profile
    if peak is not None:
        px, ph, pw = peak
        top = top - ph * H * np.exp(-np.abs(X[0] - px * W) / (pw * W))
    mask = np.clip(Y - top[None, :] + 0.5, 0, 1)
    body = np.zeros_like(img) + rgb(color)
    depth = np.clip((Y - top[None, :]) / (H * 0.35), 0, 1)
    if light is not None or snow is not None:
        # Gullies running down from the crest give the faces their shape.
        skew = X + (Y - top[None, :]) * 0.55 * np.sign(np.gradient(top))[None, :].mean()
        gully = fbm(rng, 46, 260, 5, skew + 90 * fbm(rng, 160, 160, 3), Y)
        side = np.clip((gully - 0.5) * 7, -1, 1)
    if light is not None:
        body = mix(body, rgb(light), np.clip(side, 0, 1) * (1 - depth) * 0.85)
    if snow is not None:
        line_at = 0.10 + 0.20 * (fbm(rng, 90, 90, 5) - 0.5)
        cover = np.clip((line_at - depth - 0.05 * np.clip(-side, 0, 1)) * 30, 0, 1)
        cover *= np.clip((base * H - Y) / (H * 0.03) + 0.6, 0, 1)
        tone = mix(np.zeros_like(img) + rgb(snow[1]), rgb(snow[0]), np.clip(side + 0.3, 0, 1))
        body = body + (tone - body) * cover[..., None]
    if haze is not None:
        body = mix(body, rgb(haze), np.clip((Y - top[None, :]) / (H * amp * 3 + 60), 0, 1) * haze_amount)
    return img + (body - img) * mask[..., None]


def pines(img, rng, base, height, color, step, jitter):
    layer = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(layer)
    ground = line(rng, 520, 4)
    x = -20.0
    while x < W + 20:
        h = height * H * (0.55 + 0.75 * rng.random())
        foot = base * H + ground[int(np.clip(x, 0, W - 1))] * jitter * H
        half = h * 0.22
        d.line([(x, foot - h), (x, foot)], fill=255, width=3)
        tiers = 11
        for i in range(tiers):
            t = (i + 1) / tiers
            y = foot - h + h * t * 0.96
            w = half * t * (0.8 + 0.4 * rng.random())
            d.polygon([(x, y - h * 0.13), (x - w, y + h * 0.03), (x, y - h * 0.01),
                       (x + w, y + h * 0.03)], fill=255)
        d.rectangle([x - step, min(foot - 2, H), x + step, H], fill=255)
        x += step * (0.6 + 0.8 * rng.random())
    a = np.asarray(layer, np.float32) / 255
    return mix(img, rgb(color), a)


def water(img, rng, horizon, tint, amount=0.35, ripple=1.0):
    """Replaces everything below the horizon with a rippled reflection of what is above."""
    h = int(horizon * H)
    depth = (Y[h:] - h) / (H - h)
    wave = fbm(rng, 180, 7, 4, X[h:], Y[h:]) - 0.5
    fine = fbm(rng, 40, 3, 3, X[h:], Y[h:]) - 0.5
    src_y = np.clip(h - 1 - (Y[h:] - h) * 0.92 + (wave * 46 + fine * 14) * ripple * depth, 0, h - 1)
    src_x = np.clip(X[h:] + wave * 60 * ripple * (0.2 + depth), 0, W - 1)
    out = img[src_y.astype(np.int32), src_x.astype(np.int32)]
    out = mix(out, rgb(tint), amount + 0.35 * depth)
    out = out * (1 + (fine * 0.55 * ripple)[..., None])
    img[h:] = out
    return img


# ---- the twelve works --------------------------------------------------------------------------

def alpine(r):
    img = sky([(0, (38, 52, 104)), (0.3, (132, 108, 156)), (0.5, (246, 158, 128)), (0.64, (255, 214, 160))])
    img = clouds(img, r, (255, 184, 160), 0.08, 0.46, 0.8)
    img = glow(img, W * 0.72, H * 0.54, 260, (255, 236, 190), 0.9)
    img = ridge(img, r, 0.62, 0.07, (150, 120, 158), 300, (244, 180, 160), 0.6)
    img = ridge(img, r, 0.66, 0.09, (74, 66, 112), 360, (226, 160, 160), 0.45,
                snow=((255, 214, 196), (148, 132, 186)), light=(150, 100, 128), peak=(0.36, 0.33, 0.12))
    img = ridge(img, r, 0.75, 0.05, (58, 56, 92), 280, (190, 140, 160), 0.35)
    img = pines(img, r, 0.84, 0.10, (34, 36, 62), 17, 0.035)
    return pines(img, r, 1.0, 0.19, (14, 17, 32), 30, 0.05)


def aurora(r):
    img = sky([(0, (3, 6, 22)), (0.45, (8, 24, 48)), (0.7, (20, 62, 76))])
    img = stars(img, r, 900, 0.68)
    for centre, width, color, strength in ((0.30, 0.20, (60, 255, 160), 0.95),
                                           (0.20, 0.13, (80, 200, 255), 0.55),
                                           (0.14, 0.11, (190, 90, 255), 0.45)):
        path = centre * H + 150 * line(r, 620, 4)[None, :]
        above = path - Y
        curtain = np.where(above > 0, np.exp(-above / (H * width)), np.exp(above / 14.0))
        rays = 0.35 + 1.3 * np.clip(fbm(r, 16, 900, 4) - 0.3, 0, 1)
        folds = np.clip(fbm(r, 260, 500, 3) * 2.2 - 0.55, 0, 1)
        a = np.clip(curtain * rays * folds * strength, 0, 1)[..., None]
        img = img + (rgb(color) - img) * a
    img = ridge(img, r, 0.66, 0.11, (14, 28, 46), 300, snow=((120, 190, 180), (44, 80, 108)),
                peak=(0.68, 0.17, 0.1))
    img = pines(img, r, 0.725, 0.055, (3, 10, 18), 11, 0.008)
    return water(img, r, 0.735, (4, 16, 32), 0.2, 0.55)


def dunes(r):
    img = sky([(0, (46, 108, 190)), (0.38, (150, 196, 232)), (0.55, (255, 226, 190))])
    img = glow(img, W * 0.2, H * 0.22, 190, (255, 244, 214), 0.8)
    img = disc(img, W * 0.2, H * 0.22, 46, (255, 250, 232))
    layers = ((0.55, 0.05, (206, 142, 108), (236, 184, 138), 520),
              (0.63, 0.09, (170, 88, 58), (240, 164, 92), 620),
              (0.76, 0.11, (132, 58, 38), (238, 144, 66), 700),
              (0.92, 0.13, (92, 34, 24), (222, 116, 48), 760))
    for base, amp, shade, lit, scale in layers:
        top = base * H - amp * H * np.sin(line(r, scale, 3, 0.4) * 2.6)
        mask = np.clip(Y - top[None, :] + 0.5, 0, 1)
        below = Y - top[None, :]
        # The lit face ends in a curved slip line below the crest.
        slip = (X + below * 2.4 + 140 * line(r, 300, 3)[None, :]) / 430 * np.pi
        face = np.clip(np.sin(slip + line(r, 900, 2)[None, :] * 3) * 6, 0, 1)
        body = mix(np.zeros_like(img) + rgb(lit), rgb(shade), face)
        ripples = np.sin((below + 26 * fbm(r, 90, 50, 3)) / 5.2) * np.clip(below / 90, 0, 1)
        body = body * (1 + 0.05 * ripples[..., None])
        body = mix(body, rgb(shade), np.clip(below / (H * 0.3), 0, 1) * 0.35)
        img = img + (body - img) * mask[..., None]
    return img


def sunset(r):
    img = sky([(0, (24, 26, 74)), (0.28, (110, 52, 118)), (0.46, (234, 92, 92)), (0.6, (255, 178, 82))])
    img = clouds(img, r, (255, 130, 100), 0.04, 0.34, 0.75, 520, 46)
    img = clouds(img, r, (84, 36, 96), 0.22, 0.54, 0.8, 640, 30)
    img = glow(img, W * 0.5, H * 0.58, 230, (255, 214, 120), 0.95)
    img = disc(img, W * 0.5, H * 0.565, 84, (255, 240, 196))
    img = clouds(img, r, (168, 64, 92), 0.5, 0.6, 0.85, 500, 14)
    img = water(img, r, 0.62, (46, 24, 68), 0.15, 1.5)
    h = int(0.62 * H)
    spread = 40 + np.maximum(Y - h, 0) * 0.5
    path = np.exp(-((X - W * 0.5) / spread) ** 2) * (Y >= h)
    sparkle = np.clip((fbm(r, 26, 4, 3) - 0.55) * 7, 0, 1)
    img = mix(img, rgb((255, 222, 150)), path * sparkle)
    return ridge(img, r, 1.04, 0.07, (18, 10, 30), 600, peak=(0.02, 0.2, 0.09))


def forest(r):
    img = sky([(0, (150, 188, 190)), (0.4, (214, 226, 208)), (0.7, (240, 232, 204))])
    img = glow(img, W * 0.63, H * 0.26, 300, (255, 248, 214), 0.95)
    tones = ((0.50, 0.11, (150, 182, 172)), (0.60, 0.15, (108, 150, 140)), (0.72, 0.2, (68, 112, 104)),
             (0.86, 0.27, (34, 72, 68)), (1.06, 0.42, (10, 34, 34)))
    for i, (base, tall, color) in enumerate(tones):
        img = pines(img, r, base, tall, color, 12 + i * 8, 0.05)
        mist = np.exp(-((Y - base * H + 24) / 58.0) ** 2) * (0.35 + fbm(r, 340, 60, 4))
        img = mix(img, rgb((222, 232, 214)), mist * (0.8 - i * 0.14))
    beams = np.clip(fbm(r, 55, 2000, 3, (X - W * 0.63) / np.maximum(Y + 200, 1) * 900, Y * 0) - 0.5, 0, 1)
    return mix(img, rgb((255, 246, 208)), beams * np.clip(1.1 - Y / H, 0, 1) * 0.9)


def city(r):
    img = sky([(0, (10, 12, 38)), (0.4, (44, 34, 88)), (0.62, (188, 92, 128)), (0.72, (246, 152, 112))])
    img = stars(img, r, 260, 0.35)
    img = disc(img, W * 0.82, H * 0.17, 40, (246, 238, 220))
    img = disc(img, W * 0.805, H * 0.155, 36, (26, 22, 60))
    pil = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(pil)
    ground = int(H * 0.74)
    for depth, (body, lamp, tall, wide) in enumerate((((84, 56, 112), (232, 170, 160), 0.30, 62),
                                                     ((42, 32, 74), (255, 206, 130), 0.40, 84),
                                                     ((14, 14, 34), (255, 222, 150), 0.34, 108))):
        x = -30
        while x < W:
            w = int(wide * (0.6 + 0.9 * r.random()))
            h = int(H * tall * (0.3 + 0.9 * r.random() ** 1.6))
            top = ground - h
            d.rectangle([x, top, x + w, ground], fill=body)
            if r.random() < 0.3:
                d.rectangle([x + w // 4, top - 26, x + w * 3 // 4, top], fill=body)
                d.line([x + w // 2, top - 70, x + w // 2, top - 26], fill=body, width=3)
            cw, ch = 7 + depth * 2, 8 + depth * 2
            for wy in range(top + 12, ground - 14, ch + 9):
                for wx in range(x + 9, x + w - cw - 6, cw + 8):
                    if r.random() < 0.34:
                        k = 0.55 + 0.45 * r.random()
                        d.rectangle([wx, wy, wx + cw, wy + ch], fill=tuple(int(v * k) for v in lamp))
            x += w + int(r.random() * 14)
    img = np.asarray(pil, np.float32).copy()
    img = glow(img, W * 0.4, ground, 520, (255, 150, 110), 0.22)
    return water(img, r, 0.74, (8, 8, 30), 0.2, 0.9)


def planet(r):
    img = sky([(0, (2, 3, 12)), (1, (10, 8, 30))])
    for color, strength in (((110, 50, 170), 0.6), ((30, 110, 170), 0.5), ((210, 80, 120), 0.3)):
        n = fbm(r, 560, 420, 7, X + 260 * fbm(r, 300, 300, 4), Y, 0.58)
        img = mix(img, rgb(color), np.clip((n - 0.5) * 2.6, 0, 1) * strength)
    img = stars(img, r, 1500, 0.99)
    cx, cy, R = W * 0.62, H * 0.48, H * 0.31
    dx, dy = (X - cx) / R, (Y - cy) / R
    tilt = -0.36
    u = dx * np.cos(tilt) + dy * np.sin(tilt)
    v = -dx * np.sin(tilt) + dy * np.cos(tilt)
    rr = np.hypot(u, v / 0.27)
    bands = 0.55 + 0.45 * np.sin(rr * 46) * np.sin(rr * 17 + 1.7)
    ring = np.clip((rr - 1.3) * 40, 0, 1) * np.clip((2.25 - rr) * 40, 0, 1) * (1 - 0.85 * ((rr > 1.78) & (rr < 1.87)))
    d2 = dx * dx + dy * dy
    body = np.clip((1 - np.sqrt(d2)) * R + 0.5, 0, 1)
    z = np.sqrt(np.clip(1 - d2, 0, 1))
    lat = v * 7 + 1.6 * fbm(r, 120, 60, 5) + 0.3 * np.sin(u * 3)
    stripe = np.interp(lat % 4, [0, 1, 2, 3, 4], [0, 1, 0.3, 0.8, 0])
    surface = mix(np.zeros_like(img) + rgb((214, 150, 96)), rgb((250, 224, 180)), stripe)
    lit = np.clip(-0.68 * dx - 0.45 * dy + 0.58 * z, 0, 1)
    surface = surface * (0.06 + 1.05 * lit[..., None]) * (0.55 + 0.45 * z[..., None])
    img = glow(img, cx, cy, R * 1.25, (250, 190, 140), 0.14)
    img = img + (surface - img) * body[..., None]
    ring_color = mix(np.zeros_like(img) + rgb((168, 140, 126)), rgb((246, 226, 196)), bands)
    front = (v > 0) | (body < 0.5)
    img = img + (ring_color - img) * (ring * front * (0.55 + 0.4 * bands))[..., None]
    mx, my = W * 0.17, H * 0.27
    img = disc(img, mx, my, 40, (170, 176, 196))
    return disc(img, mx + 17, my + 8, 37, (14, 12, 36))


def canyon(r):
    img = sky([(0, (52, 122, 200)), (0.5, (196, 220, 236))])
    img = clouds(img, r, (255, 255, 255), 0.02, 0.36, 0.9, 340, 90)
    layers = ((0.44, 0.09, (184, 136, 148), 0.55), (0.56, 0.13, (178, 96, 84), 0.3),
              (0.70, 0.18, (150, 66, 46), 0.12), (0.9, 0.22, (96, 40, 30), 0.0))
    for i, (base, amp, color, haze) in enumerate(layers):
        raw = line(r, 330 + i * 60, 5, 0.55)
        top = base * H - amp * H * np.tanh(raw * 5)
        mask = np.clip(Y - top[None, :] + 0.5, 0, 1)
        strata = fbm(r, 2000, 15, 4, X * 0.03, Y + 11 * fbm(r, 200, 80, 3))
        cracks = fbm(r, 16, 210, 4, X + 30 * fbm(r, 90, 90, 3), Y)
        body = np.zeros_like(img) + rgb(color)
        body = body * (1 + (strata - 0.5)[..., None] * 0.85 + (np.clip(cracks - 0.5, -0.3, 0.3))[..., None] * 0.28)
        body = mix(body, rgb((255, 190, 130)), np.clip(1 - (Y - top[None, :]) / 18, 0, 1) * 0.7)
        body = mix(body, rgb((196, 200, 222)), haze)
        img = img + (body - img) * mask[..., None]
    return img


def moonlake(r):
    img = sky([(0, (8, 16, 44)), (0.42, (30, 62, 112)), (0.66, (108, 150, 184))])
    img = stars(img, r, 420, 0.45)
    img = glow(img, W * 0.3, H * 0.2, 200, (190, 214, 255), 0.6)
    img = disc(img, W * 0.3, H * 0.2, 58, (246, 248, 255))
    craters = np.clip((fbm(r, 26, 26, 4) - 0.5) * 3, 0, 1) * np.clip(56 - np.hypot(X - W * 0.3, Y - H * 0.2), 0, 1)
    img = mix(img, rgb((196, 204, 226)), craters)
    img = clouds(img, r, (120, 150, 196), 0.14, 0.4, 0.55, 520, 36)
    img = ridge(img, r, 0.6, 0.1, (44, 70, 116), 340, (130, 170, 200), 0.6, peak=(0.72, 0.14, 0.13))
    img = ridge(img, r, 0.66, 0.06, (20, 36, 70), 260, (84, 120, 160), 0.4)
    img = pines(img, r, 0.69, 0.05, (8, 16, 34), 10, 0.01)
    img = water(img, r, 0.7, (8, 20, 46), 0.1, 0.6)
    spread = 26 + np.maximum(Y - H * 0.7, 0) * 0.25
    path = np.exp(-((X - W * 0.3) / spread) ** 2) * (Y >= H * 0.7)
    return mix(img, rgb((220, 236, 255)), path * np.clip((fbm(r, 30, 4, 3) - 0.52) * 7, 0, 1))


def lavender(r):
    img = sky([(0, (90, 120, 200)), (0.3, (226, 170, 190)), (0.46, (255, 214, 160))])
    img = clouds(img, r, (255, 232, 214), 0.04, 0.34, 0.85, 440, 56)
    img = glow(img, W * 0.5, H * 0.45, 200, (255, 240, 188), 1.0)
    img = ridge(img, r, 0.47, 0.035, (124, 108, 160), 380, (230, 180, 180), 0.5)
    h = int(H * 0.5)
    mask = (Y >= h)
    z = 1.0 / (np.maximum(Y - h, 0) + 14)
    across = (X - W / 2) * z * 9.0
    row = 0.5 + 0.5 * np.cos(across * 2 * np.pi / 1.5)
    bloom = fbm(r, 9, 7, 3)
    near = np.clip((Y - h) / (H - h), 0, 1)
    soil = mix(np.zeros_like(img) + rgb((96, 96, 82)), rgb((52, 40, 44)), near)
    flower = mix(np.zeros_like(img) + rgb((170, 128, 190)), rgb((104, 48, 176)), near)
    flower = flower * (0.6 + 0.95 * bloom[..., None])
    body = soil + (flower - soil) * np.clip((row - 0.34) * 3 + (bloom - 0.5) * 2.4 * near, 0, 1)[..., None]
    body = mix(body, rgb((236, 190, 170)), np.clip(1 - near * 4, 0, 1) * 0.75)
    img = np.where(mask[..., None], body, img)
    d = np.hypot((X - W * 0.66) / 1.0, (Y - H * 0.445) / 1.15)
    crown = np.clip((46 + 26 * (fbm(r, 16, 16, 4) - 0.5) - d), 0, 1)
    trunk = np.clip(5 - np.abs(X - W * 0.66), 0, 1) * ((Y > H * 0.45) & (Y < H * 0.53))
    return mix(img, rgb((48, 40, 66)), np.maximum(crown, trunk))


def glacier(r):
    img = sky([(0, (28, 84, 150)), (0.34, (120, 184, 222)), (0.56, (222, 240, 246))])
    img = clouds(img, r, (255, 255, 255), 0.05, 0.3, 0.6, 600, 36)
    img = ridge(img, r, 0.5, 0.1, (96, 130, 170), 320, (200, 226, 240), 0.55,
                snow=((255, 255, 255), (168, 200, 230)), light=(150, 180, 210), peak=(0.55, 0.2, 0.11))
    img = ridge(img, r, 0.6, 0.06, (62, 96, 138), 240, (170, 208, 232), 0.35,
                snow=((246, 252, 255), (150, 190, 226)))
    # An ice front: tall columns with deep blue cracks.
    top = H * 0.57 + 34 * line(r, 110, 6, 0.65)
    face = np.clip(Y - top[None, :] + 0.5, 0, 1)
    cols = fbm(r, 22, 320, 5, X + 40 * fbm(r, 130, 130, 3), Y, 0.6)
    ice = mix(np.zeros_like(img) + rgb((34, 118, 176)), rgb((226, 248, 252)), np.clip((cols - 0.36) * 3.2, 0, 1))
    ice = mix(ice, rgb((255, 255, 255)), np.clip(1 - (Y - top[None, :]) / 22, 0, 1))
    img = img + (ice - img) * face[..., None]
    img = water(img, r, 0.73, (10, 66, 98), 0.25, 0.8)
    pil = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(pil)
    for _ in range(22):
        y = H * 0.76 + r.random() ** 1.3 * H * 0.22
        s = 8 + (y - H * 0.74) * 0.3 * (0.3 + r.random())
        x = r.random() * W
        top_pts = [(x - s, y), (x - s * 0.5, y - s * (0.2 + 0.4 * r.random())),
                   (x, y - s * (0.3 + 0.5 * r.random())), (x + s * 0.6, y - s * 0.2), (x + s, y)]
        d.polygon(top_pts, fill=(226, 244, 250))
        d.polygon([(x - s, y), (x + s, y), (x + s * 0.5, y + s * 0.18), (x - s * 0.6, y + s * 0.2)],
                  fill=(96, 176, 204))
    return np.asarray(pil, np.float32).copy()


def lighthouse(r):
    img = sky([(0, (16, 30, 78)), (0.36, (82, 76, 140)), (0.56, (226, 126, 122)), (0.66, (252, 188, 128))])
    img = stars(img, r, 200, 0.3)
    img = clouds(img, r, (255, 150, 132), 0.2, 0.5, 0.65, 560, 34)
    img = water(img, r, 0.66, (22, 32, 72), 0.2, 1.2)
    lx, lamp = W * 0.69, H * 0.285
    ang = np.arctan2(Y - lamp, X - lx)
    reach = np.exp(-np.hypot(X - lx, Y - lamp) / 620)
    for a0 in (np.pi - 0.05, 0.12):
        diff = np.angle(np.exp(1j * (ang - a0)))
        img = mix(img, rgb((255, 238, 180)), np.exp(-(diff / 0.055) ** 2) * reach * 0.75)
    img = ridge(img, r, 1.02, 0.045, (20, 18, 40), 130, peak=(0.69, 0.42, 0.1), light=(66, 44, 70), sharp=0.65)
    pil = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(pil)
    foot = H * 0.62
    d.polygon([(lx - 34, foot), (lx - 22, lamp + 24), (lx + 22, lamp + 24), (lx + 34, foot)], fill=(232, 224, 226))
    d.polygon([(lx + 4, foot), (lx + 3, lamp + 24), (lx + 22, lamp + 24), (lx + 34, foot)], fill=(168, 152, 176))
    for k in (0.28, 0.62):
        y = lamp + 24 + (foot - lamp - 24) * k
        w = 22 + 12 * k
        d.polygon([(lx - w, y), (lx + w, y), (lx + w + 2.5, y + 28), (lx - w - 2.5, y + 28)], fill=(188, 58, 66))
    d.rectangle([lx - 28, lamp + 16, lx + 28, lamp + 26], fill=(32, 26, 48))
    d.rectangle([lx - 17, lamp - 16, lx + 17, lamp + 16], fill=(255, 232, 160))
    d.line([lx, lamp - 16, lx, lamp + 16], fill=(32, 26, 48), width=3)
    d.polygon([(lx - 25, lamp - 16), (lx, lamp - 46), (lx + 25, lamp - 16)], fill=(160, 42, 54))
    img = np.asarray(pil, np.float32).copy()
    return glow(img, lx, lamp, 46, (255, 240, 190), 0.85)


WORKS = (("Alpine Dawn", "First light on the high peaks", alpine),
         ("Northern Lights", "Curtains over a frozen lake", aurora),
         ("Golden Dunes", "Long shadows in the sand sea", dunes),
         ("Ocean Sunset", "The last minutes of the day", sunset),
         ("Misty Forest", "Morning fog between the pines", forest),
         ("City Lights", "The harbour after dark", city),
         ("Ringed World", "A giant and its quiet moon", planet),
         ("Red Canyon", "Layers of a million years", canyon),
         ("Moonlit Lake", "Still water, silver path", moonlake),
         ("Lavender Fields", "Summer evening in bloom", lavender),
         ("Blue Glacier", "Ice meeting the sea", glacier),
         ("Lighthouse", "A beam over the headland", lighthouse))


def to565(image, rng):
    """RGB888 to RGB565 with a little noise, so that skies do not show bands."""
    a = np.asarray(image, np.float32)
    n = (rng.random(a.shape[:2]) + rng.random(a.shape[:2]) - 1)[..., None]
    r = np.clip(a[..., 0] + n[..., 0] * 6, 0, 255).astype(np.uint16)
    g = np.clip(a[..., 1] + n[..., 0] * 3, 0, 255).astype(np.uint16)
    b = np.clip(a[..., 2] + n[..., 0] * 6, 0, 255).astype(np.uint16)
    return (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)).astype("<u2").tobytes()


def thumbnail(full):
    big = full.resize((TW * 3, TH * 3), Image.LANCZOS, box=(0, 0, VW, VH))
    mask = Image.new("L", big.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, big.width - 1, big.height - 1], 48, fill=255)
    out = Image.composite(big, Image.new("RGB", big.size, (0, 0, 0)), mask)
    return out.resize((TW, TH), Image.LANCZOS)


def main(out):
    os.makedirs(out, exist_ok=True)
    sheet = Image.new("RGB", (VW * 3, VH * 4))
    asm, rows = [], []
    for i, (title, text, paint) in enumerate(WORKS):
        rng = np.random.default_rng(100 + i)
        img = np.clip(paint(rng), 0, 255).astype(np.uint8)
        full = Image.fromarray(img).resize((VW, VH), Image.LANCZOS)
        full = full.filter(ImageFilter.UnsharpMask(1.2, 40, 2))
        sheet.paste(full, ((i % 3) * VW, (i // 3) * VH))
        for name, picture in ((f"full{i}", full), (f"thumb{i}", thumbnail(full))):
            path = os.path.join(out, name + ".565").replace("\\", "/")
            with open(path, "wb") as f:
                f.write(to565(picture, rng))
            asm.append(f'    ".balign 4\\n.global art_{name}\\nart_{name}:\\n.incbin \\"{path}\\"\\n"')
        rows.append(f'    {{"{title}", "{text}", art_full{i}, art_thumb{i}}},')
        print(title)
    decls = "".join(f"extern const uint16_t art_full{i}[], art_thumb{i}[];\n" for i in range(len(WORKS)))
    with open(os.path.join(out, "art.c"), "w") as f:
        f.write('/* Made by make_art.py. */\n#include "art.h"\n\n' + decls
                + '\n__asm__(".section .rodata.art,\\"a\\"\\n"\n' + "\n".join(asm)
                + '\n    ".text\\n");\n\nconst art_t art[ART_COUNT] = {\n' + "\n".join(rows) + "\n};\n")
    sheet.save(os.path.join(out, "sheet.png"))


if __name__ == "__main__":
    main(sys.argv[1])
