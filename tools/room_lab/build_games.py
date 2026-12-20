#!/usr/bin/env python3
"""Builds the painted backgrounds of the arcade games (v3.5, games mockups):

  assets/g_meadow.jpg  summer park: Acchiappa la pallina, Corsa nel parco,
                       Pepita equilibrista, Lancia il frisbee
  assets/g_night.jpg   night garden with stars: Caccia alle lucciole
  assets/g_snow.jpg    snowy slope seen from above: Slitta sulla neve
  assets/g_garden.jpg  5 x 5 lawn of Scava l'osso (tiles drawn in place)
  assets/g_wood.jpg    wooden board of Labirinto dell'osso

Same technique as build_rooms.py (numpy + PIL, 2x supersampling, blur like a
shallow depth of field), 466 x 466 baseline JPEGs. The watch decodes the one of
the running game into PSRAM (src/backdrop.*) and copies it under the sprites.

Geometry shared with the firmware (keep in sync with src/games.h / games.cpp):
  Dig board : x0 = 233 - 140, y0 = 233 - 140 + 10, 56 px cells
  Maze board: about 93..373 x 101..381 (5 x 56, 6 x 46, 7 x 40 px cells)

  python3 tools/room_lab/build_games.py [--preview]
"""
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(__file__))
from build_rooms import (ASSETS, MARGIN, N, OUT, ROOT, SIZE, SS, X, Y, col, mask_from,  # noqa: E402
                         noise, paint, smooth)
from scipy.ndimage import gaussian_filter  # noqa: E402

R = np.sqrt((X - 233) ** 2 + (Y - 233) ** 2)


def blur(img, s):
    for c in range(3):
        img[..., c] = gaussian_filter(img[..., c], s * SS)


def finish(img):
    img = np.clip(img, 0, 1)
    im = Image.fromarray((img * 255 + 0.5).astype(np.uint8), "RGB").resize((SIZE, SIZE), Image.LANCZOS)
    return im.crop((MARGIN, MARGIN, MARGIN + 466, MARGIN + 466))


def blobs(img, rng, n, xr, yr, rr, cols, k=1.0, squash=1.0, soft=8):
    for _ in range(n):
        cx, cy, rad = rng.uniform(*xr), rng.uniform(*yr), rng.uniform(*rr)
        m = smooth(rad, rad - soft, np.sqrt((X - cx) ** 2 + ((Y - cy) * squash) ** 2))
        c = np.array(cols[rng.integers(0, len(cols))], np.float32) / 255.0
        paint(img, m * k, c * rng.uniform(0.85, 1.1))


# ----------------------------------------------------------------------------- summer meadow
HORIZON = 238


def build_meadow():
    rng = np.random.default_rng(21)
    img = np.zeros((N, N, 3), np.float32)
    t = np.clip(Y / HORIZON, 0, 1)[..., None]
    img[:] = col(170, 206, 190) * (1 - t) + col(226, 236, 180) * t
    # far canopy: soft greens with light gaps (bokeh)
    greens = [(46, 96, 46), (62, 120, 52), (88, 140, 60), (38, 80, 44), (110, 150, 70)]
    blobs(img, rng, 70, (-40, 526), (-40, 210), (30, 70), greens, 0.95, 1.1, 14)
    for _ in range(26):
        cx, cy, rad = rng.uniform(0, 486), rng.uniform(0, 200), rng.uniform(4, 11)
        m = smooth(rad, rad - 2.5, np.sqrt((X - cx) ** 2 + (Y - cy) ** 2))
        paint(img, m * 0.55, col(240, 246, 200))
    for _ in range(9):   # trunks
        x = rng.uniform(0, 486)
        paint(img, (np.abs(X - x) < rng.uniform(3, 6)) & (Y > 150) & (Y < HORIZON + 4), col(60, 48, 36))
    blur(img, 3.0)       # far away: very soft
    # lawn with perspective, lighter far away
    lawn = smooth(HORIZON - 2, HORIZON + 6, Y)
    depth = np.clip((Y - HORIZON) / (480 - HORIZON), 0, 1)
    g = col(150, 190, 80) * (1 - depth[..., None]) + col(70, 140, 50) * depth[..., None]
    tex = noise(1.4, 31, 3)
    g = g * (1 + 0.10 * tex[..., None])
    stripes = 0.5 + 0.5 * np.sin((X - 233) / np.maximum(Y - 150, 20) * 9.0)
    g = g * (0.95 + 0.07 * stripes[..., None])
    img[:] = img * (1 - lawn[..., None]) + g * lawn[..., None]
    # little flowers (white, yellow, pink) and clover
    fl = [(255, 255, 255), (255, 228, 90), (255, 160, 200), (250, 250, 230)]
    for _ in range(260):
        x, y = rng.uniform(-10, 496), rng.uniform(HORIZON + 8, 480)
        rad = 0.8 + 2.2 * (y - HORIZON) / 240
        m = smooth(rad, rad - 0.8, np.sqrt((X - x) ** 2 + ((Y - y) * 1.6) ** 2))
        paint(img, m * 0.9, np.array(fl[rng.integers(0, len(fl))], np.float32) / 255.0)
    # grass blades in the foreground
    def blades(d, p, s):
        for _ in range(700):
            x = rng.uniform(-10, 496)
            y = rng.uniform(380, 490)
            h = rng.uniform(8, 22)
            lean = rng.uniform(-5, 5)
            d.line([p(x, y), p(x + lean, y - h)], fill=255, width=max(1, int(1.2 * s)))
    paint(img, mask_from(blades, 0.4) * 0.55, col(60, 130, 40))
    # bushes at the sides of the horizon
    blobs(img, rng, 10, (-40, 60), (HORIZON - 30, HORIZON + 10), (24, 46), greens, 0.95, 1.4, 6)
    blobs(img, rng, 10, (420, 520), (HORIZON - 30, HORIZON + 10), (24, 46), greens, 0.95, 1.4, 6)
    # warm sun from the top right, darker top for the HUD
    sun = np.exp(-(((X - 380) / 170) ** 2 + ((Y - 60) / 140) ** 2))
    img += col(255, 220, 140) * (0.30 * sun)[..., None]
    img *= (1 - 0.30 * (1 - smooth(40, 130, Y)))[..., None]
    img *= (1 - 0.22 * smooth(190, 236, R))[..., None]
    blur(img, 0.7)
    return finish(img)


# ----------------------------------------------------------------------------- night garden
def build_night():
    rng = np.random.default_rng(22)
    img = np.zeros((N, N, 3), np.float32)
    t = np.clip(Y / 330, 0, 1)[..., None]
    img[:] = col(6, 10, 30) * (1 - t) + col(18, 38, 64) * t
    # moon halo top right
    halo = np.exp(-(((X - 360) ** 2 + (Y - 96) ** 2) / (2 * 70 ** 2)))
    img += col(60, 80, 120) * (0.5 * halo)[..., None]
    paint(img, smooth(19, 17, np.sqrt((X - 360) ** 2 + (Y - 96) ** 2)), col(236, 236, 214))
    paint(img, smooth(18, 16, np.sqrt((X - 368) ** 2 + (Y - 90) ** 2)) * 0.25, col(170, 170, 160))
    # stars
    for _ in range(90):
        x, y, rad = rng.uniform(0, 486), rng.uniform(0, 260), rng.uniform(0.6, 1.6)
        m = smooth(rad, 0, np.sqrt((X - x) ** 2 + (Y - y) ** 2))
        paint(img, m, col(220, 226, 255) * rng.uniform(0.5, 1.0))
    # far tree line
    dark = [(10, 26, 30), (14, 32, 34), (8, 20, 26)]
    blobs(img, rng, 40, (-40, 526), (250, 300), (24, 56), dark, 1.0, 1.0, 8)
    blur(img, 1.2)
    # meadow
    lawn = smooth(300, 320, Y)
    m = col(14, 40, 30) * (1 + 0.15 * noise(1.5, 41, 2)[..., None])
    img[:] = img * (1 - lawn[..., None]) + m * lawn[..., None]
    # bushes in the foreground with a cold moonlit rim
    bush = [(8, 30, 20), (12, 40, 26), (6, 24, 16)]
    blobs(img, rng, 26, (-60, 546), (380, 470), (36, 80), bush, 1.0, 1.0, 10)
    rim = np.clip(noise(2.0, 42, 2), 0, 1) * smooth(400, 380, Y) * smooth(360, 390, Y)
    img += col(40, 70, 90) * (0.2 * rim)[..., None]
    def blades(d, p, s):
        for _ in range(180):
            x, y = rng.uniform(-10, 496), rng.uniform(400, 490)
            h = rng.uniform(6, 18)
            d.line([p(x, y), p(x + rng.uniform(-4, 4), y - h)], fill=255, width=max(1, int(1.1 * s)))
    paint(img, mask_from(blades, 0.4) * 0.6, col(20, 60, 40))
    img *= (1 - 0.35 * smooth(180, 236, R))[..., None]
    blur(img, 0.6)
    return finish(img)


# ----------------------------------------------------------------------------- snowy slope
def build_snow():
    rng = np.random.default_rng(23)
    img = np.zeros((N, N, 3), np.float32)
    img[:] = col(232, 240, 252)
    # soft drifts: long diagonal waves of blue shadow
    w = np.sin((X * 0.35 + Y) / 46.0 + noise(20, 51, 2) * 2.0)
    img += (col(170, 192, 228) - col(232, 240, 252)) * (0.22 * np.clip(-w, 0, 1) ** 2)[..., None]
    sh = noise(6, 52, 2)
    img += col(-30, -20, -4) * (0.06 * sh)[..., None]
    # banks at the sides with a cold shadow
    bank = smooth(140, 230, np.abs(X - 233))
    img = img * (1 - 0.18 * bank[..., None]) + col(170, 190, 225) * (0.18 * bank)[..., None]
    # sparkles
    for _ in range(160):
        x, y = rng.uniform(0, 486), rng.uniform(0, 486)
        paint(img, smooth(1.2, 0, np.sqrt((X - x) ** 2 + (Y - y) ** 2)), col(255, 255, 255))
    img *= (1 - 0.12 * smooth(200, 236, R))[..., None]
    blur(img, 0.6)
    return finish(img)


# ----------------------------------------------------------------------------- garden (dig)
DIG_N, DIG_C = 5, 56
DIG_X0, DIG_Y0 = 233 - DIG_N * DIG_C // 2, 233 - DIG_N * DIG_C // 2 + 10


def build_garden():
    rng = np.random.default_rng(24)
    img = np.zeros((N, N, 3), np.float32)
    # dark hedge all around, out of focus
    img[:] = col(16, 26, 18)
    hedge = [(24, 52, 28), (30, 64, 32), (18, 40, 22), (40, 74, 36)]
    blobs(img, rng, 80, (-40, 526), (-40, 526), (20, 50), hedge, 0.9, 1.0, 12)
    blur(img, 3.0)
    img *= (1 - 0.45 * smooth(120, 240, R))[..., None]
    # soil frame
    x0, y0 = DIG_X0, DIG_Y0
    x1, y1 = x0 + DIG_N * DIG_C, y0 + DIG_N * DIG_C

    def frame(d, p, s):
        d.rounded_rectangle([p(x0 - 9, y0 - 9), p(x1 + 9, y1 + 9)], radius=16 * s, fill=255)
    fm = mask_from(frame, 0.6)
    soil = col(70, 46, 28) * (1 + 0.18 * noise(1.0, 61, 2)[..., None])
    img[:] = img * (1 - fm[..., None]) + soil * fm[..., None]
    # shadow under the board
    sm = gaussian_filter(fm, 6 * SS)
    img *= (1 - 0.0 * sm)[..., None]
    # grass tiles
    tex = noise(0.9, 62, 3)
    for r in range(DIG_N):
        for c in range(DIG_N):
            tx0, ty0 = x0 + c * DIG_C + 3, y0 + r * DIG_C + 3
            tx1, ty1 = tx0 + DIG_C - 6, ty0 + DIG_C - 6

            def tile(d, p, s, a=(tx0, ty0, tx1, ty1)):
                d.rounded_rectangle([p(a[0], a[1]), p(a[2], a[3])], radius=9 * s, fill=255)
            tm = mask_from(tile, 0.5)
            v = np.clip((Y - ty0) / (DIG_C - 6), 0, 1)
            shade = rng.uniform(0.92, 1.06)
            gcol = (col(120, 190, 70) * (1 - v[..., None]) + col(60, 130, 44) * v[..., None]) * shade
            gcol = gcol * (1 + 0.16 * tex[..., None])
            img[:] = img * (1 - tm[..., None]) + gcol * tm[..., None]
            # top-left highlight, bottom shadow (bevel)
            hl = tm * smooth(ty0 + 6, ty0 + 1, Y)
            paint(img, hl * 0.35, col(200, 240, 140))
            bs = tm * smooth(ty1 - 6, ty1, Y)
            paint(img, bs * 0.35, col(30, 70, 26))

    def blades(d, p, s):
        for r in range(DIG_N):
            for c in range(DIG_N):
                for _ in range(16):
                    x = x0 + c * DIG_C + rng.uniform(8, DIG_C - 8)
                    y = y0 + r * DIG_C + rng.uniform(14, DIG_C - 6)
                    d.line([p(x, y), p(x + rng.uniform(-2, 2), y - rng.uniform(4, 9))], fill=255,
                           width=max(1, int(1.0 * s)))
    paint(img, mask_from(blades, 0.3) * 0.6, col(150, 215, 100))
    blur(img, 0.35)
    return finish(img)


# ----------------------------------------------------------------------------- wooden board (maze)
MAZE_X0, MAZE_Y0, MAZE_X1, MAZE_Y1 = 91, 99, 375, 383


def build_wood():
    img = np.zeros((N, N, 3), np.float32)
    # plum page background like the UI kit
    t = np.clip(R / 233, 0, 1)[..., None]
    img[:] = col(26, 19, 30) * (1 - t) + col(5, 4, 7) * t
    # shadow of the board
    def outer(d, p, s):
        d.rounded_rectangle([p(MAZE_X0 - 16, MAZE_Y0 - 16), p(MAZE_X1 + 16, MAZE_Y1 + 16)], radius=18 * s,
                            fill=255)
    om = mask_from(outer, 0.5)
    shadow = gaussian_filter(om, 8 * SS)
    shadow = np.roll(np.roll(shadow, 6 * SS, 0), 3 * SS, 1)
    img *= (1 - 0.6 * shadow)[..., None]
    # frame: darker wood with a bevel
    grain_x = noise(1.0, 71, 2)
    ring = np.sin((Y + 6 * grain_x) / 3.2) * 0.5 + 0.5
    frame = col(120, 74, 40) * (0.85 + 0.15 * ring[..., None])
    img[:] = img * (1 - om[..., None]) + frame * om[..., None]
    paint(img, om * smooth(MAZE_Y0 - 10, MAZE_Y0 - 16, Y) * 0.5, col(190, 130, 80))
    # inner board: light maple planks
    def inner(d, p, s):
        d.rectangle([p(MAZE_X0, MAZE_Y0), p(MAZE_X1, MAZE_Y1)], fill=255)
    im_ = mask_from(inner, 0.4)
    g2 = noise(0.8, 72, 3)
    lines = np.sin((Y + 10 * g2 + 3 * np.sin(X / 37)) / 2.4) * 0.5 + 0.5
    plank = np.floor((X - MAZE_X0) / 71)
    pr = np.random.default_rng(8).random(16).astype(np.float32)
    ps = pr[np.clip(plank.astype(int), 0, 15)]
    wood = col(214, 164, 104) * (0.90 + 0.10 * ps[..., None]) * (0.92 + 0.08 * lines[..., None])
    seam = (np.abs(((X - MAZE_X0) / 71) - np.round((X - MAZE_X0) / 71)) < 0.012)
    wood[seam] *= 0.8
    img[:] = img * (1 - im_[..., None]) + wood * im_[..., None]
    # inner shadow along the top / left edge of the board
    ish = im_ * (smooth(MAZE_Y0 + 8, MAZE_Y0, Y) + smooth(MAZE_X0 + 8, MAZE_X0, X)).clip(0, 1)
    img *= (1 - 0.35 * ish)[..., None]
    light = np.exp(-(((X - 180) / 220) ** 2 + ((Y - 160) / 220) ** 2))
    img *= (0.88 + 0.16 * light)[..., None]
    blur(img, 0.3)
    return finish(img)


def main():
    os.makedirs(OUT, exist_ok=True)
    jobs = [("g_meadow", build_meadow), ("g_night", build_night), ("g_snow", build_snow),
            ("g_garden", build_garden), ("g_wood", build_wood)]
    only = [a for a in sys.argv[1:] if not a.startswith("--")]
    for name, fn in jobs:
        if only and name not in only:
            continue
        im = fn()
        path = os.path.join(ASSETS, name + ".jpg")
        im.save(path, quality=85, optimize=True, progressive=False, subsampling=0)
        if "--preview" in sys.argv:
            im.save(os.path.join(OUT, name + ".png"))
        print(f"{os.path.relpath(path, ROOT)}: {os.path.getsize(path) // 1024} KB")


if __name__ == "__main__":
    main()
