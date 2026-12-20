#!/usr/bin/env python3
"""Builds assets/pepita.avp: the realistic, layered Pepita used by the firmware.

The dog is drawn procedurally (signed distance fields, dome normals, key light,
fur strand noise) at 2x supersampling, cut into layers that the watch composes
at run time like a puppet:

  sit  (box 256x256 = the old 32x32 sprite x8): tail0..2, body, bodypaw, earL,
       earR (separate so they can swing), head, eye_*, lid1/lid2 (eyelids at 1/3
       and 2/3 for a smooth blink), mouth_*, accessories (neck / head / eyes
       slots), crown, event hats
  run  (box 288x192 = 36x24 x8): run0..run3, side view gallop
  sleep(box 288x144 = 36x18 x8): curled up asleep

Pixel format "AVP3": RGB565 premultiplied by alpha (little endian), alpha 8 bit,
rim 8 bit. The rim value is how much the surface faces
away from the viewer: the watch adds a coloured rim light with it (warm in
daylight, moonlight blue at night) on the black OLED.

  python3 tools/avatar_lab/build_assets.py [--preview]
"""
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT_PACK = os.path.join(ROOT, "assets", "pepita.avp")
OUT_DIR = os.path.join(os.path.dirname(__file__), "out")
SS = 2
M = 48  # margin around each box (hats and tails can stick out)


def C(*v):
    return np.array(v, np.float32)


CHESTNUT = C(168, 78, 32)
CHESTNUT_LT = C(214, 124, 60)
WHITE = C(246, 240, 230)
WHITE_SH = C(196, 184, 172)
LIGHT = (-0.5, -0.8, 0.8)
AMB = 0.55


# ----------------------------------------------------------------------------- grid + noise
class Grid:
    def __init__(self, bw, bh, seed=1):
        self.bw, self.bh = bw, bh
        self.W, self.H = bw + 2 * M, bh + 2 * M
        self.NW, self.NH = self.W * SS, self.H * SS
        yy, xx = np.mgrid[0:self.NH, 0:self.NW].astype(np.float32) / SS
        self.xx, self.yy = xx - M, yy - M  # box coordinates
        self.fur_v = self.streak(0.45, 3.5, seed)
        self.fur_edge = self.streak(0.5, 1.6, seed + 4)
        self.fine = self.noise(0.7, seed + 1)
        self.wave = self.noise(9, seed + 2)
        self.blob = self.noise(3, seed + 3)
        self.locks = self.streak(1.6, 14, seed + 10)
        self.zero = np.zeros((self.NH, self.NW), np.float32)

    def noise(self, sc, seed):
        r = np.random.default_rng(seed).standard_normal((self.NH, self.NW)).astype(np.float32)
        r = gaussian_filter(r, sc * SS)
        return r / (r.std() + 1e-6)

    def streak(self, sx, sy, seed):
        r = np.random.default_rng(seed).standard_normal((self.NH, self.NW)).astype(np.float32)
        r = gaussian_filter(r, (sy * SS, sx * SS))
        return r / (r.std() + 1e-6)


G = None  # current grid


def ell(cx, cy, a, b, rot=0.0):
    c, s = math.cos(rot), math.sin(rot)
    x, y = G.xx - cx, G.yy - cy
    u, v = x * c + y * s, -x * s + y * c
    return (np.sqrt((u / a) ** 2 + (v / b) ** 2) - 1.0) * min(a, b)


def rrect(cx, cy, w, h, r):
    qx = np.abs(G.xx - cx) - w / 2 + r
    qy = np.abs(G.yy - cy) - h / 2 + r
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


def capsule(x0, y0, x1, y1, r0, r1=None):
    r1 = r0 if r1 is None else r1
    px, py = G.xx - x0, G.yy - y0
    bx, by = x1 - x0, y1 - y0
    h = np.clip((px * bx + py * by) / (bx * bx + by * by + 1e-6), 0, 1)
    return np.hypot(px - bx * h, py - by * h) - (r0 + (r1 - r0) * h)


def poly(points):
    """Polygon as a pseudo-SDF: rasterised at supersampling, then blurred a bit."""
    im = Image.new("L", (G.NW, G.NH), 0)
    ImageDraw.Draw(im).polygon([((x + M) * SS, (y + M) * SS) for x, y in points], fill=255)
    m = gaussian_filter(np.asarray(im, np.float32) / 255, 0.6 * SS)
    return (0.5 - m) * 4.0  # negative inside, ~0 at the edge


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h - k * h * (1 - h)


def cov(d, soft=0.6):
    return np.clip(0.5 - d / soft, 0, 1)


def dome_normal(d, depth):
    h = np.sqrt(np.clip(-d / depth, 0, 1))
    h = gaussian_filter(h, 3.5 * SS)
    gy, gx = np.gradient(h * depth * 0.9)
    gx *= SS
    gy *= SS
    n = np.sqrt(gx * gx + gy * gy + 1)
    return -gx / n, -gy / n, 1 / n


def shade(albedo, d, depth, spec=0.0):
    nx, ny, nz = dome_normal(d, depth)
    lx, ly, lz = LIGHT
    ll = math.sqrt(lx * lx + ly * ly + lz * lz)
    lam = np.clip((nx * lx + ny * ly + nz * lz) / ll, 0, 1)
    col = albedo * (AMB + (1 - AMB) * lam)[..., None]
    if spec:
        hz = (nx * lx + ny * ly + nz * lz) / ll
        col = col + (np.clip(hz, 0, 1) ** 30 * spec)[..., None] * 255
    rim = np.clip(1 - nz, 0, 1) ** 1.6
    return col, rim


def solid(c):
    return c * np.ones((G.NH, G.NW, 1), np.float32)


# ----------------------------------------------------------------------------- layer
class Layer:
    """Premultiplied RGB + alpha + rim, at supersampled resolution."""

    def __init__(self):
        self.rgb = np.zeros((G.NH, G.NW, 3), np.float32)
        self.a = np.zeros((G.NH, G.NW), np.float32)
        self.rim = np.zeros((G.NH, G.NW), np.float32)

    def over(self, color, alpha, rim=None):
        a = np.clip(alpha, 0, 1)
        if isinstance(color, tuple):
            color, rim = color
        self.rgb = self.rgb * (1 - a[..., None]) + color * a[..., None]
        r = rim if rim is not None else 0.0
        self.rim = self.rim * (1 - a) + r * a
        self.a = self.a * (1 - a) + a

    def darken(self, alpha, col=C(20, 10, 10)):
        """Shadow that only touches what is already in this layer."""
        a = np.clip(alpha, 0, 1) * self.a
        self.rgb = self.rgb * (1 - np.clip(alpha, 0, 1)[..., None]) + col * a[..., None]

    def export(self):
        """Downsample to 1x, trim, return (ox, oy, w, h, bytes, preview RGBA)."""
        H, W = G.H, G.W
        rgb = self.rgb.reshape(H, SS, W, SS, 3).mean(axis=(1, 3))
        a = self.a.reshape(H, SS, W, SS).mean(axis=(1, 3))
        rim = (self.rim * self.a).reshape(H, SS, W, SS).mean(axis=(1, 3)) / np.maximum(a, 1e-3)
        ys, xs = np.where(a > 1 / 128)
        if len(xs) == 0:
            return None
        x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
        rgb, a, rim = rgb[y0:y1, x0:x1], a[y0:y1, x0:x1], rim[y0:y1, x0:x1]
        a8 = np.clip(np.round(a * 255), 0, 255).astype(np.uint16)
        # keep colour premultiplied by the *quantised* alpha
        aq = a8 / 255.0
        pm = rgb / np.maximum(a, 1e-4)[..., None] * aq[..., None]
        pm = np.clip(pm, 0, 255)
        bay = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) + 0.5) / 16
        h, w = a.shape
        b = np.tile(bay, (h // 4 + 1, w // 4 + 1))[:h, :w]
        r5 = np.clip(np.floor(pm[..., 0] / 255 * 31 + b), 0, 31).astype(np.uint16)
        g6 = np.clip(np.floor(pm[..., 1] / 255 * 63 + b), 0, 63).astype(np.uint16)
        b5 = np.clip(np.floor(pm[..., 2] / 255 * 31 + b), 0, 31).astype(np.uint16)
        c565 = (r5 << 11) | (g6 << 5) | b5
        c565[a8 == 0] = 0
        r8 = np.clip(np.round(rim * 255), 0, 255).astype(np.uint8)
        px = np.zeros((h, w, 4), np.uint8)
        px[..., 0] = (c565 & 0xFF).astype(np.uint8)
        px[..., 1] = (c565 >> 8).astype(np.uint8)
        px[..., 2] = a8.astype(np.uint8)
        px[..., 3] = np.where(a8 > 0, r8, 0)
        a4 = a8  # solid test below
        # Row-span encoding: u32 row offsets, then per row u16 nspans + (u16 x, u16 n, n*4 bytes).
        rows = []
        for y in range(h):
            solid_ = a4[y] > 0
            spans, x = [], 0
            while x < w:
                if not solid_[x]:
                    x += 1
                    continue
                sx = x
                while x < w and solid_[x]:
                    x += 1
                spans.append((sx, x - sx))
            r = struct.pack("<H", len(spans))
            for sx, n in spans:
                r += struct.pack("<HH", sx, n) + px[y, sx:sx + n].tobytes()
            rows.append(r)
        table, off = b"", 4 * h
        for r in rows:
            table += struct.pack("<I", off)
            off += len(r)
        buf = np.frombuffer(table + b"".join(rows), np.uint8)
        prev = np.zeros((h, w, 4), np.uint8)
        prev[..., :3] = np.clip(pm / np.maximum(aq, 1e-3)[..., None], 0, 255).astype(np.uint8)
        prev[..., 3] = (aq * 255).astype(np.uint8)
        return int(x0 - M), int(y0 - M), w, h, buf.tobytes(), prev


# ----------------------------------------------------------------------------- front view
S = 0.74
OX, OY = 128.0, 77.0


def P(x, y):
    return OX + x * S, OY + y * S


def fur_edge(d, amp):
    return d + amp * 0.6 * S * (G.fur_edge * 0.8 + G.fine * 0.2)


def head_sdf():
    d = smin(ell(OX, OY - 6 * S, 80 * S, 70 * S), ell(*P(0, 32), 60 * S, 44 * S), 26 * S)
    return fur_edge(d, 1.0)


def ear_sdf(side, lift=0.0):
    ex, ey = P(side * (80 + lift * 4), 66 - lift * 10)
    d = ell(ex, ey, 42 * S, 100 * S, side * (-0.10 - lift * 0.25))
    hem = np.clip((G.yy - ey) / (60 * S) + 0.6, 0.2, 1.5)
    return d + S * (1.6 * G.fur_edge + 4 * G.wave) * hem, ex, ey


def cast(layer, d, dy, blur, k):
    m = gaussian_filter(cov(d, 0.8), blur * S * SS)
    m = np.roll(m, int(dy * S * SS), axis=0)
    layer.darken(m * k)


def front_tail(t):
    L = Layer()
    tx, ty = P(122 + t * 8, 128)
    d = ell(tx, ty, 17 * S, 40 * S, 0.45 + t * 0.3)
    d = d + S * (2.0 * G.fur_edge + 2.5 * G.wave)
    col = CHESTNUT * (1 + 0.12 * G.locks + 0.05 * G.fur_v)[..., None]
    tip = cov(ell(tx + 10 * S, ty - 30 * S, 14 * S, 14 * S), 10 * S)[..., None]
    col = col * (1 - tip) + WHITE * tip
    L.over(shade(col, d, 30), cov(d, 0.8))
    return L


def front_body(paw_up=False):
    L = Layer()
    # ground shadow
    L.over(C(0, 0, 0), cov(ell(*P(0, 228), 118 * S, 12 * S), 6 * S) * 0.6)
    for side in (-1, 1):  # haunches
        d_h = fur_edge(ell(*P(side * 70, 178), 52 * S, 48 * S), 2.0)
        L.over(shade(CHESTNUT * (1 + 0.04 * G.fur_v)[..., None], d_h, 50), cov(d_h, 0.8))
    d_body = smin(ell(*P(0, 120), 70 * S, 78 * S), ell(*P(0, 175), 82 * S, 50 * S), 30 * S)
    d_body = fur_edge(d_body, 2.5)
    flank = np.clip((np.abs(G.xx - OX) / S - 40) / 30, 0, 1) * np.clip((G.yy - OY) / S / 120, 0, 1)
    flank = np.clip(flank + 0.25 * G.blob * (flank > 0.05), 0, 1)[..., None]
    body = (WHITE * (1 - flank) + CHESTNUT * flank) * (1 + 0.035 * G.fur_v + 0.02 * G.fine)[..., None]
    L.over(shade(body, d_body, 80), cov(d_body, 0.8))
    d_bib = fur_edge(ell(*P(0, 100), 56 * S, 62 * S), 5.0)
    L.over(shade(WHITE * (1 + 0.045 * G.fur_v + 0.02 * G.fine)[..., None], d_bib, 60), cov(d_bib, 0.8))
    for side in (-1, 1):
        if paw_up and side == 1:
            continue
        d_leg = fur_edge(rrect(*P(side * 26, 182), 42 * S, 80 * S, 20 * S), 1.2)
        L.over(shade(WHITE * (1 + 0.03 * G.fur_v)[..., None], d_leg, 26), cov(d_leg, 0.8))
        d_paw = ell(*P(side * 28, 222), 26 * S, 14 * S)
        L.over(shade(solid(WHITE), d_paw, 14), cov(d_paw, 0.8))
        for t in (-1, 1):
            x0, y0 = P(side * 28 + t * 7, 220)
            L.over(WHITE_SH * 0.7, cov(rrect(x0, y0 + 4 * S, 1.4 * S, 9 * S, 0.7 * S), 0.8) * 0.6)
    if not paw_up:
        L.over(C(120, 105, 95), cov(rrect(*P(0, 192), 3 * S, 60 * S, 1.5 * S), 2 * S) * 0.5)
    # shadows cast by head and ears on the body
    cast(L, head_sdf(), 10, 8, 0.45)
    for side in (-1, 1):
        cast(L, ear_sdf(side)[0], 6, 6, 0.35)
    return L


def front_paw():
    """Right front paw raised at chest height ("dammi la zampa"), over the ears."""
    L = Layer()
    d_arm = fur_edge(capsule(*P(30, 150), *P(58, 112), 20 * S, 17 * S), 1.2)
    L.over(shade(WHITE * (1 + 0.03 * G.fur_v)[..., None], d_arm, 24), cov(d_arm, 0.8))
    d_paw = ell(*P(62, 104), 22 * S, 18 * S, -0.3)
    L.over(shade(solid(WHITE), d_paw, 16), cov(d_paw, 0.8))
    for t in (-1, 0, 1):  # pink pads
        px, py = P(62 + t * 9, 99 - abs(t) * 2)
        d = ell(px, py, 4.5 * S, 4 * S)
        L.over(shade(solid(C(225, 140, 150)), d, 4), cov(d, 0.8))
    px, py = P(62, 112)
    d = ell(px, py, 9 * S, 6 * S)
    L.over(shade(solid(C(225, 140, 150)), d, 6), cov(d, 0.8))
    return L


def front_ear(side, lift=0.0):
    """One ear (side -1 = screen left). Separate layers so the watch can swing
    and stretch them around EAR_PIVOT (springy ears when Pepita jumps)."""
    L = Layer()
    d, ex, ey = ear_sdf(side, lift)
    shift = (np.sin((G.yy - ey) / (13 * S) + G.wave * 1.5) * 4 * S * SS).astype(np.int32)
    cols = np.clip(np.arange(G.NW)[None, :] + shift, 0, G.NW - 1)
    locks = np.take_along_axis(G.locks, cols, axis=1)
    ear = CHESTNUT * (1 + 0.16 * locks + 0.05 * G.fur_v)[..., None]
    ear = ear + np.clip(locks - 0.8, 0, 2)[..., None] * (CHESTNUT_LT - CHESTNUT) * 0.9
    L.over(shade(ear, d, 46, spec=0.05), cov(d, 0.8))
    cast(L, head_sdf(), 10, 8, 0.45)
    return L


def ear_pivot(side):
    """Where the ear hangs from (hidden under the head), in box coordinates."""
    return P(side * 66, -18)


SOCKET = 0.40  # how dark the eye sockets are (the eyelids use the same colour)


def front_head(socket=None, muzzle=0.75):
    socket = SOCKET if socket is None else socket
    L = Layer()
    d_head = head_sdf()
    d_blaze = smin(rrect(*P(0, -34), 16 * S, 90 * S, 8 * S), ell(*P(0, 38), 46 * S, 34 * S), 22 * S)
    d_blaze = d_blaze + 1.4 * S * G.fur_edge
    wb = cov(d_blaze, 3.0 * S)[..., None]
    head = (CHESTNUT * (1 - wb) + WHITE * wb) * (1 + 0.03 * G.fur_v + 0.025 * G.fine)[..., None]
    for side in (-1, 1):
        m = cov(ell(*P(side * 38, -4), 30 * S, 26 * S), 12 * S)[..., None] * (1 - wb)
        head = head * (1 - 0.22 * m)
    spot = cov(ell(*P(0, -46), 8 * S, 8 * S), 3 * S)[..., None]
    head = head * (1 - spot) + CHESTNUT * spot
    L.over(shade(head, d_head, 60, spec=0.04), cov(d_head, 0.8))
    d_muz = ell(*P(0, 40), 40 * S, 28 * S)
    L.over(shade(solid(WHITE), d_muz, 34), cov(d_muz, 5 * S) * muzzle)
    L.over(C(70, 50, 40), cov(ell(*P(0, 66), 30 * S, 8 * S), 7 * S) * 0.35)
    # eye sockets: soft dark rim so the eye layers sit inside the face
    for side in (-1, 1):
        L.over(C(40, 18, 10), cov(ell(*P(side * 38, -2), 22 * S, 21 * S), 4 * S) * socket)
    # nose
    nx, ny = P(0, 22)
    d_nose = smin(ell(nx, ny, 15 * S, 10 * S), ell(nx, ny + 6 * S, 7 * S, 5 * S), 6 * S)
    L.over(shade(solid(C(28, 22, 22)), d_nose, 12, spec=0.25), cov(d_nose, 0.8))
    L.over(C(230, 230, 240), cov(ell(nx - 4 * S, ny - 5 * S, 4.5 * S, 2.2 * S, -0.2), 1.0) * 0.75)
    for side in (-1, 1):
        L.over(C(5, 3, 3), cov(ell(nx + side * 6 * S, ny + 1.5 * S, 3 * S, 2 * S, side * 0.5), 0.9))
    return L


_HEAD_CACHE = {}


def head_colour(socket):
    """Un-premultiplied colour of the head layer: the eyelids are cut out of it,
    so they match the fur around the eyes exactly."""
    key = (id(G), S, OX, OY, socket)
    if key not in _HEAD_CACHE:
        h = front_head(socket)
        _HEAD_CACHE[key] = h.rgb / np.maximum(h.a, 1e-4)[..., None]
    return _HEAD_CACHE[key]


def lid_edge(ecx, ecy, r, level):
    """Lower edge of the upper eyelid: closes from the top, slightly arched."""
    top = ecy - r * 1.15
    span = r * 2.15 * level
    u = np.clip((G.xx - ecx) / r, -1.2, 1.2)
    return top + span * (1 - 0.22 * u * u)


def eyelid(L, side, level, socket=None, lash="down"):
    """Upper eyelid closed by `level` (0..1) over an open eye, with lashes."""
    ecx, ecy = P(side * 38, -2)
    r = 19 * S
    col = head_colour(SOCKET if socket is None else socket)
    reach = r + (5.0 if level >= 1 else 2.6) * S  # closed: covers the whole socket
    region = cov(np.hypot(G.xx - ecx, G.yy - ecy) - reach, 1.6 * S)
    edge = lid_edge(ecx, ecy, r, level)
    inside = cov(G.yy - edge, 1.0) * region
    # the lid bulges over the eyeball: a soft highlight on top, darker near the edge
    t = np.clip((G.yy - (ecy - r)) / np.maximum(edge - (ecy - r), 1), 0, 1)
    lidcol = col * (1.10 - 0.22 * t)[..., None]
    L.over(lidcol, inside)
    if level < 1:  # soft shadow of the lid on the eyeball
        L.over(C(10, 4, 2), cov(G.yy - edge - 3.5 * S, 2.5 * S) * (1 - cov(G.yy - edge, 1.0)) * region * 0.45)
        line = np.abs(G.yy - edge) - 1.3 * S
        L.over(C(22, 9, 5), cov(line, 0.9) * cov(np.abs(G.xx - ecx) - r * 1.02, 1.0))
        return
    if lash == "down":  # closed: lashes curving down
        ring = np.abs(np.hypot(G.xx - ecx, G.yy - (ecy - r * 0.55)) - r * 0.95) - 1.6 * S
        mask = (G.yy > ecy - r * 0.1) * cov(np.abs(G.xx - ecx) - r * 0.95, 1.5)
    else:  # happy: smiling eyes ^ ^
        ring = np.abs(np.hypot(G.xx - ecx, G.yy - (ecy + r * 0.75)) - r * 0.95) - 1.8 * S
        mask = (G.yy < ecy + r * 0.35) * cov(np.abs(G.xx - ecx) - r * 0.95, 1.5)
        # cheek pushed up under the smiling eye
        L.over(col * 1.12, cov(ell(ecx, ecy + r * 0.9, r * 0.9, r * 0.35), 2 * S) * region * 0.5)
    L.over(C(20, 8, 4), cov(ring, 0.9) * mask)


def front_lids(level):
    L = Layer()
    for side in (-1, 1):
        eyelid(L, side, level)
    return L


def front_eyes(kind, socket=None):
    L = Layer()
    for side in (-1, 1):
        ecx, ecy = P(side * 38, -2)
        if kind in ("closed", "happy"):
            eyelid(L, side, 1.0, socket, "down" if kind == "closed" else "up")
            continue
        r = (22 if kind == "big" else 18 if kind == "sad" else 19) * S
        d_eye = ell(ecx, ecy, r, r * 0.96)
        L.over(C(25, 10, 6), cov(d_eye - 2.2 * S, 1.0))
        dist = np.hypot(G.xx - ecx, G.yy - ecy) / r
        lt = 1.25 if kind == "big" else 1.0
        iris = C(70, 34, 18) * lt * np.clip(1 - dist[..., None], 0, 1) ** 0.8 + C(12, 5, 3) * dist[..., None]
        L.over(iris, cov(d_eye, 0.8))
        L.over(C(4, 2, 2), cov(ell(ecx, ecy + 1 * S, r * 0.55, r * 0.55), 1.5 * S) * 0.9)
        L.over(C(255, 255, 255), cov(ell(ecx - 6 * S, ecy - 6 * S, 5.5 * S, 4.5 * S, -0.4), 0.9))
        L.over(C(255, 255, 255), cov(ell(ecx + 6 * S, ecy + 7 * S, 2.2 * S, 2.2 * S), 0.9) * 0.85)
        if kind == "big":
            L.over(C(255, 255, 255), cov(ell(ecx + 8 * S, ecy - 9 * S, 2.6 * S, 2.6 * S), 0.9) * 0.9)
        arc = cov(np.abs(np.hypot(G.xx - ecx, G.yy - ecy) - r * 0.8) - 1.0 * S, 1.2 * S)
        arc *= np.clip((G.yy - ecy) / r, 0, 1)
        L.over(C(150, 90, 60), arc * cov(d_eye, 1) * 0.5)
        if kind == "sad":  # heavy upper lid sloping down outwards + worried brow
            lid = ell(ecx, ecy - r * 0.95, r * 1.3, r * 0.75, side * 0.35)
            L.over(shade(solid(CHESTNUT * 0.85), lid, 10), cov(lid, 0.9) * cov(d_eye - 3 * S, 0.9))
            brow = capsule(ecx - side * 14 * S, ecy - 27 * S, ecx + side * 10 * S, ecy - 21 * S, 3 * S)
            L.over(C(70, 30, 12), cov(brow, 1.0) * 0.85)
    return L


def front_mouth(kind):
    L = Layer()
    mx, my = P(0, 32)
    L.over(C(80, 55, 50), cov(rrect(mx, my + 3 * S, 1.6 * S, 10 * S, 0.8 * S), 0.9) * 0.8)
    line = C(70, 45, 40)
    if kind == "flat":
        L.over(line, cov(rrect(mx, my + 10 * S, 26 * S, 2.2 * S, 1.1 * S), 0.9) * 0.9)
        return L
    if kind == "open":  # barking / yawning
        d_m = smin(ell(mx, my + 20 * S, 17 * S, 14 * S), rrect(mx, my + 10 * S, 30 * S, 4 * S, 2 * S), 5 * S)
        L.over(shade(solid(C(60, 15, 20)), d_m, 10), cov(d_m, 0.8))
        d_t = ell(mx, my + 29 * S, 11 * S, 6 * S)
        L.over(shade(solid(C(232, 98, 110)), d_t, 6, spec=0.2), cov(d_t, 0.8) * cov(d_m, 0.8))
        L.over(C(250, 250, 245), cov(ell(mx - 11 * S, my + 12 * S, 2.5 * S, 3.5 * S), 0.8))
        L.over(C(250, 250, 245), cov(ell(mx + 11 * S, my + 12 * S, 2.5 * S, 3.5 * S), 0.8))
        return L
    for side in (-1, 1):
        cx0, cy0 = mx + side * 12 * S, my + 8 * S
        ring = np.abs(np.hypot(G.xx - cx0, G.yy - cy0) - 12 * S) - 1.1 * S
        mask = (G.yy > cy0) & ((G.xx - mx) * side > 0)
        L.over(line, cov(ring, 0.9) * mask * 0.9)
    if kind == "tongue":
        d_t = smin(ell(mx, my + 27 * S, 10 * S, 12 * S), rrect(mx, my + 17 * S, 18 * S, 6 * S, 3 * S), 4 * S)
        L.over(shade(solid(C(232, 98, 110)), d_t, 10, spec=0.2), cov(d_t, 0.8))
        L.over(C(170, 60, 75), cov(rrect(mx, my + 27 * S, 1.4 * S, 12 * S, 0.7 * S), 0.9) * 0.6)
    return L


# ---- accessories ---------------------------------------------------------------------------
RED = C(215, 40, 50)
GOLD = C(245, 190, 50)


def neck_band(L, width, col, d_extra=0):
    """U-shaped band hugging the neck under the chin."""
    cx, cy = P(0, 58)
    ring = np.abs(ell(cx, cy, 54 * S, 30 * S)) - width * S
    mask = cov(-(G.yy - cy), 2.0)  # lower half only
    L.over(shade(solid(col), ring, width * 2), cov(ring, 0.8) * mask)


def acc_neck(i):
    L = Layer()
    if i == 1:  # red collar + gold tag
        neck_band(L, 4.5, RED)
        d = ell(*P(0, 96), 8 * S, 8 * S)
        L.over(shade(solid(GOLD), d, 8, spec=0.4), cov(d, 0.8))
    elif i == 2:  # blue bow tie
        blue = C(50, 110, 230)
        for side in (-1, 1):
            d = ell(*P(side * 17, 90), 18 * S, 11 * S, side * 0.25)
            L.over(shade(solid(blue), d, 12, spec=0.1), cov(d, 0.8))
            L.over(C(30, 70, 160), cov(np.abs(ell(*P(side * 17, 90), 11 * S, 6 * S, side * 0.25)) - 0.8 * S, 0.8) * 0.6)
        d = ell(*P(0, 90), 7 * S, 8 * S)
        L.over(shade(solid(C(35, 80, 180)), d, 7), cov(d, 0.8))
    elif i == 3:  # green bandana
        green, dark = C(40, 160, 80), C(25, 110, 55)
        neck_band(L, 4.0, dark)
        x0, y0 = P(-50, 82)
        x1, y1 = P(50, 82)
        x2, y2 = P(0, 140)
        d = poly([(x0, y0), (x1, y1), (x2, y2)])
        sh = solid(green) * (1 - 0.25 * np.clip((G.yy - y0) / (y2 - y0), 0, 1))[..., None]
        L.over((sh, np.clip(np.abs(G.xx - OX) / (50 * S), 0, 1) ** 2 * 0.5), cov(d, 0.6))
        for (dx, dy) in ((-16, 94), (16, 94), (0, 112), (-6, 126)):
            dd = ell(*P(dx, dy), 3 * S, 3 * S)
            L.over(C(245, 245, 240), cov(dd, 0.8))
    elif i == 7:  # red knitted scarf with hanging end
        neck_band(L, 7.0, C(200, 40, 45))
        for k in range(-4, 5):  # knit ribs
            x, y = P(k * 11, 86 - abs(k) * 2.5)
            L.over(C(150, 25, 35), cov(rrect(x, y, 1.4 * S, 12 * S, 0.7 * S), 0.8) * 0.6)
        d = fur_edge(rrect(*P(34, 120), 22 * S, 66 * S, 6 * S), 0.6)
        L.over(shade(solid(C(205, 45, 50)), d, 12), cov(d, 0.8))
        for k in range(4):
            x, y = P(34, 100 + k * 13)
            L.over(C(150, 25, 35), cov(rrect(x, y, 22 * S, 1.6 * S, 0.8 * S), 0.8) * 0.6)
        for k in range(-2, 3):
            x, y = P(34 + k * 4.5, 158)
            L.over(C(205, 45, 50), cov(rrect(x, y, 2.2 * S, 10 * S, 1.1 * S), 0.8))
    elif i == 8:  # yellow raincoat
        yel = C(250, 205, 40)
        d = smin(ell(*P(0, 132), 78 * S, 70 * S), rrect(*P(0, 100), 110 * S, 40 * S, 18 * S), 20 * S)
        d = np.maximum(d, -(G.yy - P(0, 66)[1]))
        L.over(shade(solid(yel), d, 60, spec=0.15), cov(d, 0.8))
        L.over(C(200, 150, 20), cov(rrect(*P(0, 130), 2.5 * S, 120 * S, 1.2 * S), 0.8))
        for k in range(3):
            dd = ell(*P(-12, 100 + k * 26), 4 * S, 4 * S)
            L.over(shade(solid(C(190, 140, 20)), dd, 4), cov(dd, 0.8))
        neck_band(L, 5.0, C(235, 180, 30))
    return L


def acc_head(i):
    L = Layer()
    if i == 4:  # purple beanie with pompom
        pur, dark = C(130, 80, 220), C(95, 55, 170)
        d = np.maximum(ell(*P(0, -46), 76 * S, 52 * S), G.yy - P(0, -40)[1])
        stripes = np.sin((G.xx - OX) / (5 * S))
        col = solid(pur) * (1 + 0.08 * stripes)[..., None]
        L.over(shade(col, d, 40), cov(d, 0.8))
        d = rrect(*P(0, -40), 156 * S, 20 * S, 9 * S)
        rib = (np.sin((G.xx - OX) / (2.2 * S)) > 0)[..., None]
        L.over(shade(solid(dark) * (1 + 0.15 * rib), d, 10), cov(d, 0.8))
        d = fur_edge(ell(*P(0, -102), 14 * S, 14 * S), 1.5)
        L.over(shade(solid(C(255, 120, 150)), d, 14), cov(d, 0.8))
    elif i == 5:  # party hat
        pk, yl = C(255, 90, 160), C(255, 210, 60)
        tip = P(4, -160)
        bl, br = P(-34, -58), P(40, -62)
        d = poly([bl, br, tip])
        t = (G.yy - tip[1]) / (bl[1] - tip[1])
        band = (np.floor(t * 5) % 2 == 0)[..., None]
        col = np.where(band, pk, yl) * (1 - 0.25 * np.clip((G.xx - OX) / (40 * S), -1, 1))[..., None]
        L.over((col, np.clip(np.abs(G.xx - OX - 4 * S) / (36 * S), 0, 1) ** 2), cov(d, 0.6))
        d = fur_edge(ell(*tip, 11 * S, 11 * S), 1.5)
        L.over(shade(solid(C(250, 250, 250)), d, 10), cov(d, 0.8))
    elif i == 6:  # flower crown
        petals = [C(255, 120, 170), C(255, 220, 80), C(170, 130, 255), C(255, 255, 255)]
        for k in range(8):
            a = math.pi * (0.95 - 0.9 * k / 7)
            fx, fy = P(math.cos(a) * 74, -26 - math.sin(a) * 46)
            for j in range(2):
                la = a + (j - 0.5) * 1.2
                dl = ell(fx + math.cos(la) * 10 * S, fy - math.sin(la) * 6 * S, 7 * S, 3.5 * S, -la)
                L.over(shade(solid(C(60, 150, 70)), dl, 4), cov(dl, 0.8))
            for p in range(5):
                pa_ = p * 2 * math.pi / 5 + k
                dp = ell(fx + math.cos(pa_) * 6 * S, fy + math.sin(pa_) * 6 * S, 6 * S, 6 * S)
                L.over(shade(solid(petals[k % 4]), dp, 6), cov(dp, 0.8))
            dc = ell(fx, fy, 4 * S, 4 * S)
            L.over(shade(solid(GOLD), dc, 4, spec=0.3), cov(dc, 0.8))
    elif i == 8:  # sou'wester
        yel = C(250, 205, 40)
        d = ell(*P(0, -42), 104 * S, 24 * S)
        L.over(shade(solid(yel * 0.92), d, 16), cov(d, 0.8))
        d = np.maximum(ell(*P(0, -54), 64 * S, 44 * S), G.yy - P(0, -44)[1])
        L.over(shade(solid(yel), d, 40, spec=0.2), cov(d, 0.8))
        L.over(C(200, 150, 20), cov(np.abs(ell(*P(0, -46), 64 * S, 10 * S)) - 1.4 * S, 0.8) * (G.yy > P(0, -46)[1]))
    return L


def acc_glasses():
    L = Layer()
    for side in (-1, 1):
        d = rrect(*P(side * 38, -2), 50 * S, 36 * S, 12 * S)
        g = np.clip((G.yy - P(0, -20)[1]) / (36 * S), 0, 1)[..., None]
        L.over(C(20, 20, 30) * (1 - g) + C(60, 40, 90) * g, cov(d, 0.8))
        L.over(C(200, 200, 230), cov(capsule(*P(side * 38 - 14, -10), *P(side * 38 - 4, -16), 2.2 * S), 0.8) * 0.7)
    L.over(C(20, 20, 30), cov(rrect(*P(0, -8), 30 * S, 5 * S, 2.5 * S), 0.8))
    return L


def acc_crown():
    L = Layer()
    b = P(0, -58)[1]
    pts = [P(-40, -58), P(-40, -82), P(-22, -70), P(0, -100), P(22, -70), P(40, -82), P(40, -58)]
    d = poly(pts)
    col = solid(GOLD) * (1 + 0.2 * np.sin((G.xx - OX) / (6 * S)))[..., None]
    L.over((col, np.clip(np.abs(G.xx - OX) / (40 * S), 0, 1) ** 2), cov(d, 0.6))
    for (x, y, c) in ((0, -68, C(220, 30, 50)), (-40, -84, C(255, 255, 255)), (40, -84, C(255, 255, 255)),
                      (0, -102, C(80, 160, 255))):
        dd = ell(*P(x, y), 5 * S, 5 * S)
        L.over(shade(solid(c), dd, 5, spec=0.5), cov(dd, 0.8))
    return L


def event_hat(kind):
    """Hats of the seasonal events (Christmas, Halloween, Easter)."""
    L = Layer()
    if kind == "santa":
        red, dark = C(205, 30, 40), C(130, 15, 25)
        pts = [P(-66, -48), P(-46, -100), P(-6, -132), P(40, -134), P(78, -114), P(100, -84), P(102, -66),
               P(88, -70), P(70, -96), P(40, -104), P(64, -50)]
        d = poly(pts)
        t = np.clip((G.xx - OX) / (100 * S), -1, 1)
        fold = 0.5 + 0.5 * np.sin((G.xx - OX) / (14 * S) + (G.yy - OY) / (30 * S))
        col = solid(red) * (1 - 0.25 * np.clip(t, 0, 1) - 0.12 * fold)[..., None]
        col = col * (1 + 0.04 * G.fine)[..., None]
        col = col * (1 - np.clip(-(G.yy - P(0, -60)[1]) / (70 * S), 0, 1) * 0.0)[..., None]
        L.over((col + dark * 0, np.clip(np.abs(t), 0, 1) ** 2 * 0.6), cov(d, 0.6))
        d = fur_edge(rrect(*P(0, -46), 150 * S, 26 * S, 13 * S), 2.5)
        L.over(shade(WHITE * (1 + 0.06 * G.fur_v + 0.04 * G.fine)[..., None], d, 20), cov(d, 0.8))
        d = fur_edge(ell(*P(100, -64), 15 * S, 15 * S), 2.0)
        L.over(shade(WHITE * (1 + 0.06 * G.fine)[..., None], d, 14), cov(d, 0.8))
    elif kind == "witch":
        cloth, band = C(60, 36, 90), C(245, 130, 30)
        d = ell(*P(0, -36), 112 * S, 18 * S)
        L.over(shade(solid(cloth * 0.8), d, 14), cov(d, 0.8))
        pts = [P(-46, -42), P(-30, -88), P(-10, -128), P(14, -152), P(44, -160), P(30, -142),
               P(22, -120), P(30, -84), P(46, -42)]
        d = poly(pts)
        t = np.clip((G.xx - OX) / (46 * S), -1, 1)
        col = solid(cloth) * (1.1 - 0.35 * np.clip(t, 0, 1))[..., None] * (1 + 0.05 * G.fine)[..., None]
        L.over((col, np.abs(t) ** 2 * 0.7), cov(d, 0.6))
        dband = np.maximum(rrect(*P(0, -52), 100 * S, 13 * S, 2 * S), d)
        L.over(shade(solid(band), dband, 6), cov(dband, 0.8))
        buckle = np.abs(rrect(*P(0, -52), 14 * S, 12 * S, 2 * S)) - 1.4 * S
        L.over(C(250, 215, 80), cov(buckle, 0.8))
    elif kind == "bunny":
        pink, white = C(255, 150, 180), C(250, 246, 240)
        ring = np.abs(ell(*P(0, 4), 82 * S, 70 * S)) - 3.2 * S
        L.over(shade(solid(pink), ring, 6), cov(ring, 0.8) * (G.yy < P(0, -30)[1]))
        for side in (-1, 1):
            ex, ey = P(side * 34, -118)
            d = fur_edge(ell(ex, ey, 17 * S, 50 * S, side * 0.22), 0.8)
            L.over(shade(solid(white) * (1 + 0.03 * G.fur_v)[..., None], d, 20), cov(d, 0.8))
            d = ell(ex + side * 1 * S, ey + 4 * S, 8 * S, 36 * S, side * 0.22)
            L.over(pink * 0.95, cov(d, 3 * S) * 0.85)
    return L


# ----------------------------------------------------------------------------- side view (run)
RUN_POSES = [  # (body bob, front upper/lower deg, back upper/lower deg, ear swing, tail)
    (-6, (40, 65), (-50, -70), 0.55, -0.2),
    (4, (-25, -50), (30, 15), 0.15, 0.2),
    (0, (5, 0), (-20, -35), 0.35, 0.0),
    (-3, (-35, -60), (50, 70), 0.05, 0.3),
]


def leg(L, hx, hy, a_up, a_lo, col_up, col_lo, dark=1.0, length=34):
    a1, a2 = math.radians(a_up), math.radians(a_lo)
    kx, ky = hx + math.sin(a1) * length, hy + math.cos(a1) * length
    fx, fy = kx + math.sin(a2) * length, ky + math.cos(a2) * length
    d_u = capsule(hx, hy, kx, ky, 13, 9)
    d_l = capsule(kx, ky, fx, fy, 8, 7)
    L.over(shade(solid(col_up * dark) * (1 + 0.03 * G.fur_v)[..., None], fur_edge(d_u, 0.8), 14), cov(fur_edge(d_u, 0.8), 0.8))
    L.over(shade(solid(col_lo * dark), fur_edge(d_l, 0.8), 10), cov(fur_edge(d_l, 0.8), 0.8))
    d_p = ell(fx + 4, fy + 1, 11, 6.5, math.radians(-a_lo) * 0.3)
    L.over(shade(solid(WHITE * dark), d_p, 7), cov(d_p, 0.8))


def run_frame(f):
    global S
    L = Layer()
    bob, front, back, ear, tail = RUN_POSES[f]
    by = 98 + bob
    L.over(C(0, 0, 0), cov(ell(150, 186, 84, 5), 4) * 0.55)
    S_save, S = S, 1.0
    # far legs (darker)
    leg(L, 192, by + 12, front[0] - 14, front[1] - 18, WHITE, WHITE, 0.72)
    leg(L, 104, by + 8, back[0] + 14, back[1] + 14, CHESTNUT, WHITE, 0.72)
    # tail plume
    tx, ty = 70, by - 22 + tail * 20
    d_t = ell(tx, ty, 34, 13, -0.6 + tail) + 2.0 * G.fur_edge + 2.5 * G.wave
    tcol = CHESTNUT * (1 + 0.14 * G.locks)[..., None]
    L.over(shade(tcol, d_t, 20), cov(d_t, 0.8))
    # body
    d_b = fur_edge(smin(ell(146, by, 66, 38, 0.04), ell(198, by - 4, 36, 42), 20), 1.0)
    belly = np.clip((G.yy - (by + 6)) / 10 + 0.3 * G.blob, 0, 1)
    chest = np.clip((G.xx - 188) / 12 + 0.3 * G.blob, 0, 1) * np.clip((G.yy - (by - 20)) / 12, 0, 1)
    w = np.clip(belly + chest, 0, 1)[..., None]
    bcol = (CHESTNUT * (1 - w) + WHITE * w) * (1 + 0.04 * G.fur_v + 0.02 * G.fine)[..., None]
    L.over(shade(bcol, d_b, 50), cov(d_b, 0.8))
    # near legs
    leg(L, 188, by + 14, front[0], front[1], WHITE, WHITE)
    leg(L, 108, by + 10, back[0], back[1], CHESTNUT, WHITE)
    # head
    hx, hy = 236, by - 38
    d_h = fur_edge(smin(ell(hx, hy, 36, 32), ell(hx + 30, hy + 12, 24, 16, 0.1), 12), 0.8)
    blaze = cov(capsule(hx - 4, hy - 30, hx + 28, hy + 6, 6) + 1.2 * G.fur_edge, 2.5)
    muz = cov(ell(hx + 32, hy + 14, 22, 15, 0.1) + 1.2 * G.fur_edge, 3)
    wb = np.clip(blaze + muz, 0, 1)[..., None]
    hcol = (CHESTNUT * (1 - wb) + WHITE * wb) * (1 + 0.03 * G.fur_v)[..., None]
    L.over(shade(hcol, d_h, 34, spec=0.04), cov(d_h, 0.8))
    d_n = ell(hx + 52, hy + 8, 7.5, 6)
    L.over(shade(solid(C(28, 22, 22)), d_n, 6, spec=0.3), cov(d_n, 0.8))
    L.over(C(70, 45, 40), cov(capsule(hx + 34, hy + 25, hx + 50, hy + 22, 1.1), 0.8))
    d_t = ell(hx + 40, hy + 31, 6, 9, -0.2)
    L.over(shade(solid(C(232, 98, 110)), d_t, 6, spec=0.2), cov(d_t, 0.8))
    ex, ey = hx + 12, hy - 4
    L.over(C(25, 10, 6), cov(ell(ex, ey, 8, 7.5), 0.8))
    L.over(C(60, 30, 16), cov(ell(ex + 1, ey, 6, 5.5), 1.0))
    L.over(C(255, 255, 255), cov(ell(ex - 1, ey - 3, 2.4, 2.0), 0.8))
    # ear
    a = ear
    ecx, ecy = hx - 12 - math.sin(a) * 30, hy + 4 + math.cos(a) * 26
    d_e = ell(ecx, ecy, 17, 40, a) + 1.6 * G.fur_edge + 3 * G.wave
    ecol = CHESTNUT * (1 + 0.16 * G.locks + 0.05 * G.fur_v)[..., None]
    L.over(shade(ecol, d_e, 24, spec=0.05), cov(d_e, 0.8))
    S = S_save
    return L


def sleep_pose():
    global S, OX, OY, AMB
    L = Layer()
    L.over(C(0, 0, 0), cov(ell(150, 138, 110, 5), 4) * 0.5)
    # tail curled in front
    d_t = ell(84, 124, 40, 12, 0.15) + 1.8 * G.fur_edge + 2.0 * G.wave
    L.over(shade(CHESTNUT * (1 + 0.14 * G.locks)[..., None], d_t, 18), cov(d_t, 0.8))
    # body
    d_b = fur_edge(smin(ell(140, 98, 82, 38), ell(88, 88, 46, 44), 24), 1.2)
    belly = np.clip((G.yy - 112) / 10 + 0.3 * G.blob, 0, 1)[..., None]
    bcol = (CHESTNUT * (1 - belly) + WHITE * belly) * (1 + 0.04 * G.fur_v + 0.02 * G.fine)[..., None]
    L.over(shade(bcol, d_b, 50), cov(d_b, 0.8))
    d_t2 = ell(80, 130, 38, 9, 0.12) + 1.8 * G.fur_edge
    L.over(shade(CHESTNUT * (1 + 0.14 * G.locks)[..., None], d_t2, 14), cov(d_t2, 0.8))
    # front paws stretched forward
    for k, yy_ in enumerate((122, 132)):
        d_l = fur_edge(capsule(176, yy_ - 4, 246, yy_, 10, 9), 0.8)
        L.over(shade(solid(WHITE * (0.85 if k == 0 else 1.0)), d_l, 10), cov(d_l, 0.8))
    # head resting on the paws: the front-view head, small, eyes closed
    S_save, OX_save, OY_save = S, OX, OY
    S, OX, OY = 0.48, 222.0, 90.0
    for side in (-1, 1):
        d, ex, ey = ear_sdf(side)
        d = d + 0 * ex
        ear = CHESTNUT * (1 + 0.16 * G.locks + 0.05 * G.fur_v)[..., None]
        L.over(shade(ear, np.maximum(d, G.yy - 138), 30), cov(np.maximum(d, G.yy - 138), 0.8))
    amb_save, AMB = AMB, 0.70  # softer shadows: the face must read well at night
    h = front_head(socket=0.12, muzzle=1.0)
    L.over((h.rgb / np.maximum(h.a, 1e-4)[..., None], h.rim * 0.5), h.a)
    # a touch of warm light on the muzzle and the blaze
    L.over(C(255, 246, 232), cov(ell(*P(0, 40), 34 * S, 22 * S), 8 * S) * 0.35)
    e = front_eyes("closed", socket=0.12)
    L.over((e.rgb / np.maximum(e.a, 1e-4)[..., None], e.rim), e.a)
    mo = front_mouth("flat")
    L.over((mo.rgb / np.maximum(mo.a, 1e-4)[..., None], mo.rim), mo.a)
    AMB = amb_save
    S, OX, OY = S_save, OX_save, OY_save
    return L


# ----------------------------------------------------------------------------- main
def main():
    global G
    entries = []  # (name, ox, oy, w, h, bytes)
    previews = {}

    def add(name, layer):
        r = layer.export()
        if r is None:
            return
        ox, oy, w, h, data, prev = r
        entries.append((name, ox, oy, w, h, data))
        previews[name] = (ox, oy, prev)
        print(f"  {name:14s} {w:3d}x{h:3d} at ({ox:4d},{oy:4d})  {len(data) // 1024} KB", flush=True)

    print("sit layers")
    G = Grid(256, 256, seed=1)
    for t in (-1, 0, 1):
        add(f"sit_tail{t + 1}", front_tail(t))
    add("sit_body", front_body(False))
    add("sit_bodypaw", front_body(True))
    add("sit_earL", front_ear(-1))
    add("sit_earR", front_ear(1))
    add("sit_paw", front_paw())
    add("sit_head", front_head())
    for k in ("open", "happy", "closed", "big", "sad"):
        add("eye_" + k, front_eyes(k))
    add("lid1", front_lids(0.36))
    add("lid2", front_lids(0.70))
    for k in ("smile", "tongue", "open", "flat"):
        add("mouth_" + k, front_mouth(k))
    for i in (1, 2, 3, 7, 8):
        add(f"acc{i}n", acc_neck(i))
    for i in (4, 5, 6, 8):
        add(f"acc{i}h", acc_head(i))
    add("acc4e", acc_glasses())
    add("crown", acc_crown())
    for k in ("santa", "witch", "bunny"):
        add("hat_" + k, event_hat(k))
    for side in (-1, 1):
        print("  ear pivot", side, tuple(round(v, 1) for v in ear_pivot(side)))

    print("run frames")
    G = Grid(288, 192, seed=21)
    for f in range(4):
        add(f"run{f}", run_frame(f))

    print("sleep")
    G = Grid(288, 144, seed=31)
    add("sleep", sleep_pose())

    # ---- pack
    os.makedirs(os.path.dirname(OUT_PACK), exist_ok=True)
    head = struct.pack("<4sHH", b"AVP3", len(entries), 0)
    table_size = len(entries) * 32
    off = len(head) + table_size
    table = b""
    blobs = b""
    for name, ox, oy, w, h, data in entries:
        table += struct.pack("<20shhHHI", name.encode(), ox, oy, w, h, off + len(blobs))
        blobs += data
    with open(OUT_PACK, "wb") as fp:
        fp.write(head + table + blobs)
    print(f"wrote {OUT_PACK}: {len(entries)} layers, {(len(head) + len(table) + len(blobs)) / 1024:.0f} KB")
    import pack_z   # v3.8: the firmware embeds the pack zlib-compressed
    pack_z.main()

    if "--preview" in sys.argv:
        os.makedirs(OUT_DIR, exist_ok=True)
        for name, (ox, oy, prev) in previews.items():
            Image.fromarray(prev, "RGBA").save(os.path.join(OUT_DIR, "layer_" + name + ".png"))


if __name__ == "__main__":
    main()
