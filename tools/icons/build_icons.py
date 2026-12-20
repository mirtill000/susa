#!/usr/bin/env python3
"""Anti-aliased glossy icons (v3.7) and large illustrations (v3.8, props.py).

    python3 tools/icons/build_icons.py

Draws every icon 4x larger with PIL, scales it down with premultiplied alpha,
packs them into assets/icons.png (RGBA) and writes src/ui_icons_data.h with
the rectangle of each icon. The firmware decodes the PNG once into PSRAM and
alpha-blends the icons on the canvas (ui_icons.cpp).
"""
import math
import os

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SS = 4  # supersampling


# ---------------------------------------------------------------- helpers
class Icon:
    def __init__(self, w, h=None):
        self.w, self.h = w, h or w
        self.im = Image.new("RGBA", (self.w * SS, self.h * SS), (0, 0, 0, 0))

    def S(self, v):
        return v * SS

    def mask(self):
        return Image.new("L", self.im.size, 0)

    def paint(self, mask, top, bottom=None, alpha=255):
        """Fills `mask` with a vertical gradient top -> bottom."""
        bottom = bottom or top
        w, h = self.im.size
        bbox = mask.getbbox()
        if not bbox:
            return
        y0, y1 = bbox[1], bbox[3]
        grad = Image.new("RGBA", (w, h))
        px = []
        for y in range(h):
            t = min(1, max(0, (y - y0) / max(1, y1 - y0)))
            c = tuple(int(round(top[i] + (bottom[i] - top[i]) * t)) for i in range(3)) + (255,)
            px.extend([c] * w)
        grad.putdata(px)
        if alpha < 255:
            mask = mask.point(lambda v: v * alpha // 255)
        self.im = _over(self.im, grad, mask)

    def done(self):
        small = self.im.convert("RGBa").resize((self.w, self.h), Image.LANCZOS)
        return small.convert("RGBA")


def _over(dst, src, mask):
    """src over dst through mask (straight alpha images)."""
    s = src.copy()
    s.putalpha(mask)
    return Image.alpha_composite(dst, s)


def outline(mask, width):
    """Ring of `width` px (supersampled units) inside the shape."""
    k = width * 2 + 1
    inner = mask.filter(ImageFilter.MinFilter(k if k % 2 else k + 1))
    return ImageChops.subtract(mask, inner)


def poly(ic, pts, scale=1.0, ox=0, oy=0):
    m = ic.mask()
    ImageDraw.Draw(m).polygon([(ic.S(ox + x * scale), ic.S(oy + y * scale)) for x, y in pts], fill=255)
    return m


def ellipse(ic, x0, y0, x1, y1):
    m = ic.mask()
    ImageDraw.Draw(m).ellipse([ic.S(x0), ic.S(y0), ic.S(x1), ic.S(y1)], fill=255)
    return m


def rrect(ic, x0, y0, x1, y1, r):
    m = ic.mask()
    ImageDraw.Draw(m).rounded_rectangle([ic.S(x0), ic.S(y0), ic.S(x1), ic.S(y1)], radius=ic.S(r), fill=255)
    return m


def line(ic, pts, width, m=None):
    m = m or ic.mask()
    d = ImageDraw.Draw(m)
    P = [(ic.S(x), ic.S(y)) for x, y in pts]
    d.line(P, fill=255, width=int(ic.S(width)), joint="curve")
    r = ic.S(width) / 2
    for x, y in (P[0], P[-1]):
        d.ellipse([x - r, y - r, x + r, y + r], fill=255)
    return m


def arc(ic, box, a0, a1, width, m=None):
    m = m or ic.mask()
    d = ImageDraw.Draw(m)
    B = [ic.S(v) for v in box]
    d.arc(B, a0, a1, fill=255, width=int(ic.S(width)))
    cx, cy = (B[0] + B[2]) / 2, (B[1] + B[3]) / 2
    rx, ry = (B[2] - B[0]) / 2 - ic.S(width) / 2, (B[3] - B[1]) / 2 - ic.S(width) / 2
    r = ic.S(width) / 2
    for a in (a0, a1):
        x, y = cx + rx * math.cos(math.radians(a)), cy + ry * math.sin(math.radians(a))
        d.ellipse([x - r, y - r, x + r, y + r], fill=255)
    return m


def union(*ms):
    out = ms[0]
    for m in ms[1:]:
        out = ImageChops.lighter(out, m)
    return out


def minus(a, b):
    return ImageChops.subtract(a, b)


def heart_pts(cx, cy, s):
    pts = []
    for i in range(120):
        t = i / 120 * 2 * math.pi
        x = 16 * math.sin(t) ** 3
        y = 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)
        pts.append((cx + x * s / 34, cy - y * s / 34 - s * 0.04))
    return pts


def drop_pts(cx, cy, w, h):
    r = w / 2
    ccy = cy + h / 2 - r
    pts = [(cx, cy - h / 2)]
    for i in range(0, 61):
        a = math.radians(-35) + (math.radians(215) - math.radians(-35)) * i / 60
        pts.append((cx + r * math.cos(a), ccy + r * math.sin(a)))
    return pts


def gloss(ic, m, strength=90):
    """Soft white highlight on the upper part of a shape."""
    w, h = ic.im.size
    bbox = m.getbbox()
    if not bbox:
        return
    hl = Image.new("L", (w, h), 0)
    x0, y0, x1, y1 = bbox
    ImageDraw.Draw(hl).ellipse([x0 + (x1 - x0) * 0.18, y0 + (y1 - y0) * 0.06, x0 + (x1 - x0) * 0.62,
                                y0 + (y1 - y0) * 0.42], fill=strength)
    hl = hl.filter(ImageFilter.GaussianBlur(SS * 1.5))
    hl = ImageChops.multiply(hl, m)
    ic.paint(hl, (255, 255, 255))


# ---------------------------------------------------------------- icons
def smile(s=34):
    ic = Icon(s)
    m = ellipse(ic, 1, 1, s - 1, s - 1)
    ic.paint(m, (255, 230, 90), (244, 168, 24))
    gloss(ic, m, 70)
    ic.paint(ellipse(ic, s * .32, s * .30, s * .42, s * .46), (70, 40, 8))
    ic.paint(ellipse(ic, s * .58, s * .30, s * .68, s * .46), (70, 40, 8))
    ic.paint(arc(ic, (s * .24, s * .22, s * .76, s * .76), 25, 155, 2.4), (70, 40, 8))
    return ic


def bowl(w=38, h=30):
    ic = Icon(w, h)
    body = poly(ic, [(2, 11), (w - 2, 11), (w - 6, h - 2), (6, h - 2)])
    body = union(body, ellipse(ic, 2, h - 8, w - 2, h - 1), ellipse(ic, 1, 6, w - 1, 16))
    ic.paint(body, (255, 214, 70), (230, 150, 20))
    inner = ellipse(ic, 5, 8, w - 5, 14)
    ic.paint(inner, (110, 60, 16), (80, 40, 10))
    for i, (x, y) in enumerate([(10, 9), (15, 7.5), (20, 9), (25, 7.5), (29, 9.5), (13, 11), (22, 11), (18, 6.5)]):
        ic.paint(ellipse(ic, x - 2.4, y - 2, x + 2.4, y + 2), (150, 84, 30), (100, 52, 16))
    # paw print on the front
    cx, cy = w / 2, h - 9
    pawm = union(ellipse(ic, cx - 3.2, cy - 1, cx + 3.2, cy + 4),
                 *[ellipse(ic, cx + dx - 1.4, cy + dy - 1.6, cx + dx + 1.4, cy + dy + 1.6)
                   for dx, dy in ((-4.4, -2.6), (-1.6, -4.6), (1.6, -4.6), (4.4, -2.6))])
    ic.paint(pawm, (150, 90, 14))
    gloss(ic, body, 50)
    return ic


def bolt(s=30):
    ic = Icon(s)
    pts = [(0.62, 0.02), (0.18, 0.56), (0.46, 0.56), (0.34, 0.98), (0.82, 0.40), (0.54, 0.40), (0.70, 0.02)]
    m = poly(ic, [(x * s, y * s) for x, y in pts])
    ic.paint(m, (255, 228, 80), (245, 160, 20))
    gloss(ic, m, 60)
    return ic


def drop(s=30, w=None, h=None):
    ic = Icon(s)
    w = w or s * 0.66
    h = h or s * 0.94
    m = poly(ic, drop_pts(s / 2, s / 2, w, h))
    ic.paint(m, (130, 205, 255), (40, 120, 230))
    hl = arc(ic, (s / 2 - w * 0.32, s / 2 + h * 0.02, s / 2 + w * 0.22, s / 2 + h * 0.40), 110, 170, max(1.6, s / 18))
    ic.paint(hl, (255, 255, 255), alpha=230)
    return ic


def heart(s=34, top=(255, 140, 192), bottom=(238, 64, 136)):
    ic = Icon(s)
    m = poly(ic, heart_pts(s / 2, s / 2, s * 0.98))
    ic.paint(m, top, bottom)
    gloss(ic, m, 110)
    return ic


def heart_outlines(w=40, h=40):
    ic = Icon(w, h)
    big = poly(ic, heart_pts(15, 17, 26))
    sml = poly(ic, heart_pts(31, 31, 16))
    for m, wd in ((big, 2.2), (sml, 1.8)):
        ic.paint(outline(m, int(SS * wd)), (250, 150, 190))
    return ic


def paw(s=30, col=(250, 140, 192), col2=(236, 96, 160)):
    ic = Icon(s)
    k = s / 30
    m = union(ellipse(ic, 8 * k, 13 * k, 22 * k, 26 * k),
              ellipse(ic, 2.5 * k, 9 * k, 8.5 * k, 16 * k), ellipse(ic, 8.5 * k, 3 * k, 14 * k, 11 * k),
              ellipse(ic, 16 * k, 3 * k, 21.5 * k, 11 * k), ellipse(ic, 21.5 * k, 9 * k, 27.5 * k, 16 * k))
    ic.paint(m, col, col2)
    gloss(ic, m, 70)
    return ic


def coin(s=30):
    ic = Icon(s)
    m = ellipse(ic, 1, 1, s - 1, s - 1)
    ic.paint(m, (255, 220, 96), (226, 150, 26))
    ic.paint(outline(m, int(SS * 1.4)), (200, 120, 10))
    inner = ellipse(ic, s * .2, s * .2, s * .8, s * .8)
    ic.paint(inner, (250, 196, 60), (238, 170, 36))
    k = s / 30
    cx, cy = s / 2, s / 2 + 1.5 * k
    pm = union(ellipse(ic, cx - 4 * k, cy - 1.5 * k, cx + 4 * k, cy + 4.5 * k),
               *[ellipse(ic, cx + dx * k - 1.6 * k, cy + dy * k - 1.9 * k, cx + dx * k + 1.6 * k, cy + dy * k + 1.9 * k)
                 for dx, dy in ((-5.2, -3.4), (-2, -6), (2, -6), (5.2, -3.4))])
    ic.paint(pm, (196, 110, 10))
    gloss(ic, m, 60)
    return ic


def flame(s=28):
    ic = Icon(s)
    outer = union(poly(ic, drop_pts(s / 2, s * 0.50, s * 0.66, s * 0.94)),
                  poly(ic, drop_pts(s * 0.70, s * 0.42, s * 0.26, s * 0.56)))
    ic.paint(outer, (255, 150, 40), (236, 60, 24))
    inner = poly(ic, drop_pts(s / 2, s * 0.64, s * 0.36, s * 0.58))
    ic.paint(inner, (255, 236, 120), (255, 190, 40))
    return ic


def calendar(s=36, col=(246, 132, 172), col2=(236, 100, 150), dots=None, stroke=2.6):
    ic = Icon(s)
    k = s / 36
    body = rrect(ic, 3 * k, 6 * k, 33 * k, 33 * k, 6 * k)
    ic.paint(outline(body, int(SS * stroke * k)), col, col2)
    band = rrect(ic, 3 * k, 6 * k, 33 * k, 14 * k, 5 * k)
    ic.paint(union(band, rrect(ic, 3 * k, 10 * k, 33 * k, 14 * k, 0)), col, col)
    for x in (11, 25):
        ic.paint(rrect(ic, (x - 1.6) * k, 2 * k, (x + 1.6) * k, 10 * k, 1.6 * k), col)
    for r in range(2):
        for c in range(3):
            x, y = 10 * k + c * 8 * k, 19 * k + r * 7 * k
            ic.paint(rrect(ic, x - 2.2 * k, y - 2 * k, x + 2.2 * k, y + 2 * k, 1 * k), dots or col)
    return ic


def note(s=30):
    ic = Icon(s)
    k = s / 30
    body = rrect(ic, 4 * k, 3 * k, 26 * k, 27 * k, 3.5 * k)
    ic.paint(body, (255, 224, 96), (248, 186, 40))
    for i in range(3):
        y = (10 + i * 5) * k
        ic.paint(line(ic, [(8 * k, y), ((20 - (i == 2) * 6) * k, y)], 2 * k), (150, 96, 20))
    pen = line(ic, [(25 * k, 9 * k), (16 * k, 22 * k)], 3.2 * k)
    ic.paint(pen, (70, 56, 40))
    return ic


def cart(s=30, col=(222, 222, 232)):
    ic = Icon(s)
    k = s / 30
    m = line(ic, [(2 * k, 6 * k), (6 * k, 6 * k), (9.5 * k, 19 * k), (24 * k, 19 * k), (27 * k, 10 * k), (7.5 * k, 10 * k)], 2.2 * k)
    m = line(ic, [(8.5 * k, 14.5 * k), (25.5 * k, 14.5 * k)], 1.6 * k, m)
    for x in (13, 18.5):
        m = line(ic, [(x * k, 10.5 * k), (x * k, 18.5 * k)], 1.6 * k, m)
    for x in (11.5, 22):
        ring = ellipse(ic, (x - 2.6) * k, 21.5 * k, (x + 2.6) * k, 26.7 * k)
        m = union(m, outline(ring, int(SS * 1.8 * k)))
    ic.paint(m, col)
    return ic


def check(s=30, col=(255, 255, 255), width=3.6):
    ic = Icon(s)
    k = s / 30
    m = line(ic, [(5 * k, 15 * k), (12 * k, 22 * k), (25 * k, 8 * k)], width * k)
    ic.paint(m, col)
    return ic


def bell(s=30, col=(198, 156, 255)):
    ic = Icon(s)
    k = s / 30
    body = union(poly(ic, [(7 * k, 21 * k), (8.5 * k, 12 * k), (21.5 * k, 12 * k), (23 * k, 21 * k)]),
                 ellipse(ic, 8.5 * k, 4.5 * k, 21.5 * k, 19 * k), rrect(ic, 4 * k, 20 * k, 26 * k, 23.5 * k, 1.7 * k))
    m = outline(body, int(SS * 2.2 * k))
    m = union(m, ellipse(ic, 12.5 * k, 23.5 * k, 17.5 * k, 28 * k), rrect(ic, 13.6 * k, 1.5 * k, 16.4 * k, 6 * k, 1.4 * k))
    ic.paint(m, col)
    return ic


def wrench(s=36, col=(232, 232, 238)):
    ic = Icon(s)
    k = s / 36
    m = line(ic, [(9 * k, 27 * k), (21 * k, 15 * k)], 6.2 * k)
    head = ellipse(ic, 18 * k, 4 * k, 33 * k, 19 * k)
    jaw = poly(ic, [(24 * k, 0), (36 * k, 0), (36 * k, 10 * k), (29 * k, 13 * k), (24 * k, 8 * k)])
    m = minus(union(m, head), jaw)
    hole = ellipse(ic, 6.4 * k, 24.4 * k, 10 * k, 28 * k)
    ic.paint(m, col, (196, 196, 206))
    ic.paint(hole, (40, 40, 46))
    return ic


def stopwatch(s=36, col=(246, 140, 176), stroke=2.8):
    ic = Icon(s)
    k = s / 36
    ring = ellipse(ic, 4 * k, 7 * k, 32 * k, 35 * k)
    m = outline(ring, int(SS * stroke * k))
    m = union(m, rrect(ic, 14 * k, 1 * k, 22 * k, 4.4 * k, 1.5 * k), rrect(ic, 16.6 * k, 3 * k, 19.4 * k, 8 * k, 0.5 * k))
    m = line(ic, [(28 * k, 8 * k), (31 * k, 11 * k)], 2.6 * k, m)
    m = line(ic, [(18 * k, 21 * k), (18 * k, 13.5 * k)], 2.6 * k, m)
    m = line(ic, [(18 * k, 21 * k), (13.5 * k, 25 * k)], 2.6 * k, m)
    ic.paint(m, col)
    return ic


def chef(s=64, col=(252, 176, 52)):
    ic = Icon(s)
    k = s / 64
    top = union(ellipse(ic, 6 * k, 14 * k, 28 * k, 36 * k), ellipse(ic, 19 * k, 4 * k, 45 * k, 30 * k),
                ellipse(ic, 36 * k, 14 * k, 58 * k, 36 * k), rrect(ic, 13 * k, 24 * k, 51 * k, 42 * k, 2 * k))
    band = rrect(ic, 13 * k, 40 * k, 51 * k, 58 * k, 4 * k)
    m = union(outline(top, int(SS * 3.4 * k)), outline(band, int(SS * 3.4 * k)))
    for x in (24, 32, 40):
        m = line(ic, [(x * k, 46 * k), (x * k, 52 * k)], 3.2 * k, m)
    ic.paint(m, col, (240, 140, 30))
    return ic


def dice(s=60):
    ic = Icon(s)
    k = s / 60
    A, B, C, D = (30, 4), (56, 16), (30, 28), (4, 16)
    E, F, G = (56, 44), (30, 58), (4, 44)
    sc = lambda pts: [(x * k, y * k) for x, y in pts]
    top = poly(ic, sc([A, B, C, D]))
    left = poly(ic, sc([D, C, F, G]))
    right = poly(ic, sc([C, B, E, F]))
    ic.paint(top, (255, 190, 214), (255, 160, 196))
    ic.paint(left, (250, 128, 172), (232, 96, 148))
    ic.paint(right, (236, 104, 152), (214, 74, 128))
    dot = (128, 30, 66)
    def pip(x, y, rx=3.0, ry=2.2):
        ic.paint(ellipse(ic, (x - rx) * k, (y - ry) * k, (x + rx) * k, (y + ry) * k), dot)
    pip(30, 16)
    for x, y in ((12, 28), (17, 36), (22, 44), (12, 40)):
        pip(x + 1, y - 2, 2.4, 3.0)
    for x, y in ((38, 30), (44, 36), (50, 30), (38, 46), (44, 40), (50, 42)):
        pip(x, y, 2.4, 3.0)
    gloss(ic, top, 60)
    return ic


def tomato(s=40, body=((255, 110, 140), (232, 56, 100)), leaf=((110, 220, 110), (60, 170, 70)), rim=None):
    ic = Icon(s)
    k = s / 40
    m = union(ellipse(ic, 2 * k, 8 * k, 26 * k, 38 * k), ellipse(ic, 14 * k, 8 * k, 38 * k, 38 * k))
    ic.paint(m, *body)
    if rim:
        ic.paint(outline(m, int(SS * 2 * k)), rim)
    gloss(ic, m, 90 if not rim else 30)
    star = []
    for i in range(10):
        a = -math.pi / 2 + i * math.pi / 5
        r = (11 if i % 2 == 0 else 4.5) * k
        star.append((20 * k + r * math.cos(a), 10 * k + r * math.sin(a) * 0.7))
    ic.paint(poly(ic, star), *leaf)
    ic.paint(line(ic, [(20 * k, 9 * k), (21 * k, 3 * k)], 2.4 * k), leaf[1])
    return ic


def laptop(w=48, h=34, col=(184, 144, 250)):
    ic = Icon(w, h)
    k = w / 48
    scr = rrect(ic, 7 * k, 2 * k, 41 * k, 26 * k, 3 * k)
    m = outline(scr, int(SS * 2.6 * k))
    m = union(m, rrect(ic, 1 * k, 27.5 * k, 47 * k, 32 * k, 2 * k))
    ic.paint(m, col)
    return ic


def pause(s=28, col=(248, 180, 210)):
    ic = Icon(s)
    k = s / 28
    m = union(rrect(ic, 7 * k, 5 * k, 12 * k, 23 * k, 2.5 * k), rrect(ic, 16 * k, 5 * k, 21 * k, 23 * k, 2.5 * k))
    ic.paint(m, col)
    return ic


def stop(s=26, col=(248, 184, 212)):
    ic = Icon(s)
    ic.paint(rrect(ic, 3, 3, s - 3, s - 3, 4), col, (240, 160, 196))
    return ic


def play(s=40, col=(255, 255, 255)):
    ic = Icon(s)
    k = s / 40
    m = poly(ic, [(11 * k, 6 * k), (34 * k, 20 * k), (11 * k, 34 * k)])
    m = m.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(1))
    ic.paint(m.point(lambda v: 255 if v > 100 else v * 2), col)
    return ic


def brain(s=40, col=(250, 140, 186), col2=(236, 100, 156)):
    ic = Icon(s)
    k = s / 40
    lobes = union(ellipse(ic, 2 * k, 8 * k, 20 * k, 26 * k), ellipse(ic, 6 * k, 3 * k, 21 * k, 18 * k),
                  ellipse(ic, 4 * k, 18 * k, 20.5 * k, 36 * k), ellipse(ic, 20 * k, 8 * k, 38 * k, 26 * k),
                  ellipse(ic, 19.5 * k, 3 * k, 34 * k, 18 * k), ellipse(ic, 19.5 * k, 18 * k, 36 * k, 36 * k))
    ic.paint(lobes, col, col2)
    folds = ic.mask()
    dark = (190, 60, 110)
    folds = line(ic, [(20 * k, 4 * k), (20 * k, 35 * k)], 1.8 * k, folds)
    for pts in ([(7, 14), (11, 16), (10, 21)], [(13, 26), (16, 23), (15, 19)], [(6, 26), (9, 29)],
                [(33, 14), (29, 16), (30, 21)], [(27, 26), (24, 23), (25, 19)], [(34, 26), (31, 29)],
                [(12, 8), (14, 11)], [(28, 8), (26, 11)], [(10, 32), (14, 31)], [(30, 32), (26, 31)]):
        folds = line(ic, [(x * k, y * k) for x, y in pts], 1.7 * k, folds)
    ic.paint(ImageChops.multiply(folds, lobes), dark)
    gloss(ic, lobes, 50)
    return ic


def star(s=26, col=(255, 214, 70), col2=(246, 168, 24)):
    ic = Icon(s)
    pts = []
    for i in range(10):
        a = -math.pi / 2 + i * math.pi / 5
        r = s * (0.49 if i % 2 == 0 else 0.21)
        pts.append((s / 2 + r * math.cos(a), s * 0.54 + r * math.sin(a)))
    m = poly(ic, pts).filter(ImageFilter.MaxFilter(3))
    ic.paint(m, col, col2)
    gloss(ic, m, 60)
    return ic


def done_disc(s=32):
    ic = Icon(s)
    m = ellipse(ic, 1, 1, s - 1, s - 1)
    ic.paint(m, (110, 232, 136), (52, 186, 94))
    k = s / 32
    ic.paint(line(ic, [(9 * k, 16.5 * k), (14 * k, 21.5 * k), (23.5 * k, 11 * k)], 3.4 * k), (16, 52, 26))
    return ic


def ring(s=30, col=(232, 230, 238)):
    ic = Icon(s)
    m = ellipse(ic, 1.5, 1.5, s - 1.5, s - 1.5)
    ic.paint(outline(m, int(SS * 2.4)), col)
    return ic


ICONS = [
    ("Smile", smile()), ("Bowl", bowl()), ("Bolt", bolt()), ("Drop", drop()), ("Heart", heart()),
    ("Coin", coin()), ("Flame", flame()), ("Paw", paw()), ("PawBig", paw(34)),
    ("CalendarPink", calendar()), ("TabNote", note()), ("TabCart", cart()), ("TabCheck", check()),
    ("TabBell", bell()), ("TabCalendar", calendar(30, (178, 134, 248), (160, 112, 236), None, 2.4)),
    ("Done", done_disc()), ("Ring", ring()),
    ("Wrench", wrench()), ("StopwatchPink", stopwatch()),
    ("ToolStopwatch", stopwatch(62, (206, 146, 255), 3.0)), ("ToolChef", chef()),
    ("ToolDrop", drop(58)), ("ToolDice", dice()),
    ("Play", play()), ("PauseWhite", pause(34, (255, 255, 255))),
    ("Tomato", tomato()), ("TomatoSmall", tomato(30)),
    ("TomatoOff", tomato(30, ((66, 64, 70), (44, 42, 48)), ((100, 100, 106), (84, 84, 90)), (122, 120, 128))),
    ("Laptop", laptop()), ("PausePink", pause()), ("StopPink", stop()),
    ("Brain", brain()), ("HeartSmall", heart(24)), ("HeartsOutline", heart_outlines()),
    ("Star", star()),
]


def main():
    import props
    imgs = [(n, ic.done()) for n, ic in ICONS] + [(n, ic.done()) for n, ic in props.PROPS]
    order = sorted(range(len(imgs)), key=lambda i: -imgs[i][1].size[1])
    W = 512
    x = y = rowh = 0
    rects = []
    for n, im in [imgs[i] for i in order]:
        w, h = im.size
        if x + w > W:
            x, y, rowh = 0, y + rowh + 1, 0
        rects.append((n, x, y, w, h))
        x += w + 1
        rowh = max(rowh, h)
    H = y + rowh
    atlas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    for (n, im), (_, rx, ry, w, h) in zip([imgs[i] for i in order], rects):
        atlas.paste(im, (rx, ry))
    # Back to declaration order for the enum (ids stay stable).
    pos = {n: (n, rx, ry, w, h) for n, rx, ry, w, h in rects}
    rects = [pos[n] for n, _ in imgs]
    # 256-colour palette with alpha: a quarter of the size, no visible loss.
    try:  # pip install imagequant (libimagequant: smooth gradients)
        import imagequant
        q = imagequant.quantize_pil_image(atlas, dithering_level=1.0, max_colors=256)
    except ImportError:
        q = atlas.quantize(256, method=Image.FASTOCTREE, dither=Image.FLOYDSTEINBERG)
    q.save(os.path.join(ROOT, "assets", "icons.png"), optimize=True)
    with open(os.path.join(ROOT, "src", "ui_icons_data.h"), "w") as f:
        f.write("// Generated by tools/icons/build_icons.py - do not edit.\n#pragma once\n\n#include <stdint.h>\n\n")
        f.write("namespace ic {\n\nenum class Id : uint8_t {\n")
        for n, *_ in rects:
            f.write("  %s,\n" % n)
        f.write("  Count\n};\n\nstruct Rect {\n  uint16_t x, y, w, h;\n};\n\n")
        f.write("constexpr int kAtlasW = %d, kAtlasH = %d;\n\n" % (W, H))
        f.write("constexpr Rect kRects[] = {\n")
        for n, rx, ry, w, h in rects:
            f.write("    {%d, %d, %d, %d},  // %s\n" % (rx, ry, w, h, n))
        f.write("};\n\n}  // namespace ic\n")
    print("atlas %dx%d, %d icons, %d bytes" % (W, H, len(rects), os.path.getsize(os.path.join(ROOT, "assets", "icons.png"))))
    big = atlas.resize((W * 3, H * 3), Image.NEAREST)
    bg = Image.new("RGBA", big.size, (20, 20, 24, 255))
    Image.alpha_composite(bg, big).save("/tmp/claude-0/s/176053562120/scratchpad/atlas_view.png")


if __name__ == "__main__":
    main()
