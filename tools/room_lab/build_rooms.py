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
FLOOR_Y = 300      # wall / floor line on screen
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
def room_albedo():
    img = np.zeros((N, N, 3), np.float32)
    # Wall: warm taupe with a soft damask-like stripe, darker wainscot below.
    stripes = 0.5 + 0.5 * np.sin(X / 9.0)
    wall = col(118, 86, 72) * (0.94 + 0.06 * stripes[..., None])
    wall = wall * (0.92 + 0.08 * noise(30, 1)[..., None])
    img[:] = wall
    wains = (Y > 222) & (Y < FLOOR_Y)
    panel = col(92, 60, 48) * (0.95 + 0.05 * noise(8, 2)[..., None])
    img[wains] = panel[wains]
    for yy0 in (222,):
        paint(img, smooth(yy0 - 3, yy0 - 1, Y) * (1 - smooth(yy0 + 2, yy0 + 4, Y)), col(150, 112, 88))
    # wainscot panels (vertical grooves)
    for gx in range(-10, 486, 62):
        paint(img, (np.abs(X - gx) < 1.2) & wains, col(70, 44, 36))
    # Floor: warm oak planks in perspective toward a vanishing point above.
    vp = (233.0, 120.0)
    fl = Y >= FLOOR_Y
    t = np.clip((Y - FLOOR_Y) / (466 + MARGIN - FLOOR_Y), 0, 1)
    ang = np.arctan2(X - vp[0], np.maximum(Y - vp[1], 1))
    plank = np.floor(ang / 0.075)
    pr = np.random.default_rng(3).random(400).astype(np.float32)
    shade = pr[(plank.astype(int) % 400)]
    grain = noise(3, 4, 2)
    wood = col(132, 80, 44) * (0.82 + 0.22 * shade[..., None]) * (0.93 + 0.07 * grain[..., None])
    seam = np.abs((ang / 0.075) - np.round(ang / 0.075)) < 0.05
    wood[seam] *= 0.62
    img[fl] = wood[fl]
    # baseboard
    paint(img, (Y > FLOOR_Y - 10) & (Y < FLOOR_Y), col(64, 40, 32))
    paint(img, (Y > FLOOR_Y - 10) & (Y < FLOOR_Y - 8), col(140, 104, 80))

    # ---- Bookshelf (left) ----
    sx0, sx1, sy0, sy1 = -12, 108, 92, FLOOR_Y
    frame = (X > sx0) & (X < sx1) & (Y > sy0) & (Y < sy1)
    paint(img, frame, col(70, 42, 28))
    inner = (X > sx0 + 8) & (X < sx1 - 8) & (Y > sy0 + 8) & (Y < sy1 - 6)
    paint(img, inner, col(36, 22, 16))
    shelves = [sy0 + 8, 146, 200, 254]
    book_cols = [(150, 52, 48), (48, 82, 120), (200, 160, 80), (70, 110, 70), (120, 70, 120),
                 (210, 200, 180), (170, 90, 50), (60, 60, 80), (180, 120, 140)]
    r = np.random.default_rng(11)
    for i in range(len(shelves) - 1):
        top, bot = shelves[i], shelves[i + 1]
        paint(img, (X > sx0 + 6) & (X < sx1 - 6) & (Y > bot - 6) & (Y < bot), col(88, 54, 36))
        x = sx0 + 10
        while x < sx1 - 14:
            w = r.integers(6, 13)
            h = r.integers(int((bot - top) * 0.55), int((bot - top) * 0.85))
            c = np.array(book_cols[r.integers(0, len(book_cols))], np.float32)
            if r.random() < 0.12 and x < sx1 - 30:   # a leaning book
                def lean(d, p, s, x=x, bot=bot, h=h, w=w):
                    pts = [p(x, bot - 6), p(x + w, bot - 6), p(x + w + h * 0.35, bot - 6 - h * 0.95),
                           p(x + h * 0.35, bot - 6 - h)]
                    d.polygon(pts, fill=255)
                paint(img, mask_from(lean, 0.3), c / 255.0)
                x += w + int(h * 0.35) + 3
                continue
            b = (X > x) & (X < x + w) & (Y > bot - 6 - h) & (Y < bot - 6)
            paint(img, b, c / 255.0 * (0.85 + 0.15 * r.random()))
            paint(img, (X > x + 1) & (X < x + w - 1) & (np.abs(Y - (bot - 6 - h * 0.7)) < 1.0), c / 255.0 * 1.25)
            x += w + 1
    # ---- Picture frame with a paw (left of the window) ----
    fx0, fy0, fx1, fy1 = 150, 108, 206, 168
    paint(img, (X > fx0) & (X < fx1) & (Y > fy0) & (Y < fy1), col(190, 150, 90))
    paint(img, (X > fx0 + 6) & (X < fx1 - 6) & (Y > fy0 + 6) & (Y < fy1 - 6), col(236, 222, 200))
    pcx, pcy = (fx0 + fx1) / 2, (fy0 + fy1) / 2 + 4

    def paw(d, p, s):
        def ell(cx, cy, rx, ry):
            a, b = p(cx - rx, cy - ry), p(cx + rx, cy + ry)
            d.ellipse([a, b], fill=255)
        ell(pcx, pcy + 4, 9, 7)
        for dx, dy in ((-12, -6), (-5, -13), (5, -13), (12, -6)):
            ell(pcx + dx, pcy + dy, 3.6, 4.4)
    paint(img, mask_from(paw, 0.3), col(232, 96, 140))
    # ---- Window frame + curtains ----
    x0, y0, x1, y1 = WIN
    paint(img, (X > x0 - 9) & (X < x1 + 9) & (Y > y0 - 9) & (Y < y1 + 12), col(232, 220, 200))
    paint(img, (X > x0 - 3) & (X < x1 + 3) & (Y > y0 - 3) & (Y < y1 + 3), col(160, 140, 120))
    paint(img, (X >= x0) & (X <= x1) & (Y >= y0) & (Y <= y1), col(60, 80, 110))   # replaced at run time
    paint(img, (X > x0 - 14) & (X < x1 + 14) & (Y > y1 + 10) & (Y < y1 + 17), col(220, 206, 186))  # sill

    def curtain(left):
        def f(d, p, s):
            if left:
                pts = [p(x0 - 22, y0 - 18), p(x0 + 6, y0 - 18), p(x0 - 2, y1 - 20), p(x0 + 4, y1 + 22),
                       p(x0 - 26, y1 + 28)]
            else:
                pts = [p(x1 - 6, y0 - 18), p(x1 + 22, y0 - 18), p(x1 + 26, y1 + 28), p(x1 - 4, y1 + 22),
                       p(x1 + 2, y1 - 20)]
            d.polygon(pts, fill=255)
        return f
    for left in (True, False):
        m = mask_from(curtain(left), 0.5)
        fold = 0.85 + 0.15 * np.sin(X / 3.2)
        paint(img, m, col(196, 120, 128))
        img[:] = img * (1 - m[..., None] * (1 - fold[..., None]) * 0.6)
    paint(img, (X > x0 - 28) & (X < x1 + 28) & (np.abs(Y - (y0 - 18)) < 2.2), col(150, 110, 70))  # rod

    # ---- Side table + lamp (right) ----
    tx, ttop = 392, 292

    def table(d, p, s):
        d.ellipse([p(tx - 52, ttop - 9), p(tx + 52, ttop + 9)], fill=255)
        d.rectangle([p(tx - 46, ttop), p(tx + 46, ttop + 14)], fill=255)
        for lx in (tx - 38, tx + 34):
            d.polygon([p(lx, ttop + 12), p(lx + 6, ttop + 12), p(lx + 4 + (lx - tx) * 0.08, 372),
                       p(lx + (lx - tx) * 0.08, 372)], fill=255)
    paint(img, mask_from(table, 0.4), col(96, 58, 36))
    paint(img, (np.abs(Y - ttop) < 3) & (np.abs(X - tx) < 48), col(150, 100, 64))
    # lamp base (ceramic) + brass stem
    def base(d, p, s):
        d.ellipse([p(tx - 17, ttop - 50), p(tx + 17, ttop - 4)], fill=255)
        d.rectangle([p(tx - 10, ttop - 8), p(tx + 10, ttop - 1)], fill=255)
    paint(img, mask_from(base, 0.3), col(200, 186, 160))
    paint(img, (np.abs(X - tx) < 2.2) & (Y > ttop - 74) & (Y < ttop - 46), col(200, 160, 80))

    def shade(d, p, s):
        d.polygon([p(tx - 22, ttop - 112), p(tx + 22, ttop - 112), p(tx + 40, ttop - 70), p(tx - 40, ttop - 70)],
                  fill=255)
    paint(img, mask_from(shade, 0.4), col(240, 226, 196))
    # a few books on the table
    paint(img, (X > tx + 18) & (X < tx + 46) & (Y > ttop - 12) & (Y < ttop - 6), col(60, 90, 130))
    paint(img, (X > tx + 20) & (X < tx + 44) & (Y > ttop - 18) & (Y < ttop - 12), col(170, 60, 60))

    # ---- Plant (front left): terracotta pot + big leaves ----
    px, ptop = 74, 318

    def pot(d, p, s):
        d.polygon([p(px - 34, ptop), p(px + 34, ptop), p(px + 26, ptop + 58), p(px - 26, ptop + 58)], fill=255)
        d.rectangle([p(px - 38, ptop - 10), p(px + 38, ptop + 4)], fill=255)
    paint(img, mask_from(pot, 0.4), col(186, 104, 70))
    paint(img, (np.abs(Y - (ptop + 4)) < 1.5) & (np.abs(X - px) < 36), col(120, 64, 44))
    leaves = [(-40, 200, 70, 22, -0.9), (10, 150, 80, 24, -0.25), (40, 205, 64, 20, 0.7),
              (-60, 255, 56, 18, -1.25), (60, 262, 52, 17, 1.1), (-10, 228, 60, 20, -0.5),
              (25, 180, 66, 20, 0.25), (-30, 130, 54, 18, -0.6), (75, 225, 46, 15, 0.95),
              (-75, 205, 44, 15, -1.0)]
    greens = [(64, 120, 64), (52, 104, 56), (80, 138, 70), (44, 92, 50)]
    for i, (dx, cy, ln, wd, a) in enumerate(leaves):
        cxl = px + dx
        stem = (px + dx * 0.15, ptop - 6)

        def leaf(d, p, s, cxl=cxl, cy=cy, ln=ln, wd=wd, a=a):
            pts = []
            for k in range(41):
                u = k / 40.0
                yv = -ln / 2 + ln * u
                w = wd * math.sin(math.pi * u) ** 0.8
                pts.append((w, yv))
            pts += [(-w, yv) for (w, yv) in reversed(pts)]
            ca, sa = math.cos(a), math.sin(a)
            d.polygon([p(cxl + x * ca - y * sa, cy + x * sa + y * ca) for x, y in pts], fill=255)
        m = mask_from(leaf, 0.35)
        g = np.array(greens[i % len(greens)], np.float32) / 255.0
        lit = 0.85 + 0.3 * smooth(-60, 40, (X - cxl) * math.cos(a) + (Y - cy) * math.sin(a))

        def stemf(d, p, s, cxl=cxl, cy=cy, ln=ln, a=a, stem=stem):
            ex = cxl - math.sin(a) * (-ln / 2) * -1
            ey = cy + math.cos(a) * (ln / 2)
            d.line([p(*stem), p(ex, ey)], fill=255, width=int(3 * s))
        paint(img, mask_from(stemf, 0.3), col(60, 100, 50))
        paint(img, m, g)
        img[:] = img * (1 - m[..., None]) + img * m[..., None] * lit[..., None]
        # midrib
        def rib(d, p, s, cxl=cxl, cy=cy, ln=ln, a=a):
            ca, sa = math.cos(a), math.sin(a)
            d.line([p(cxl + (ln / 2) * sa, cy - (ln / 2) * ca), p(cxl - (ln / 2) * sa, cy + (ln / 2) * ca)],
                   fill=255, width=max(1, int(1.2 * s)))
        paint(img, mask_from(rib, 0.2) * m, col(150, 190, 120))
    return img


def room_light(kind):
    """Returns (multiplier map HxWx3, additive glow HxWx3)."""
    lamp = (392, 205)
    x0, y0, x1, y1 = WIN
    wc = ((x0 + x1) / 2, (y0 + y1) / 2)
    d_l = np.sqrt((X - lamp[0]) ** 2 + ((Y - lamp[1]) * 1.15) ** 2)
    # light falling from the window onto the floor: a soft trapezoid
    fall = smooth(0, 1, 1 - np.abs((X - (wc[0] - (Y - y1) * 0.35)) / np.maximum(60 + (Y - y1) * 0.5, 1)))
    fall *= (Y > y1) * smooth(y1, y1 + 30, Y) * (1 - smooth(380, 466, Y))
    d_w = np.sqrt((X - wc[0]) ** 2 + (Y - wc[1]) ** 2)
    vign = 1 - 0.55 * smooth(150, 300, np.sqrt((X - 233) ** 2 + (Y - 240) ** 2))
    add = np.zeros((N, N, 3), np.float32)
    if kind == "day":
        amb = col(205, 200, 196) * 0.92
        L = amb[None, None, :] * np.ones((N, N, 1), np.float32)
        L += col(255, 246, 230)[None, None, :] * (0.55 * np.exp(-(d_w / 140) ** 2))[..., None]
        L += col(255, 240, 210)[None, None, :] * (0.45 * fall)[..., None]
        L *= (0.75 + 0.25 * vign)[..., None]
        add += col(255, 250, 235)[None, None, :] * (0.05 * np.exp(-(d_w / 90) ** 2))[..., None]
    elif kind == "eve":
        amb = col(120, 92, 92) * 0.55
        L = amb[None, None, :] * np.ones((N, N, 1), np.float32)
        lampk = np.exp(-(d_l / 170) ** 2) * 1.25 + np.exp(-(d_l / 60) ** 2) * 0.6
        L += col(255, 196, 130)[None, None, :] * lampk[..., None]
        # warm pool on the floor in front of the dog
        pool = np.exp(-(((X - 300) / 170) ** 2 + ((Y - 340) / 60) ** 2))
        L += col(255, 190, 120)[None, None, :] * (0.45 * pool)[..., None]
        L += col(120, 140, 200)[None, None, :] * (0.25 * fall)[..., None]
        L *= vign[..., None]
        # glowing shade + bloom
        shade = (np.abs(Y - (292 - 91)) < 21) & (np.abs(X - lamp[0]) < 22 + (Y - (292 - 112)) * 0.43)
        add += col(255, 214, 150)[None, None, :] * (0.55 * gaussian_filter(shade.astype(np.float32), 1.0 * SS))[..., None]
        add += col(255, 170, 90)[None, None, :] * (0.35 * np.exp(-(d_l / 80) ** 2))[..., None]
        add += col(255, 150, 70)[None, None, :] * (0.12 * np.exp(-(d_l / 190) ** 2))[..., None]
    else:  # night
        amb = col(70, 70, 104) * 0.45
        L = amb[None, None, :] * np.ones((N, N, 1), np.float32)
        L += col(150, 170, 230)[None, None, :] * (0.55 * fall + 0.35 * np.exp(-(d_w / 110) ** 2))[..., None]
        L *= vign[..., None]
    return L, add


def build_room(kind, albedo):
    L, add = room_light(kind)
    img = albedo * L + add
    # shallow depth of field: the room is a little out of focus behind Pepita
    for c in range(3):
        img[..., c] = gaussian_filter(img[..., c], 0.9 * SS)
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
    alb = room_albedo()
    sizes = {}
    for kind in ("day", "eve", "night"):
        im = build_room(kind, alb)
        path = os.path.join(ASSETS, f"room_{kind}.jpg")
        im.save(path, quality=86, optimize=True, progressive=False, subsampling=0)
        sizes[path] = os.path.getsize(path)
        if "--preview" in sys.argv:
            im.save(os.path.join(OUT, f"room_{kind}.png"))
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
