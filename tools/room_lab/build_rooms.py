#!/usr/bin/env python3
"""Builds the painted backgrounds of the v3.4 look (the mockups' cosy room):

  assets/room_day.jpg    Pepita's living room by day (window light, lamp off)
  assets/room_eve.jpg    the same room in the evening (table lamp on, warm)
  assets/room_night.jpg  at night (lamp off, moonlight from the window)
  assets/park.jpg        autumn park for the real walk screen

Everything is painted procedurally (numpy + PIL) at 2x supersampling, lit with
a simple light map (ambient + lamp + window), slightly blurred like a photo
with shallow depth of field, then saved as baseline JPEG. The watch decodes the
JPEG once into PSRAM (M5GFX drawJpg) and copies it under the dog every frame.

The room is 486 x 486: the 466 px screen plus 10 px of margin on each side for
the tilt parallax. The window pane (WIN below, screen coordinates) is painted
at run time with the real sky of the moment (sun, moon, clouds, rain, snow).

  python3 tools/room_lab/build_rooms.py [--preview]
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import gaussian_filter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ASSETS = os.path.join(ROOT, "assets")
OUT = os.path.join(os.path.dirname(__file__), "out")
SS = 2
MARGIN = 10
SIZE = 466 + 2 * MARGIN
N = SIZE * SS
# Window pane in screen coordinates (keep in sync with ui_screens.cpp kWin*).
WIN = (270, 104, 364, 188)
FLOOR_Y = 318      # wall / floor line on screen
RNG = np.random.default_rng(7)

yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
X = xx / SS - MARGIN   # screen coordinates
Y = yy / SS - MARGIN


def col(*v):
    return np.array(v, np.float32) / 255.0


def mask_from(draw_fn, blur=0.6):
    im = Image.new("L", (N, N), 0)
    d = ImageDraw.Draw(im)
    draw_fn(d, lambda x, y: ((x + MARGIN) * SS, (y + MARGIN) * SS), SS)
    m = np.asarray(im, np.float32) / 255.0
    if blur:
        m = gaussian_filter(m, blur * SS)
    return m


def paint(img, m, c):
    m = m[..., None]
    img[:] = img * (1 - m) + np.asarray(c, np.float32) * m


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def noise(scale, seed, octaves=3):
    r = np.random.default_rng(seed)
    out = np.zeros((N, N), np.float32)
    amp = 1.0
    for o in range(octaves):
        n = r.standard_normal((N, N)).astype(np.float32)
        out += gaussian_filter(n, scale * SS / (2 ** o)) * amp
        amp *= 0.5
    out /= (np.abs(out).max() + 1e-6)
    return out


# ----------------------------------------------------------------------------- the room
# ----------------------------------------------------------------------------- the room
# v3.6 (home mockup): a dark, cosy living room with shallow depth of field.
# A backlit plant and a sideboard on the left, a side table with a glowing lamp
# on the right, a dark wooden floor and a round red / cream striped rug in the
# middle, where Pepita sits. No window: the weather is in the status bar.
RUG = (233, 376, 178, 42)   # centre x, centre y, radius x, radius y (keep in sync with ui_screens.cpp)
LAMP = (412, 252)            # centre of the lamp shade


def leaf_mask(cx, cy, ln, wd, a, blur=0.35):
    def leaf(d, p, s):
        pts = []
        for k in range(41):
            u = k / 40.0
            yv = -ln / 2 + ln * u
            w = wd * math.sin(math.pi * u) ** 0.8
            pts.append((w, yv))
        pts += [(-w, yv) for (w, yv) in reversed(pts)]
        ca, sa = math.cos(a), math.sin(a)
        d.polygon([p(cx + x * ca - y * sa, cy + x * sa + y * ca) for x, y in pts], fill=255)
    return mask_from(leaf, blur)


def room_back():
    """Everything behind the rug (blurred later)."""
    img = np.zeros((N, N, 3), np.float32)
    # wall: plum-brown, a little lighter in the middle behind Pepita
    t = np.clip(Y / FLOOR_Y, 0, 1)[..., None]
    img[:] = col(40, 28, 40) * (1 - t) + col(66, 44, 52) * t
    mid = np.exp(-(((X - 233) / 170) ** 2 + ((Y - 220) / 140) ** 2))
    img += col(40, 22, 40) * (0.8 * mid)[..., None]
    img *= (0.96 + 0.04 * noise(30, 1)[..., None])
    # a tall dark curtain / doorway behind the lamp
    paint(img, smooth(14, 10, np.abs(X - 420)) * (Y < FLOOR_Y), col(30, 22, 30))
    # floor: dark warm wood planks in perspective
    vp = (233.0, 60.0)
    fl = smooth(FLOOR_Y - 1, FLOOR_Y + 2, Y)
    ang = np.arctan2(X - vp[0], np.maximum(Y - vp[1], 1))
    plank = np.floor(ang / 0.06)
    pr = np.random.default_rng(3).random(400).astype(np.float32)
    shade = pr[(plank.astype(int) % 400)]
    wood = col(70, 44, 30) * (0.85 + 0.2 * shade[..., None]) * (0.93 + 0.07 * noise(3, 4, 2)[..., None])
    seam = np.abs((ang / 0.06) - np.round(ang / 0.06)) < 0.05
    wood[seam] *= 0.7
    img[:] = img * (1 - fl[..., None]) + wood * fl[..., None]
    # skirting board
    paint(img, (Y > FLOOR_Y - 8) & (Y < FLOOR_Y), col(36, 24, 26))

    # ---- left: sideboard with a plant on it, a low pouf in front ----
    sx0, sx1, sy0 = -12, 92, 214
    paint(img, (X > sx0) & (X < sx1) & (Y > sy0) & (Y < FLOOR_Y + 6), col(58, 38, 30))
    paint(img, (X > sx0) & (X < sx1 + 4) & (Y > sy0 - 6) & (Y < sy0), col(92, 62, 44))
    for dy in (250, 286):   # drawer lines + knobs
        paint(img, (X > sx0 + 4) & (X < sx1 - 4) & (np.abs(Y - dy) < 0.8), col(36, 24, 20))
        paint(img, smooth(2.2, 1.0, np.sqrt((X - (sx1 - 22)) ** 2 + (Y - (dy + 16)) ** 2)), col(200, 160, 90))
    # pouf
    def pouf(d, p, s):
        d.rounded_rectangle([p(96, 276), p(160, FLOOR_Y + 14)], radius=10 * s, fill=255)
    paint(img, mask_from(pouf, 0.5), col(96, 70, 66))
    paint(img, (X > 100) & (X < 156) & (np.abs(Y - 279) < 2), col(140, 110, 100))
    # pot on the sideboard
    px, ptop = 46, 176
    def pot(d, p, s):
        d.polygon([p(px - 24, ptop), p(px + 24, ptop), p(px + 18, sy0 - 6), p(px - 18, sy0 - 6)], fill=255)
    paint(img, mask_from(pot, 0.4), col(150, 104, 80))
    # big leaves, backlit (yellow-green at the edges)
    leaves = [(-30, 120, 74, 24, -0.5), (20, 96, 80, 26, 0.15), (60, 130, 64, 20, 0.8),
              (-10, 70, 66, 22, -0.2), (40, 60, 58, 19, 0.45), (-50, 160, 56, 18, -1.0),
              (80, 92, 52, 17, 0.9), (0, 140, 60, 20, -0.6), (95, 150, 44, 15, 1.2)]
    for i, (dx, cy, ln, wd, a) in enumerate(leaves):
        m = leaf_mask(px + dx, cy, ln, wd, a)
        base = col(70, 96, 40) if i % 2 else col(92, 120, 44)
        rim = np.clip(gaussian_filter(m, 2.5 * SS), 0, 1)
        edge = np.clip(m - rim * 0.85, 0, 1)
        paint(img, m, base)
        img += col(200, 210, 90) * (0.55 * edge)[..., None]
        def rib(d, p, s, cx=px + dx, cy=cy, ln=ln, a=a):
            ca, sa = math.cos(a), math.sin(a)
            d.line([p(cx + (ln / 2) * sa, cy - (ln / 2) * ca), p(cx - (ln / 2) * sa, cy + (ln / 2) * ca)],
                   fill=255, width=max(1, int(1.2 * s)))
        paint(img, mask_from(rib, 0.2) * m, col(170, 190, 90))

    # ---- right: side table with the lamp ----
    tx, ttop = LAMP[0], 296
    def table(d, p, s):
        d.ellipse([p(tx - 56, ttop - 8), p(tx + 56, ttop + 8)], fill=255)
        d.rectangle([p(tx - 50, ttop), p(tx + 50, ttop + 12)], fill=255)
        for lx in (tx - 40, tx + 36):
            d.polygon([p(lx, ttop + 10), p(lx + 6, ttop + 10), p(lx + 4 + (lx - tx) * 0.08, 360),
                       p(lx + (lx - tx) * 0.08, 360)], fill=255)
    paint(img, mask_from(table, 0.4), col(80, 50, 34))
    paint(img, (np.abs(Y - (ttop - 1)) < 2.5) & (np.abs(X - tx) < 52), col(150, 100, 64))
    def lbase(d, p, s):
        d.ellipse([p(tx - 13, ttop - 34), p(tx + 13, ttop - 2)], fill=255)
    paint(img, mask_from(lbase, 0.3), col(170, 140, 100))
    paint(img, (np.abs(X - tx) < 2) & (Y > LAMP[1] + 18) & (Y < ttop - 30), col(190, 150, 80))
    def shade_(d, p, s):
        d.polygon([p(tx - 22, LAMP[1] - 24), p(tx + 22, LAMP[1] - 24), p(tx + 38, LAMP[1] + 20),
                   p(tx - 38, LAMP[1] + 20)], fill=255)
    paint(img, mask_from(shade_, 0.4), col(236, 200, 150))
    # a small candle and a frame on the sideboard catch the light
    paint(img, smooth(4, 2, np.sqrt((X - 78) ** 2 + ((Y - 206) * 0.6) ** 2)), col(230, 220, 200))
    return img


def rug_layer():
    """The round striped rug: colour, alpha mask."""
    cx, cy, rx, ry = RUG
    d = np.sqrt(((X - cx) / rx) ** 2 + ((Y - cy) / ry) ** 2)
    mask = smooth(1.0, 0.985, d)
    rings = np.floor(d * 15.0)
    red = col(176, 50, 60)
    cream = col(226, 204, 186)
    pink = col(206, 112, 116)
    k = (rings % 4)[..., None]
    ring_col = np.where(k == 0, cream, np.where(k == 1, red, np.where(k == 2, pink, red)))
    ring_col = np.where((d < 0.14)[..., None], red, ring_col)
    # woven texture: radial fibres + noise
    ang = np.arctan2((Y - cy) / ry, (X - cx) / rx)
    weave = 0.9 + 0.1 * np.sin(ang * 160) * np.sin(d * 15 * math.pi * 2)
    tex = 0.94 + 0.06 * noise(0.6, 81, 2)
    col_ = ring_col * (weave * tex)[..., None]
    # thickness: darker rim at the front edge
    rim = smooth(0.92, 1.0, d) * smooth(cy - 10, cy + 30, Y)
    col_ = col_ * (1 - 0.35 * rim)[..., None]
    # the rug's own soft shadow on the floor
    sh = smooth(1.08, 0.95, np.sqrt(((X - cx) / (rx + 6)) ** 2 + ((Y - cy - 6) / (ry + 4)) ** 2))
    return col_, mask, sh


def room_light(kind):
    """Multiplier map and additive glow for day / eve / night."""
    lx, ly = LAMP
    d_l = np.sqrt((X - lx) ** 2 + ((Y - ly) * 1.1) ** 2)
    vign = 1 - 0.65 * smooth(140, 300, np.sqrt((X - 233) ** 2 + (Y - 250) ** 2))
    add = np.zeros((N, N, 3), np.float32)
    shade = np.exp(-(((X - lx) / 30) ** 2 + ((Y - ly) / 20) ** 2))
    if kind in ("day", "eve"):
        k = 1.0 if kind == "day" else 0.8
        amb = col(200, 180, 190) * (0.78 * k)
        L = amb[None, None, :] * np.ones((N, N, 1), np.float32)
        lamp = np.exp(-(d_l / 160) ** 2) * 1.1 + np.exp(-(d_l / 55) ** 2) * 0.6
        L += col(255, 190, 120)[None, None, :] * lamp[..., None]
        # warm light behind the plant (backlight) and a pool on the floor
        L += col(255, 210, 140)[None, None, :] * (0.5 * np.exp(-(((X - 60) / 90) ** 2 + ((Y - 150) / 90) ** 2)))[..., None]
        pool = np.exp(-(((X - 290) / 200) ** 2 + ((Y - 360) / 70) ** 2))
        L += col(255, 190, 130)[None, None, :] * (0.45 * pool)[..., None]
        L *= vign[..., None]
        add += col(255, 214, 150) * (0.65 * shade)[..., None]
        add += col(255, 160, 80) * (0.30 * np.exp(-(d_l / 70) ** 2))[..., None]
        add += col(255, 140, 70) * (0.10 * np.exp(-(d_l / 180) ** 2))[..., None]
    else:  # night: lamp off, blue moonlight from the top left
        amb = col(90, 96, 140) * 0.45
        L = amb[None, None, :] * np.ones((N, N, 1), np.float32)
        L += col(130, 150, 220)[None, None, :] * (0.35 * np.exp(-(((X - 120) / 220) ** 2 + ((Y - 200) / 200) ** 2)))[..., None]
        L *= vign[..., None]
        add += col(80, 70, 50) * (0.10 * shade)[..., None]
    return L, add


def build_room(kind, back=None, rug=True, dark=1.0):
    if back is None:
        back = room_back()
    L, add = room_light(kind)
    img = back * L + add
    # shallow depth of field: the room is out of focus behind Pepita
    for c in range(3):
        img[..., c] = gaussian_filter(img[..., c], 1.6 * SS)
    if not rug:   # v3.8 care scenes / tricks: bare wooden floor, a bit darker (mockup)
        img = np.clip(img * dark, 0, 1)
        im = Image.fromarray((img * 255 + 0.5).astype(np.uint8), "RGB").resize((SIZE, SIZE), Image.LANCZOS)
        return im
    # rug (in focus), lit by the same light
    rc, rm, sh = rug_layer()
    img *= (1 - 0.45 * sh * (1 - rm))[..., None]
    rug = rc * gaussian_filter(L, 4 * SS) * 1.05
    if kind != "night":
        rug += col(255, 170, 90) * (0.06 * np.exp(-(((X - LAMP[0]) / 160) ** 2)))[..., None]
    img = img * (1 - rm[..., None]) + rug * rm[..., None]
    for c in range(3):
        img[..., c] = gaussian_filter(img[..., c], 0.4 * SS)
    img = np.clip(img, 0, 1)
    im = Image.fromarray((img * 255 + 0.5).astype(np.uint8), "RGB").resize((SIZE, SIZE), Image.LANCZOS)
    return im


# ----------------------------------------------------------------------------- the park
def build_park():
    img = np.zeros((N, N, 3), np.float32)
    # sky: soft autumn afternoon
    t = np.clip(Y / 200.0, 0, 1)[..., None]
    img[:] = col(150, 176, 210) * (1 - t) + col(246, 206, 160) * t
    # far trees: blobs of orange / yellow / red
    r = np.random.default_rng(5)
    far = np.zeros((N, N), np.float32)
    canopy_cols = [(214, 120, 44), (232, 170, 60), (186, 74, 40), (150, 130, 50), (226, 140, 70)]
    for i in range(46):
        cx = r.uniform(-20, 506)
        cy = r.uniform(120, 200)
        rad = r.uniform(26, 52)
        m = smooth(rad, rad - 6, np.sqrt((X - cx) ** 2 + ((Y - cy) * 1.1) ** 2))
        c = np.array(canopy_cols[r.integers(0, len(canopy_cols))], np.float32) / 255.0
        c = c * (0.7 + 0.2 * (cy - 120) / 80)
        paint(img, m * 0.95, c)
    # trunks
    for i in range(12):
        x = r.uniform(0, 486)
        paint(img, (np.abs(X - x) < 3.5) & (Y > 170) & (Y < 250), col(70, 46, 36))
    # meadow
    gm = smooth(232, 240, Y)
    paint(img, gm, col(110, 130, 60))
    grass = noise(2, 9, 2)
    img[:] = img * (1 + 0.08 * grass[..., None] * gm[..., None])
    # gravel path curving to the horizon
    def path(d, p, s):
        pts = [p(160, 238), p(300, 238), p(520, 480), p(-40, 480)]
        d.polygon(pts, fill=255)
    pm = mask_from(path, 1.0)
    paint(img, pm, col(196, 166, 128))
    pn = noise(1.2, 10, 2)
    img[:] = img * (1 + 0.10 * pn[..., None] * pm[..., None])
    # fallen leaves on the grass and the path
    for i in range(420):
        x = r.uniform(-10, 496)
        y = r.uniform(240, 480)
        rad = r.uniform(1.5, 3.5) * (0.6 + (y - 240) / 240)
        c = np.array(canopy_cols[r.integers(0, len(canopy_cols))], np.float32) / 255.0
        m = smooth(rad, rad - 1.0, np.sqrt((X - x) ** 2 + ((Y - y) * 1.8) ** 2))
        paint(img, m, c * 0.95)
    # big near tree on the left, branches over the top
    def near(d, p, s):
        d.polygon([p(-30, 480), p(40, 480), p(30, 200), p(8, 80), p(-30, 60)], fill=255)
    paint(img, mask_from(near, 1.0), col(62, 40, 30))
    for i in range(30):
        cx = r.uniform(-40, 220)
        cy = r.uniform(-30, 90)
        rad = r.uniform(30, 60)
        m = smooth(rad, rad - 10, np.sqrt((X - cx) ** 2 + ((Y - cy) * 1.2) ** 2))
        c = np.array(canopy_cols[r.integers(0, len(canopy_cols))], np.float32) / 255.0
        paint(img, m * 0.95, c * 0.9)
    # golden light
    sun = np.exp(-(((X - 380) / 160) ** 2 + ((Y - 120) / 120) ** 2))
    img += col(255, 200, 120) * (0.25 * sun)[..., None]
    # darker bottom so the step counter reads well
    img *= (1 - 0.82 * smooth(300, 380, Y))[..., None]
    img *= (1 - 0.35 * smooth(170, 240, np.sqrt((X - 233) ** 2 + (Y - 233) ** 2)))[..., None]
    for c in range(3):
        img[..., c] = gaussian_filter(img[..., c], 1.0 * SS)
    img = np.clip(img, 0, 1)
    im = Image.fromarray((img * 255 + 0.5).astype(np.uint8), "RGB").resize((SIZE, SIZE), Image.LANCZOS)
    return im.crop((MARGIN, MARGIN, MARGIN + 466, MARGIN + 466))


def main():
    os.makedirs(OUT, exist_ok=True)
    back = room_back()
    sizes = {}
    for kind in ("day", "eve", "night"):
        im = build_room(kind, back)
        path = os.path.join(ASSETS, f"room_{kind}.jpg")
        im.save(path, quality=86, optimize=True, progressive=False, subsampling=0)
        sizes[path] = os.path.getsize(path)
        if "--preview" in sys.argv:
            im.save(os.path.join(OUT, f"room_{kind}.png"))
    if "--scene-only" in sys.argv:
        sizes.clear()
    im = build_room("eve", back, rug=False, dark=0.78)
    path = os.path.join(ASSETS, "room_scene.jpg")
    im.save(path, quality=84, optimize=True, progressive=False, subsampling=0)
    sizes[path] = os.path.getsize(path)
    im = build_park()
    path = os.path.join(ASSETS, "park.jpg")
    im.save(path, quality=86, optimize=True, progressive=False, subsampling=0)
    sizes[path] = os.path.getsize(path)
    if "--preview" in sys.argv:
        im.save(os.path.join(OUT, "park.png"))
    for p, s in sizes.items():
        print(f"{os.path.relpath(p, ROOT)}: {s // 1024} KB")


if __name__ == "__main__":
    main()
