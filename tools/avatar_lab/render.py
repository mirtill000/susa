#!/usr/bin/env python3
"""Avatar lab: renders style studies of Pepita for the 466x466 round AMOLED.

Every image is drawn procedurally (signed distance fields, per-shape normals,
lighting, fur noise), then quantised to RGB565 with ordered dithering, which is
exactly what the CO5300 panel can show. Run:  python3 tools/avatar_lab/render.py
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import gaussian_filter, map_coordinates

W = 466
SS = 2                      # supersampling
N = W * SS
OUT = os.path.join(os.path.dirname(__file__), "out")
RNG = np.random.default_rng(7)

yy, xx = np.mgrid[0:N, 0:N].astype(np.float32) / SS


# ----------------------------------------------------------------------------- SDF helpers
def ell(cx, cy, a, b, rot=0.0):
    c, s = math.cos(rot), math.sin(rot)
    x, y = xx - cx, yy - cy
    u, v = x * c + y * s, -x * s + y * c
    k = np.sqrt((u / a) ** 2 + (v / b) ** 2)
    return (k - 1.0) * min(a, b)


def rrect(cx, cy, w, h, r):
    qx = np.abs(xx - cx) - w / 2 + r
    qy = np.abs(yy - cy) - h / 2 + r
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h - k * h * (1 - h)


def cov(d, soft=0.6):
    return np.clip(0.5 - d / soft, 0, 1)


def noise(scale, seed):
    r = np.random.default_rng(seed).standard_normal((N, N)).astype(np.float32)
    r = gaussian_filter(r, scale * SS)
    return r / (r.std() + 1e-6)


def streak_noise(sx, sy, seed):
    """Anisotropic noise: long strands along y (sy >> sx)."""
    r = np.random.default_rng(seed).standard_normal((N, N)).astype(np.float32)
    r = gaussian_filter(r, (sy * SS, sx * SS))
    return r / (r.std() + 1e-6)


FUR_V = streak_noise(0.45, 3.5, 1)
FUR_EDGE = streak_noise(0.5, 1.6, 5)          # vertical strands (ears, chest)
FUR_FINE = noise(0.7, 2)
WAVE = noise(9, 3)                       # large waves for ear curls
BLOB = noise(3, 4)
LOCKS = streak_noise(1.6, 14, 11)
ZERO = np.zeros((N, N), np.float32)


def dome_normal(d, depth):
    """Normal of a soft dome whose height is derived from the SDF."""
    h = np.sqrt(np.clip(-d / depth, 0, 1))
    h = gaussian_filter(h, 3.5 * SS)
    gy, gx = np.gradient(h * depth * 0.9)
    gx *= SS
    gy *= SS
    nz = np.ones_like(h)
    n = np.sqrt(gx * gx + gy * gy + nz)
    return -gx / n, -gy / n, nz / n


# ----------------------------------------------------------------------------- canvas
class Canvas:
    def __init__(self, bg):
        self.rgb = bg.astype(np.float32)

    def over(self, color, alpha):
        a = np.clip(alpha, 0, 1)[..., None]
        self.rgb = self.rgb * (1 - a) + color * a

    def add(self, color):
        self.rgb = self.rgb + color


def lit(albedo, n, light, amb, rim_col=None, rim_pow=3.0, spec=0.0):
    nx, ny, nz = n
    lx, ly, lz = light
    ll = math.sqrt(lx * lx + ly * ly + lz * lz)
    lam = np.clip((nx * lx + ny * ly + nz * lz) / ll, 0, 1)
    col = albedo * (amb + (1 - amb) * lam)[..., None]
    if spec:
        hz = nz * lz / ll + nx * lx / ll + ny * ly / ll
        col = col + (np.clip(hz, 0, 1) ** 30 * spec)[..., None] * 255
    if rim_col is not None:
        rim = np.clip(1 - nz, 0, 1) ** rim_pow * 1.4
        col = col + rim[..., None] * rim_col
    return col


def C(*v):
    return np.array(v, np.float32)


# ----------------------------------------------------------------------------- the dog
CHESTNUT = C(168, 78, 32)
CHESTNUT_LT = C(214, 124, 60)
CHESTNUT_DK = C(92, 38, 16)
WHITE = C(246, 240, 230)
WHITE_SH = C(196, 184, 172)


def draw_dog(cv, ox, oy, s, style="painted", mood="happy", light=(-0.5, -0.7, 0.9),
             amb=0.45, rim=None, tilt=0.0, ear_lift=0.0):
    """Sitting Blenheim Cavalier, front view. (ox, oy) = head centre, s = scale."""
    P = lambda x, y: (ox + x * s, oy + y * s)
    painted = style == "painted"
    fur_amp = 1.0 if painted else 0.0

    def shade(albedo, d, depth, spec=0.0, flat_lv=None):
        n = dome_normal(d, depth * s)
        if painted:
            return lit(albedo, n, light, amb, rim, spec=spec)
        # cel style: two tones + soft rim
        nx, ny, nz = n
        lx, ly, lz = light
        lam = (nx * lx + ny * ly + nz * lz) / math.sqrt(lx * lx + ly * ly + lz * lz)
        t = np.where(lam > 0.62, 1.0, 0.78)
        out = albedo * t[..., None]
        if rim is not None:
            out = out + (np.clip(1 - nz, 0, 1) ** 4)[..., None] * rim
        return out

    def cast(d, dy, blur, k):
        if not painted:
            return
        m = gaussian_filter(cov(d, 0.8), blur * s * SS)
        m = np.roll(m, int(dy * s * SS), axis=0)
        cv.over(C(20, 10, 10), m * k)

    def fur_edge(d, amp, strands=FUR_V):
        return d + fur_amp * amp * 0.6 * s * (FUR_EDGE * 0.8 + FUR_FINE * 0.2)

    # ground shadow
    cx, cy = P(0, 222)
    sh = cov(ell(cx, cy, 120 * s, 18 * s), 14 * s) * 0.55
    cv.over(C(0, 0, 0), sh)

    # ---- haunches (chestnut, behind everything)
    for side in (-1, 1):
        d_h = fur_edge(ell(*P(side * 70, 178), 52 * s, 48 * s), 2.0)
        hc = CHESTNUT * (1 + (0.04 * FUR_V if painted else ZERO))[..., None]
        cv.over(shade(hc, d_h, 50), cov(d_h, 0.8))

    # ---- torso: pear shape, white chest, chestnut flanks
    d_body = smin(ell(*P(0, 120), 70 * s, 78 * s), ell(*P(0, 175), 82 * s, 50 * s), 30 * s)
    d_body = fur_edge(d_body, 2.5)
    flank = np.clip((np.abs(xx - ox) / s - 40) / 30, 0, 1) * np.clip((yy - oy) / s / 120, 0, 1)
    flank = np.clip(flank + 0.25 * BLOB * (flank > 0.05), 0, 1)[..., None] * (1.0 if painted else 0.0)
    body_col = WHITE * (1 - flank) + CHESTNUT * flank
    if painted:
        body_col = body_col * (1 + 0.035 * FUR_V + 0.02 * FUR_FINE)[..., None]
    cv.over(shade(body_col, d_body, 80), cov(d_body, 0.8))

    # chest ruff (fluffy bib with long strands)
    d_bib = fur_edge(ell(*P(0, 100), 56 * s, 62 * s), 5.0)
    bib = WHITE * (1 + (0.045 * FUR_V + 0.02 * FUR_FINE if painted else ZERO))[..., None]
    cv.over(shade(bib, d_bib, 60), cov(d_bib, 0.8))

    # front legs + paws
    for side in (-1, 1):
        d_leg = rrect(*P(side * 26, 182), 42 * s, 80 * s, 20 * s)
        d_leg = fur_edge(d_leg, 1.2)
        leg = WHITE * (1 + (0.03 * FUR_V if painted else ZERO))[..., None]
        cv.over(shade(leg, d_leg, 26), cov(d_leg, 0.8))
        d_paw = ell(*P(side * 28, 222), 26 * s, 14 * s)
        cv.over(shade(WHITE * np.ones((N, N, 1)), d_paw, 14), cov(d_paw, 0.8))
        for t in (-1, 1):  # toe lines
            x0, y0 = P(side * 28 + t * 7, 220)
            d_toe = rrect(x0, y0 + 4 * s, 1.4 * s, 9 * s, 0.7 * s)
            cv.over(WHITE_SH * 0.7, cov(d_toe, 0.8) * 0.6)
    # shadow line between the legs
    cv.over(C(120, 105, 95), cov(rrect(*P(0, 192), 3 * s, 60 * s, 1.5 * s), 2 * s) * 0.5)

    # ---- ears (frame the face, hang over the shoulders)
    for side in (-1, 1):
        ex, ey = P(side * (80 + ear_lift * 4), 66 - ear_lift * 10)
        rot = side * (-0.10 - ear_lift * 0.25)
        d_ear = ell(ex, ey, 42 * s, 100 * s, rot)
        hem = np.clip((yy - ey) / (60 * s) + 0.6, 0.2, 1.5)
        if painted:
            d_ear = d_ear + s * (1.6 * FUR_EDGE + 4 * WAVE) * hem
        else:
            d_ear = d_ear + 3.0 * s * np.sin((yy - ey) / (10 * s)) * np.clip((yy - ey) / (40 * s), 0, 1)
        ear = CHESTNUT * np.ones((N, N, 1), np.float32)
        if painted:
            # long wavy locks: strand noise, displaced sideways by a slow wave
            shift = (np.sin((yy - ey) / (13 * s) + WAVE * 1.5) * 4 * s * SS).astype(np.int32)
            cols = np.clip(np.arange(N)[None, :] + shift, 0, N - 1)
            locks = np.take_along_axis(LOCKS, cols, axis=1)
            ear = ear * (1 + 0.16 * locks + 0.05 * FUR_V)[..., None]
            ear = ear + np.clip(locks - 0.8, 0, 2)[..., None] * (CHESTNUT_LT - CHESTNUT) * 0.9
        cast(d_ear, 6, 6, 0.35)
        cv.over(shade(ear, d_ear, 46, spec=0.05), cov(d_ear, 0.8))

    # ---- head
    hx, hy = P(0, 0)
    d_head = smin(ell(hx, hy - 6 * s, 80 * s, 70 * s), ell(*P(0, 32), 60 * s, 44 * s), 26 * s)
    d_head = fur_edge(d_head, 1.0, FUR_FINE)
    # colour map: chestnut with a white blaze and muzzle
    d_blaze = smin(rrect(*P(0, -34), 16 * s, 90 * s, 8 * s), ell(*P(0, 38), 46 * s, 34 * s), 22 * s)
    d_blaze = d_blaze + fur_amp * 1.4 * s * FUR_EDGE
    wb = cov(d_blaze, 3.0 * s if painted else 0.8)[..., None]
    head = CHESTNUT * (1 - wb) + WHITE * wb
    if painted:
        head = head * (1 + 0.03 * FUR_V + 0.025 * FUR_FINE)[..., None]
        for side in (-1, 1):  # darker mask around the eyes
            m = cov(ell(*P(side * 38, -4), 30 * s, 26 * s), 12 * s)[..., None] * (1 - wb)
            head = head * (1 - 0.22 * m)
        spot = cov(ell(*P(0, -46), 8 * s, 8 * s), 3 * s)[..., None]  # Blenheim spot
        head = head * (1 - spot) + CHESTNUT * spot
    cast(d_head, 10, 8, 0.45)
    cv.over(shade(head, d_head, 60, spec=0.04), cov(d_head, 0.8))

    # muzzle volume
    d_muz = ell(*P(0, 40), 40 * s, 28 * s)
    if painted:
        cv.over(shade(WHITE * np.ones((N, N, 1)), d_muz, 34), cov(d_muz, 5 * s) * 0.75)
        cv.over(C(70, 50, 40), cov(ell(*P(0, 66), 30 * s, 8 * s), 7 * s) * 0.35)

    # ---- eyes
    for side in (-1, 1):
        ecx, ecy = P(side * 38, -2)
        if mood == "sleepy":  # closed eyes: a curved lash line with a soft lid above
            rr = 15 * s
            ring = np.abs(np.hypot(xx - ecx, yy - (ecy - rr * 0.6)) - rr) - 1.6 * s
            mask = (yy > ecy - rr * 0.2) & (np.abs(xx - ecx) < rr * 0.95)
            cv.over(C(20, 8, 4), cov(ring, 0.9) * mask)
            continue
        r = 19 * s
        d_eye = ell(ecx, ecy, r, r * 0.96)
        cv.over(C(25, 10, 6), cov(d_eye - 2.2 * s, 1.0))           # dark rim
        dist = np.hypot(xx - ecx, yy - ecy) / r
        iris = C(70, 34, 18) * np.clip(1 - dist[..., None], 0, 1) ** 0.8 + C(12, 5, 3) * dist[..., None]
        if not painted:
            iris = np.where(dist[..., None] < 0.75, C(45, 22, 12), C(15, 6, 3)) * np.ones_like(iris)
        cv.over(iris, cov(d_eye, 0.8))
        pupil = cov(ell(ecx, ecy + 1 * s, r * 0.55, r * 0.55), 1.5 * s if painted else 0.8)
        cv.over(C(4, 2, 2), pupil * 0.9)
        # wet reflections: big window light + small fill + soft lower arc
        cv.over(C(255, 255, 255), cov(ell(ecx - 6 * s, ecy - 6 * s, 5.5 * s, 4.5 * s, -0.4), 0.9))
        cv.over(C(255, 255, 255), cov(ell(ecx + 6 * s, ecy + 7 * s, 2.2 * s, 2.2 * s), 0.9) * 0.85)
        if painted:
            arc = cov(np.abs(np.hypot(xx - ecx, yy - ecy) - r * 0.8) - 1.0 * s, 1.2 * s)
            arc *= np.clip((yy - ecy) / r, 0, 1)
            cv.over(C(150, 90, 60), arc * cov(d_eye, 1) * 0.5)

    # ---- nose
    nx_, ny_ = P(0, 22)
    d_nose = smin(ell(nx_, ny_, 15 * s, 10 * s), ell(nx_, ny_ + 6 * s, 7 * s, 5 * s), 6 * s)
    nose = shade(C(28, 22, 22) * np.ones((N, N, 1)), d_nose, 12, spec=0.25)
    cv.over(nose, cov(d_nose, 0.8))
    cv.over(C(230, 230, 240), cov(ell(nx_ - 4 * s, ny_ - 5 * s, 4.5 * s, 2.2 * s, -0.2), 1.0) * 0.75)
    for side in (-1, 1):
        cv.over(C(5, 3, 3), cov(ell(nx_ + side * 6 * s, ny_ + 1.5 * s, 3 * s, 2 * s, side * 0.5), 0.9))

    # ---- mouth
    mx, my = P(0, 32)
    philtrum = rrect(mx, my + 3 * s, 1.6 * s, 10 * s, 0.8 * s)
    cv.over(C(80, 55, 50), cov(philtrum, 0.9) * 0.8)
    for side in (-1, 1):
        cx0, cy0 = mx + side * 12 * s, my + 8 * s
        ring = np.abs(np.hypot(xx - cx0, yy - cy0) - 12 * s) - 1.1 * s
        mask = (yy > cy0) & ((xx - mx) * side > 0)
        cv.over(C(70, 45, 40), cov(ring, 0.9) * mask * 0.9)
    if mood == "happy":
        d_t = smin(ell(mx, my + 27 * s, 10 * s, 12 * s), rrect(mx, my + 17 * s, 18 * s, 6 * s, 3 * s), 4 * s)
        tongue = shade(C(232, 98, 110) * np.ones((N, N, 1)), d_t, 10, spec=0.2)
        cv.over(tongue, cov(d_t, 0.8))
        cv.over(C(170, 60, 75), cov(rrect(mx, my + 27 * s, 1.4 * s, 12 * s, 0.7 * s), 0.9) * 0.6)


def head_color_at(head, x, y):
    i, j = int(y * SS), int(x * SS)
    i = max(0, min(N - 1, i))
    j = max(0, min(N - 1, j))
    return head[i, j] if head.ndim == 3 else head


# ----------------------------------------------------------------------------- scenery
def bg_gradient(top, bottom, floor=None):
    t = (yy / W)[..., None]
    img = C(*top) * (1 - t) + C(*bottom) * t
    if floor is not None:
        y0, col, glow = floor
        f = np.clip((yy - y0) / 30, 0, 1)[..., None]
        img = img * (1 - f) + C(*col) * f
    return img


def bloom(cv, x, y, r, col, strength=1.0):
    d = np.hypot(xx - x, yy - y)
    cv.add((np.exp(-(d / r) ** 2) * strength)[..., None] * C(*col))


# ----------------------------------------------------------------------------- output
BAYER = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) + 0.5) / 16


def to_device(rgb, ui=None):
    """Downsample, quantise to RGB565 with ordered dithering, mask to the round panel."""
    img = rgb.reshape(W, SS, W, SS, 3).mean(axis=(1, 3))
    img = np.clip(img, 0, 255)
    b = np.tile(BAYER, (W // 4 + 1, W // 4 + 1))[:W, :W][..., None]
    q = np.empty_like(img)
    for ch, bits in ((0, 5), (1, 6), (2, 5)):
        lv = (1 << bits) - 1
        v = img[..., ch] / 255 * lv
        q[..., ch] = np.floor(v + b[..., 0]) / lv * 255
    out = Image.fromarray(np.clip(q, 0, 255).astype(np.uint8))
    if ui:
        ui(out)
    m = Image.new("L", (W, W), 0)
    ImageDraw.Draw(m).ellipse((0, 0, W - 1, W - 1), fill=255)
    res = Image.new("RGB", (W, W), (0, 0, 0))
    res.paste(out, (0, 0), m)
    return res


def font(sz, bold=True):
    for p in ("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf" if bold else
              "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",):
        if os.path.exists(p):
            return ImageFont.truetype(p, sz)
    return ImageFont.load_default()


def home_ui(name="Pepita", lv=5, time_s="10:42", temp="14°", hearts=4, light=True):
    def f(im):
        d = ImageDraw.Draw(im)
        fg = (255, 255, 255)
        d.text((W / 2, 52), time_s, font=font(24), fill=fg, anchor="mm")
        d.text((W / 2, 80), "☀ " + temp if light else "☾ " + temp, font=font(15, False), fill=(220, 220, 230), anchor="mm")
        d.text((W / 2 - 10, 392), name, font=font(30), fill=fg, anchor="rm")
        d.text((W / 2 + 4, 394), "♥", font=font(26), fill=(255, 80, 140), anchor="lm")
        d.text((W / 2 + 36, 396), f"Lv.{lv}", font=font(20), fill=(255, 210, 60), anchor="lm")
        for i in range(5):
            x = W / 2 - 54 + i * 27
            d.text((x, 428), "♥" if i < hearts else "♡", font=font(22), fill=(255, 80, 140), anchor="mm")
    return f


# ----------------------------------------------------------------------------- scenes
def scene(name, style, mood, bg, light, amb, rim, ui, extras=None, ox=233, oy=165, s=0.92, **kw):
    cv = Canvas(bg)
    if extras and "pre" in extras:
        extras["pre"](cv)
    draw_dog(cv, ox, oy, s, style=style, mood=mood, light=light, amb=amb, rim=rim, **kw)
    if extras and "post" in extras:
        extras["post"](cv)
    im = to_device(cv.rgb, ui)
    im.save(os.path.join(OUT, name + ".png"))
    print("wrote", name)
    return im


def main():
    os.makedirs(OUT, exist_ok=True)
    which = sys.argv[1:] or ["a", "b", "c", "d", "e"]
    day_bg = bg_gradient((14, 30, 70), (40, 52, 96), floor=(330, (22, 20, 30), None))

    def warm_floor(cv):
        d = ell(233, 372, 200, 40)
        cv.over(C(70, 40, 40), cov(d, 30) * 0.6)

    if "a" in which:  # A: illustrated (cel shading) - drawable live on the watch
        scene("A_illustrato", "cel", "happy", day_bg, (-0.5, -0.7, 0.9), 0.5, C(60, 80, 140),
              home_ui(), {"pre": warm_floor})
    if "b" in which:  # B: painted, realistic fur and light
        scene("B_realistico", "painted", "happy", day_bg, (-0.5, -0.8, 0.8), 0.55, C(50, 70, 130),
              home_ui(), {"pre": warm_floor})
    if "c" in which:  # C: OLED night - pure black, moon rim light, fireflies with bloom
        night = np.zeros((N, N, 3), np.float32)

        def fireflies(cv):
            for (x, y, r) in ((90, 150, 7), (380, 120, 6), (350, 300, 8), (120, 310, 5), (300, 70, 4)):
                bloom(cv, x, y, r * 3.5, (120, 160, 40), 0.9)
                bloom(cv, x, y, r * 0.8, (255, 255, 180), 1.0)
        scene("C_notte_oled", "painted", "sleepy", night, (0.7, -0.6, 0.5), 0.22, C(110, 150, 255),
              home_ui(time_s="23:15", temp="6°", light=False), {"post": fireflies})
    if "d" in which:  # D: big portrait - full screen face, the OLED as a window
        bg = bg_gradient((60, 30, 20), (10, 6, 6))
        scene("D_ritratto", "painted", "happy", bg, (-0.6, -0.7, 0.8), 0.40, C(255, 170, 90),
              None, ox=233, oy=200, s=1.55)
    if "e" in which:  # E: expressions sheet
        for mood in ("happy", "neutral", "sleepy"):
            bg = bg_gradient((25, 25, 40), (8, 8, 14))
            scene("E_" + mood, "painted", mood, bg, (-0.5, -0.8, 0.8), 0.42, C(80, 90, 140),
                  None, ox=233, oy=200, s=1.45)


if __name__ == "__main__":
    main()
