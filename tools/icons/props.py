"""Large illustrations for the v3.8 screens (mockup "Tutte le schermate v3.3").

Drawn with the same helpers as the icons (build_icons.py), 4x supersampled.
Sizes are the final screen pixels on the 466x466 display.
"""
import math

from PIL import Image, ImageChops, ImageDraw, ImageFilter

import build_icons as B
from build_icons import Icon, arc, ellipse, gloss, line, minus, outline, poly, rrect, union

SS = B.SS


def big(ic, w, h=None):
    """Same drawing at another size (resampled from the supersampled image)."""
    h = h or w
    out = Icon(w, h)
    out.im = ic.im.convert("RGBa").resize((w * SS, h * SS), Image.LANCZOS).convert("RGBA")
    return out


def blur(m, r):
    return m.filter(ImageFilter.GaussianBlur(SS * r))


def mul(a, b):
    return ImageChops.multiply(a, b)


def shade(ic, m, col, strength=120, dy=0.55):
    """Darker lower part of a shape (soft)."""
    w, h = ic.im.size
    bb = m.getbbox()
    if not bb:
        return
    g = Image.new("L", (w, h), 0)
    y0 = bb[1] + (bb[3] - bb[1]) * dy
    ImageDraw.Draw(g).rectangle([0, y0, w, h], fill=strength)
    g = blur(g, 4)
    ic.paint(mul(g, m), col)


def paw_mask(ic, cx, cy, s):
    k = s / 30
    return union(ellipse(ic, cx - 7 * k, cy - 2 * k, cx + 7 * k, cy + 11 * k),
                 ellipse(ic, cx - 12.5 * k, cy - 6 * k, cx - 6.5 * k, cy + 1 * k),
                 ellipse(ic, cx - 6.5 * k, cy - 12 * k, cx - 1 * k, cy - 4 * k),
                 ellipse(ic, cx + 1 * k, cy - 12 * k, cx + 6.5 * k, cy - 4 * k),
                 ellipse(ic, cx + 6.5 * k, cy - 6 * k, cx + 12.5 * k, cy + 1 * k))


def bone_mask(ic, cx, cy, L, T, ang=0.0):
    """Bone of length L and shaft thickness T, rotated by ang degrees."""
    a = math.radians(ang)
    ca, sa = math.cos(a), math.sin(a)
    r = T * 0.78
    hx = L / 2 - r
    m = line(ic, [(cx - hx * ca, cy - hx * sa), (cx + hx * ca, cy + hx * sa)], T)
    for s in (-1, 1):
        ex, ey = cx + s * hx * ca, cy + s * hx * sa
        for t in (-1, 1):
            px, py = ex + t * (-sa) * r * 0.62, ey + t * ca * r * 0.62
            m = union(m, ellipse(ic, px - r, py - r, px + r, py + r))
    return m


def bone(w=78, h=34, ang=0.0, L=None):
    ic = Icon(w, h)
    L = L or w * 0.94
    m = bone_mask(ic, w / 2, h / 2, L, L * 0.2, ang)
    ic.paint(m, (255, 236, 196), (230, 186, 120))
    shade(ic, m, (196, 140, 80), 90, 0.6)
    gloss(ic, m, 80)
    return ic


# ------------------------------------------------------------ care objects
def bowl_pink(w=128, h=74):
    ic = Icon(w, h)
    top = 22
    body = union(poly(ic, [(4, top), (w - 4, top), (w - 14, h - 6), (14, h - 6)]),
                 ellipse(ic, 14, h - 14, w - 14, h - 1))
    rim = ellipse(ic, 2, top - 10, w - 2, top + 10)
    ic.paint(body, (250, 120, 160), (214, 70, 116))
    ic.paint(rim, (255, 160, 190), (240, 120, 160))
    ic.paint(ellipse(ic, 9, top - 6, w - 9, top + 6), (150, 60, 90))
    # kibble heap
    import random
    rnd = random.Random(3)
    for i in range(60):
        x = rnd.uniform(14, w - 14)
        dy = abs(x - w / 2) / (w / 2)
        y = rnd.uniform(top - 15 + dy * 10, top + 2)
        s = rnd.uniform(4.5, 7)
        c1 = rnd.choice([(196, 112, 44), (168, 90, 32), (214, 140, 60), (150, 74, 26)])
        km = ellipse(ic, x - s / 2, y - s / 2.6, x + s / 2, y + s / 2.6)
        ic.paint(km, tuple(min(255, v + 30) for v in c1), c1)
    band = minus(body, poly(ic, [(0, 0), (w, 0), (w, top + 6), (0, top + 6)]))
    gloss(ic, body, 60)
    ic.paint(paw_mask(ic, w / 2, top + 26, 26), (255, 255, 255), alpha=235)
    shade(ic, band, (120, 30, 60), 70, 0.7)
    return ic


def red_ball(s=60):
    ic = Icon(s)
    m = ellipse(ic, 1, 1, s - 1, s - 1)
    ic.paint(m, (250, 80, 90), (180, 24, 40))
    ic.paint(arc(ic, (s * .08, s * .30, s * .92, s * 1.2), 200, 340, s * 0.05), (255, 200, 200), alpha=160)
    gloss(ic, m, 150)
    return ic


def tub(w=300, h=122):
    ic = Icon(w, h)
    y0 = 44
    body = union(rrect(ic, 18, y0, w - 18, h - 14, 30), rrect(ic, 6, y0, w - 6, y0 + 24, 12))
    ic.paint(body, (226, 238, 252), (150, 176, 214))
    ic.paint(rrect(ic, 18, y0 + 26, w - 18, h - 14, 26), (176, 200, 236), (120, 150, 200), alpha=170)
    ic.paint(outline(rrect(ic, 6, y0, w - 6, y0 + 24, 12), int(SS * 2)), (255, 255, 255), alpha=200)
    for x in (44, w - 44):
        ic.paint(ellipse(ic, x - 12, h - 20, x + 12, h - 2), (236, 196, 110), (190, 140, 60))
    # foam
    import random
    rnd = random.Random(7)
    foam = ic.mask()
    for i in range(26):
        x = 14 + (w - 28) * i / 25 + rnd.uniform(-4, 4)
        r = rnd.uniform(13, 21)
        y = y0 + 2 - rnd.uniform(0, 12)
        foam = union(foam, ellipse(ic, x - r, y - r, x + r, y + r))
    ic.paint(foam, (255, 255, 255), (220, 230, 246))
    for i in range(18):
        x = rnd.uniform(20, w - 20)
        y = rnd.uniform(y0 - 24, y0 + 6)
        r = rnd.uniform(4, 8)
        ic.paint(outline(ellipse(ic, x - r, y - r, x + r, y + r), int(SS * 1.2)), (190, 206, 232))
    gloss(ic, body, 70)
    return ic


def bubble(s=40):
    ic = Icon(s)
    m = ellipse(ic, 1, 1, s - 1, s - 1)
    ic.paint(m, (200, 226, 255), (150, 190, 240), alpha=90)
    ic.paint(outline(m, int(SS * 1.6)), (230, 244, 255), alpha=230)
    ic.paint(ellipse(ic, s * .22, s * .18, s * .44, s * .36), (255, 255, 255), alpha=240)
    return ic


def medkit(w=112, h=88):
    ic = Icon(w, h)
    handle = outline(rrect(ic, w * .34, 2, w * .66, 26, 8), int(SS * 5))
    ic.paint(handle, (210, 214, 222), (160, 166, 178))
    body = rrect(ic, 2, 16, w - 2, h - 2, 12)
    ic.paint(body, (255, 255, 255), (208, 212, 222))
    ic.paint(rrect(ic, 2, 16, w - 2, 30, 10), (236, 238, 244), (220, 224, 232))
    ic.paint(line(ic, [(4, 30), (w - 4, 30)], 1.6), (170, 176, 190))
    cx, cy, a, b = w / 2, 58, 9, 22
    cross = union(rrect(ic, cx - a, cy - b, cx + a, cy + b, 3), rrect(ic, cx - b, cy - a, cx + b, cy + a, 3))
    ic.paint(cross, (246, 70, 70), (206, 30, 40))
    for x in (12, w - 12):
        ic.paint(rrect(ic, x - 4, 34, x + 4, 46, 2), (196, 200, 210))
    shade(ic, body, (120, 126, 140), 80, 0.75)
    return ic


def gift(w=150, h=128):
    ic = Icon(w, h)
    lid_y, box_y = 44, 64
    box = rrect(ic, 14, box_y, w - 14, h - 2, 8)
    lid = rrect(ic, 6, lid_y, w - 6, box_y + 4, 8)
    ic.paint(box, (120, 150, 230), (70, 96, 186))
    ic.paint(lid, (150, 176, 246), (110, 136, 220))
    # pink stripes
    for x in (34, w - 34):
        ic.paint(rrect(ic, x - 5, box_y, x + 5, h - 2, 1), (255, 160, 200), (236, 110, 166))
    ic.paint(rrect(ic, w / 2 - 11, lid_y, w / 2 + 11, h - 2, 2), (255, 140, 186), (226, 90, 150))
    # bow
    loops = union(poly(ic, [(w / 2, lid_y + 2), (w / 2 - 44, lid_y - 30), (w / 2 - 52, lid_y - 6), (w / 2 - 30, lid_y + 6)]),
                  poly(ic, [(w / 2, lid_y + 2), (w / 2 + 44, lid_y - 30), (w / 2 + 52, lid_y - 6), (w / 2 + 30, lid_y + 6)]))
    loops = blur(loops, 1.5).point(lambda v: 255 if v > 110 else 0)
    ic.paint(loops, (255, 170, 206), (232, 100, 156))
    ic.paint(outline(loops, int(SS * 2)), (196, 70, 128), alpha=150)
    ic.paint(ellipse(ic, w / 2 - 11, lid_y - 10, w / 2 + 11, lid_y + 10), (255, 150, 196), (220, 90, 146))
    gloss(ic, lid, 60)
    shade(ic, box, (30, 40, 110), 90, 0.6)
    return ic


# ------------------------------------------------------------ states
def thought(w=118, h=100):
    ic = Icon(w, h)
    cl = union(ellipse(ic, 24, 4, 112, 70), ellipse(ic, 14, 22, 60, 64), ellipse(ic, 70, 16, 116, 62))
    ic.paint(cl, (255, 255, 255), (230, 230, 238))
    ic.paint(ellipse(ic, 14, 72, 28, 86), (255, 255, 255))
    ic.paint(ellipse(ic, 2, 88, 12, 98), (255, 255, 255))
    # red bowl inside
    bw = union(poly(ic, [(46, 38), (94, 38), (88, 54), (52, 54)]), ellipse(ic, 52, 50, 88, 56))
    ic.paint(bw, (236, 64, 70), (186, 30, 40))
    ic.paint(ellipse(ic, 44, 33, 96, 43), (246, 100, 100))
    ic.paint(ellipse(ic, 50, 30, 90, 40), (150, 80, 30))
    return ic


def icebag(w=96, h=54):
    ic = Icon(w, h)
    cap = union(ellipse(ic, 4, 14, w - 4, h - 2), rrect(ic, w / 2 - 12, 4, w / 2 + 12, 22, 4))
    ic.paint(cap, (140, 200, 236), (70, 140, 196))
    ic.paint(rrect(ic, w / 2 - 15, 0, w / 2 + 15, 10, 4), (220, 230, 240), (170, 180, 196))
    for i in range(4):
        x = 22 + i * 17
        ic.paint(line(ic, [(x, 24), (x + 4, h - 8)], 1.4), (90, 150, 200), alpha=140)
    gloss(ic, cap, 110)
    return ic


def thermometer(w=30, h=80):
    ic = Icon(w, h)
    tube = union(rrect(ic, w / 2 - 7, 2, w / 2 + 7, h - 20, 7), ellipse(ic, w / 2 - 13, h - 30, w / 2 + 13, h - 2))
    ic.paint(tube, (255, 255, 255), (220, 220, 230))
    red = union(rrect(ic, w / 2 - 3, 24, w / 2 + 3, h - 22, 3), ellipse(ic, w / 2 - 9, h - 26, w / 2 + 9, h - 6))
    ic.paint(red, (250, 80, 80), (200, 30, 40))
    for y in (14, 24, 34, 44):
        ic.paint(line(ic, [(w / 2 + 2, y), (w / 2 + 6, y)], 1.2), (160, 160, 170))
    return ic


# ------------------------------------------------------------ small headers
def bowl_icon(w=34, h=24):
    ic = Icon(w, h)
    body = union(poly(ic, [(2, 9), (w - 2, 9), (w - 6, h - 3), (6, h - 3)]), ellipse(ic, 6, h - 7, w - 6, h - 1))
    ic.paint(body, (255, 150, 186), (234, 96, 146))
    ic.paint(ellipse(ic, 1, 4, w - 1, 13), (255, 186, 210), (246, 140, 180))
    ic.paint(ellipse(ic, 5, 6, w - 5, 11), (190, 76, 116))
    return ic


def ball_icon(s=32):
    ic = Icon(s)
    m = ellipse(ic, 1, 1, s - 1, s - 1)
    ic.paint(m, (255, 120, 170), (230, 70, 130))
    ln = arc(ic, (-s * .35, s * .05, s * .55, s * .95), -60, 60, 2.2)
    ln = arc(ic, (s * .45, s * .05, s * 1.35, s * .95), 120, 240, 2.2, ln)
    ic.paint(mul(ln, m), (255, 255, 255))
    gloss(ic, m, 80)
    return ic


def medic_icon(s=32):
    ic = Icon(s)
    m = ellipse(ic, 1, 1, s - 1, s - 1)
    ic.paint(m, (255, 96, 110), (220, 40, 60))
    c = s / 2
    ic.paint(union(rrect(ic, c - 3, c - 9, c + 3, c + 9, 1.5), rrect(ic, c - 9, c - 3, c + 9, c + 3, 1.5)), (255, 255, 255))
    gloss(ic, m, 70)
    return ic


def house_icon(s=32):
    ic = Icon(s)
    roof = poly(ic, [(s / 2, 2), (s - 1, s * .48), (1, s * .48)])
    body = rrect(ic, s * .17, s * .40, s * .83, s - 2, 2)
    m = union(roof, body)
    ic.paint(m, (255, 196, 110), (240, 140, 50))
    ic.paint(rrect(ic, s * .41, s * .62, s * .59, s - 2, 1.5), (190, 96, 30))
    gloss(ic, m, 60)
    return ic


def gift_icon(s=32):
    ic = Icon(s)
    box = rrect(ic, 4, 13, s - 4, s - 2, 3)
    lid = rrect(ic, 2, 9, s - 2, 15, 2.5)
    ic.paint(box, (255, 170, 206), (236, 110, 160))
    ic.paint(lid, (255, 190, 220), (246, 140, 186))
    ic.paint(rrect(ic, s / 2 - 2.5, 9, s / 2 + 2.5, s - 2, 1), (255, 255, 255), alpha=230)
    bow = union(ellipse(ic, s / 2 - 11, 1, s / 2, 10), ellipse(ic, s / 2, 1, s / 2 + 11, 10))
    ic.paint(outline(bow, int(SS * 2.2)), (255, 150, 196))
    return ic


def paw_orange(s=30):
    return B.paw(s, (255, 196, 110), (240, 140, 50))


def gamepad_icon(w=36, h=26):
    ic = Icon(w, h)
    m = union(rrect(ic, 4, 3, w - 4, h - 7, 9), ellipse(ic, 1, 6, 15, h - 1), ellipse(ic, w - 15, 6, w - 1, h - 1))
    ic.paint(m, (255, 255, 255), (220, 220, 232))
    d = union(rrect(ic, 8, 11.5, 15, 14.5, 1), rrect(ic, 10, 9.5, 13, 16.5, 1))
    ic.paint(d, (80, 70, 110))
    for x, y in ((24, 10), (28, 14)):
        ic.paint(ellipse(ic, x - 2, y - 2, x + 2, y + 2), (80, 70, 110))
    return ic


def trophy_icon(w=26, h=30):
    ic = Icon(w, h)
    cup = union(poly(ic, [(5, 2), (w - 5, 2), (w - 7, 14), (w / 2 + 2, 19), (w / 2 - 2, 19), (7, 14)]),
                rrect(ic, w / 2 - 2.5, 17, w / 2 + 2.5, 24, 1), rrect(ic, 6, 23, w - 6, h - 2, 2))
    hnd = union(arc(ic, (0, 3, 11, 14), 90, 270, 2), arc(ic, (w - 11, 3, w, 14), -90, 90, 2))
    m = union(cup, hnd)
    ic.paint(m, (255, 214, 90), (226, 150, 30))
    gloss(ic, cup, 70)
    return ic


def bone_icon(w=32, h=22):
    return bone(w, h, -30, w * 1.0)


def bars_icon(w=30, h=26):
    ic = Icon(w, h)
    m = union(rrect(ic, 1, 15, 8, h - 1, 1.5), rrect(ic, 11, 8, 18, h - 1, 1.5), rrect(ic, 21, 1, 28, h - 1, 1.5))
    ic.paint(m, (255, 214, 90), (230, 150, 30))
    return ic


def mic_icon(w=20, h=28, col=(250, 140, 186), col2=(236, 100, 156)):
    ic = Icon(w, h)
    k = w / 20
    m = rrect(ic, w / 2 - 5.5 * k, 1, w / 2 + 5.5 * k, h * 0.6, 5.5 * k)
    m = union(m, arc(ic, (w / 2 - 9.5 * k, h * 0.2, w / 2 + 9.5 * k, h * 0.74), 0, 180, 2.2 * k),
              line(ic, [(w / 2, h * 0.75), (w / 2, h - 2)], 2.2 * k), line(ic, [(w / 2 - 5 * k, h - 2), (w / 2 + 5 * k, h - 2)], 2.2 * k))
    ic.paint(m, col, col2)
    return ic


def check_box(s=30, on=True):
    ic = Icon(s)
    m = rrect(ic, 2, 2, s - 2, s - 2, 5)
    if on:
        ic.paint(m, (255, 222, 120), (240, 180, 50))
        ic.paint(line(ic, [(s * .26, s * .52), (s * .43, s * .70), (s * .76, s * .30)], 3.2), (70, 50, 10))
    else:
        ic.paint(outline(m, int(SS * 2.2)), (220, 220, 230))
    return ic


def sparkle(s=22, col=(255, 222, 110)):
    ic = Icon(s)
    c = s / 2
    pts = []
    for i in range(8):
        a = i * math.pi / 4
        r = c * (0.98 if i % 2 == 0 else 0.22)
        pts.append((c + r * math.sin(a), c - r * math.cos(a)))
    ic.paint(poly(ic, pts), col)
    return ic


# ------------------------------------------------------------ shop
def shop_front(w=270, h=210):
    ic = Icon(w, h)
    # house
    wall = rrect(ic, 28, 70, w - 28, h - 18, 4)
    ic.paint(wall, (196, 132, 78), (140, 86, 46))
    for y in range(82, h - 18, 14):
        ic.paint(line(ic, [(30, y), (w - 30, y)], 1), (110, 66, 34), alpha=110)
    # windows lit + door
    for x0 in (46, 150):
        win = rrect(ic, x0, 100, x0 + 72 - (x0 == 150) * 0, 150, 6)
    win1 = rrect(ic, 44, 100, 118, 154, 6)
    door = rrect(ic, 148, 96, 220, h - 18, 6)
    ic.paint(union(win1, door), (255, 220, 120), (250, 160, 60))
    ic.paint(outline(win1, int(SS * 4)), (120, 70, 36))
    ic.paint(outline(door, int(SS * 4)), (120, 70, 36))
    ic.paint(line(ic, [(81, 102), (81, 152)], 3), (120, 70, 36))
    ic.paint(line(ic, [(46, 127), (116, 127)], 3), (120, 70, 36))
    ic.paint(ellipse(ic, 202, 148, 210, 156), (120, 70, 36))
    # goods on the sill
    for i, c in enumerate([(240, 80, 90), (120, 200, 110), (250, 200, 80), (240, 120, 170)]):
        x = 56 + i * 15
        ic.paint(ellipse(ic, x - 5, 142, x + 5, 152), c)
    # base step
    ic.paint(rrect(ic, 20, h - 22, w - 20, h - 6, 3), (130, 80, 44), (96, 58, 30))
    # awning
    aw_top, aw_bot = 30, 76
    awn = union(poly(ic, [(30, aw_top), (w - 30, aw_top), (w - 4, aw_bot - 10), (4, aw_bot - 10)]))
    n = 7
    stripe = ic.mask()
    for i in range(n):
        if i % 2:
            continue
        xt0 = 30 + (w - 60) * i / n
        xt1 = 30 + (w - 60) * (i + 1) / n
        xb0 = 4 + (w - 8) * i / n
        xb1 = 4 + (w - 8) * (i + 1) / n
        stripe = union(stripe, poly(ic, [(xt0, aw_top), (xt1, aw_top), (xb1, aw_bot), (xb0, aw_bot)]))
    scal = ic.mask()
    for i in range(n):
        x0 = 4 + (w - 8) * i / n
        x1 = 4 + (w - 8) * (i + 1) / n
        scal = union(scal, ellipse(ic, x0, aw_bot - 22, x1, aw_bot))
    awn = union(awn, scal)
    ic.paint(awn, (255, 250, 246), (236, 226, 226))
    ic.paint(mul(stripe, awn), (250, 120, 168), (226, 80, 136))
    ic.paint(rrect(ic, 24, aw_top - 6, w - 24, aw_top + 4, 4), (240, 110, 160), (210, 70, 130))
    gloss(ic, awn, 50)
    # lanterns glow either side
    for x in (14, w - 14):
        g = blur(ellipse(ic, x - 14, h - 64, x + 14, h - 30), 4)
        ic.paint(g, (255, 170, 60), alpha=200)
        ic.paint(ellipse(ic, x - 5, h - 54, x + 5, h - 40), (255, 236, 160))
    return ic


def acc_bow(w=170, h=86):
    ic = Icon(w, h)
    c = w / 2
    L = union(poly(ic, [(c, h / 2), (8, 8), (2, h / 2), (8, h - 8)]))
    R = poly(ic, [(c, h / 2), (w - 8, 8), (w - 2, h / 2), (w - 8, h - 8)])
    m = blur(union(L, R), 3).point(lambda v: 255 if v > 100 else 0)
    ic.paint(m, (255, 120, 220), (220, 50, 170))
    ic.paint(mul(blur(m, 3), poly(ic, [(0, h * .55), (w, h * .55), (w, h), (0, h)])), (150, 20, 110), alpha=120)
    knot = rrect(ic, c - 17, h / 2 - 22, c + 17, h / 2 + 22, 10)
    ic.paint(knot, (255, 140, 226), (220, 60, 176))
    for s in (-1, 1):
        ic.paint(arc(ic, (c + s * 28 - 20, h / 2 - 22, c + s * 28 + 20, h / 2 + 22), 120 if s < 0 else -60,
                     240 if s < 0 else 60, 2.2), (180, 30, 130), alpha=140)
    gloss(ic, m, 120)
    return ic


def acc_bandana(w=130, h=100):
    ic = Icon(w, h)
    m = poly(ic, [(6, 10), (w - 6, 10), (w / 2 + 8, h - 6), (w / 2 - 8, h - 6)])
    m = blur(m, 2).point(lambda v: 255 if v > 120 else 0)
    ic.paint(m, (150, 214, 90), (90, 160, 50))
    ic.paint(rrect(ic, 2, 4, w - 2, 20, 8), (170, 226, 110), (120, 186, 70))
    import random
    rnd = random.Random(5)
    for i in range(14):
        x, y = rnd.uniform(24, w - 24), rnd.uniform(26, 60)
        if abs(x - w / 2) > (h - y) * 0.6:
            continue
        ic.paint(ellipse(ic, x - 3, y - 3, x + 3, y + 3), (240, 200, 80))
    ic.paint(outline(m, int(SS * 1.6)), (60, 120, 40), alpha=160)
    return ic


def acc_hat(w=176, h=84):
    ic = Icon(w, h)
    brim = ellipse(ic, 2, h - 34, w - 2, h - 2)
    crown = union(ellipse(ic, 38, 4, w - 38, 50), rrect(ic, 38, 26, w - 38, h - 18, 6))
    ic.paint(brim, (180, 120, 80), (120, 76, 46))
    ic.paint(crown, (196, 136, 92), (146, 96, 60))
    ic.paint(rrect(ic, 38, h - 38, w - 38, h - 22, 3), (210, 46, 60), (170, 30, 44))
    gloss(ic, crown, 60)
    return ic


def acc_glasses(w=164, h=58):
    ic = Icon(w, h)
    L = rrect(ic, 6, 8, 74, h - 4, 18)
    R = rrect(ic, w - 74, 8, w - 6, h - 4, 18)
    fr = union(outline(L, int(SS * 6)), outline(R, int(SS * 6)), line(ic, [(70, 20), (w - 70, 20)], 6),
               line(ic, [(2, 18), (10, 16)], 5), line(ic, [(w - 2, 18), (w - 10, 16)], 5))
    ic.paint(union(L, R), (60, 20, 40), (30, 10, 20), alpha=200)
    ic.paint(fr, (255, 120, 170), (230, 70, 130))
    gloss(ic, union(L, R), 70)
    return ic


def acc_crown(w=136, h=80):
    ic = Icon(w, h)
    pts = [(8, h - 8), (4, 18), (36, 44), (w / 2, 4), (w - 36, 44), (w - 4, 18), (w - 8, h - 8)]
    m = poly(ic, pts)
    m = union(m, rrect(ic, 8, h - 24, w - 8, h - 4, 4))
    ic.paint(m, (255, 226, 110), (220, 150, 30))
    for x, y in ((4, 18), (w / 2, 4), (w - 4, 18)):
        ic.paint(ellipse(ic, x - 6, y - 6, x + 6, y + 6), (255, 236, 150), (240, 180, 50))
    for x, c in ((w / 2 - 30, (240, 60, 80)), (w / 2, (80, 140, 240)), (w / 2 + 30, (240, 60, 80))):
        ic.paint(ellipse(ic, x - 6, h - 20, x + 6, h - 8), c)
    gloss(ic, m, 90)
    return ic


# ------------------------------------------------------------ games & co
def beach_ball(s=150):
    ic = Icon(s)
    m = ellipse(ic, 1, 1, s - 1, s - 1)
    ic.paint(m, (255, 255, 255), (226, 226, 238))
    # meridian panels: pink on the left, blue on the right, a white one between
    pink = minus(ellipse(ic, -s * .55, -s * .05, s * .62, s * 1.05), ellipse(ic, -s * 1.0, -s * .1, s * .22, s * 1.1))
    blue = minus(ellipse(ic, s * .38, -s * .05, s * 1.55, s * 1.05), ellipse(ic, s * .78, -s * .1, s * 2.0, s * 1.1))
    ic.paint(mul(pink, m), (255, 120, 176), (226, 70, 136))
    ic.paint(mul(blue, m), (120, 160, 255), (70, 100, 214))
    ic.paint(ellipse(ic, s * .44, s * .04, s * .56, s * .14), (240, 240, 246))
    shade(ic, m, (60, 40, 90), 120, 0.55)
    gloss(ic, m, 170)
    return ic


def memory_cards(w=300, h=180):
    ic = Icon(w, h)
    base = Image.new("RGBA", ic.im.size, (0, 0, 0, 0))
    for ang, cx, cy in ((14, 70, 104), (-12, w - 70, 104), (0, w / 2, 82)):
        c = Icon(110, 140)
        m = rrect(c, 6, 6, 104, 134, 10)
        c.paint(m, (255, 200, 222), (246, 150, 186))
        c.paint(outline(rrect(c, 14, 14, 96, 126, 7), int(SS * 2)), (255, 236, 244), alpha=200)
        c.paint(paw_mask(c, 55, 74, 38), (120, 40, 70))
        sh = c.im.rotate(ang, resample=Image.BICUBIC, expand=True)
        sw, shh = sh.size
        shadow = Image.new("RGBA", sh.size, (0, 0, 0, 0))
        shadow.putalpha(sh.getchannel("A").point(lambda v: v * 0.5).filter(ImageFilter.GaussianBlur(SS * 3)))
        px, py = int(cx * SS - sw / 2), int(cy * SS - shh / 2)
        base.alpha_composite(shadow, (px + SS * 2, py + SS * 4))
        base.alpha_composite(sh, (px, py))
    ic.im = base
    return ic


def tomato_big(s=180):
    return B.tomato(s, ((255, 96, 86), (200, 30, 30)), ((110, 200, 90), (50, 140, 50)))


def ribbon(w=290, h=104):
    ic = Icon(w, h)
    # tails
    for s in (-1, 1):
        x0 = 0 if s < 0 else w
        tail = poly(ic, [(x0, 40), (x0 + s * -64, 40), (x0 + s * -64, 92), (x0, 92), (x0 + s * -18, 66)])
        tail = poly(ic, [(w / 2 + s * (w / 2 - 2), 46), (w / 2 + s * (w / 2 - 66), 38), (w / 2 + s * (w / 2 - 66), 94),
                         (w / 2 + s * (w / 2 - 2), 96), (w / 2 + s * (w / 2 - 22), 70)])
        ic.paint(tail, (236, 110, 150), (190, 60, 104))
    main = poly(ic, [(44, 8), (w - 44, 8), (w - 52, h - 16), (52, h - 16)])
    main = union(main, ellipse(ic, 40, -10, w - 40, 30))
    main = minus(main, ellipse(ic, -80, -120, w + 80, 4))
    ic.paint(main, (255, 150, 186), (226, 86, 136))
    ic.paint(outline(main, int(SS * 3)), (255, 200, 220), alpha=180)
    gloss(ic, main, 80)
    return ic


def medal(w=70, h=86):
    ic = Icon(w, h)
    for s in (-1, 1):
        ic.paint(poly(ic, [(w / 2 + s * 4, 40), (w / 2 + s * 22, 40), (w / 2 + s * 26, h - 2), (w / 2 + s * 14, h - 12),
                           (w / 2 + s * 6, h - 2)]), (250, 150, 60), (226, 100, 30))
    pts = []
    for i in range(24):
        a = i * math.pi / 12
        r = 33 if i % 2 == 0 else 29
        pts.append((w / 2 + r * math.sin(a), 34 - r * math.cos(a)))
    m = poly(ic, pts)
    ic.paint(m, (255, 210, 90), (226, 150, 30))
    ic.paint(ellipse(ic, w / 2 - 22, 12, w / 2 + 22, 56), (255, 196, 70), (236, 160, 40))
    ic.paint(paw_mask(ic, w / 2, 36, 28), (180, 96, 20))
    gloss(ic, m, 80)
    return ic


def sun_icon(s=30):
    ic = Icon(s)
    c = s / 2
    m = ic.mask()
    for i in range(8):
        a = i * math.pi / 4
        m = line(ic, [(c + math.cos(a) * s * .34, c + math.sin(a) * s * .34), (c + math.cos(a) * s * .46, c + math.sin(a) * s * .46)],
                 s * .08, m)
    ic.paint(m, (255, 206, 60))
    d = ellipse(ic, c - s * .24, c - s * .24, c + s * .24, c + s * .24)
    ic.paint(d, (255, 230, 100), (246, 176, 30))
    return ic


def moon_icon(s=26):
    ic = Icon(s)
    m = minus(ellipse(ic, 2, 2, s - 2, s - 2), ellipse(ic, s * .38, -s * .1, s * 1.1, s * .62))
    ic.paint(m, (255, 236, 140), (246, 196, 60))
    return ic


def cloud_icon(w=32, h=22):
    ic = Icon(w, h)
    m = union(ellipse(ic, 2, 8, 16, h - 1), ellipse(ic, 8, 1, 24, 17), ellipse(ic, 16, 7, w - 1, h - 1), rrect(ic, 8, 12, w - 6, h - 1, 4))
    ic.paint(m, (240, 244, 252), (190, 200, 220))
    return ic


def wifi_icon(w=26, h=20, col=(255, 255, 255)):
    ic = Icon(w, h)
    c = w / 2
    m = ellipse(ic, c - 2.4, h - 5, c + 2.4, h - 0.2)
    for r in (8.5, 14.5):
        m = arc(ic, (c - r, h - 2.5 - r, c + r, h - 2.5 + r), 225, 315, 2.8, m)
    ic.paint(m, col)
    return ic


W = (244, 242, 250)


def gear_icon(s=34, col=W):
    ic = Icon(s)
    c = s / 2
    pts = []
    for i in range(48):
        a = i * math.pi / 24
        tooth = (i // 3) % 2 == 0
        r = s * (0.48 if tooth else 0.38)
        pts.append((c + r * math.cos(a), c + r * math.sin(a)))
    m = minus(poly(ic, pts), ellipse(ic, c - s * .15, c - s * .15, c + s * .15, c + s * .15))
    ic.paint(m, col)
    return ic


def bag_icon(s=34, col=(255, 150, 190), col2=(236, 96, 150)):
    ic = Icon(s)
    body = rrect(ic, s * .12, s * .32, s * .88, s * .96, s * .1)
    ic.paint(body, col, col2)
    ic.paint(arc(ic, (s * .3, s * .08, s * .7, s * .52), 180, 360, s * .07), col2)
    ic.paint(paw_mask(ic, s / 2, s * .66, s * .42), (255, 255, 255), alpha=230)
    return ic


def speaker_icon(s=28, col=W):
    ic = Icon(s)
    m = union(rrect(ic, s * .08, s * .36, s * .3, s * .64, 1.5), poly(ic, [(s * .26, s * .36), (s * .52, s * .14), (s * .52, s * .86), (s * .26, s * .64)]))
    m = arc(ic, (s * .3, s * .28, s * .74, s * .72), -50, 50, s * .07, m)
    m = arc(ic, (s * .26, s * .12, s * .94, s * .88), -55, 55, s * .07, m)
    ic.paint(m, col)
    return ic


def globe_icon(s=28, col=W):
    ic = Icon(s)
    o = ellipse(ic, 1.5, 1.5, s - 1.5, s - 1.5)
    m = outline(o, int(SS * 2.2))
    m = union(m, outline(ellipse(ic, s * .3, 1.5, s * .7, s - 1.5), int(SS * 2)), line(ic, [(2, s / 2), (s - 2, s / 2)], 2),
              line(ic, [(s / 2, 2), (s / 2, s - 2)], 2))
    ic.paint(mul(m, blur(o, 0.2)), col)
    return ic


def info_icon(s=28, col=W):
    ic = Icon(s)
    m = outline(ellipse(ic, 1.5, 1.5, s - 1.5, s - 1.5), int(SS * 2.2))
    m = union(m, rrect(ic, s / 2 - 1.6, s * .42, s / 2 + 1.6, s * .76, 1.4), ellipse(ic, s / 2 - 2, s * .22, s / 2 + 2, s * .34))
    ic.paint(m, col)
    return ic


def bright_icon(s=28, col=W):
    ic = Icon(s)
    c = s / 2
    m = outline(ellipse(ic, c - s * .2, c - s * .2, c + s * .2, c + s * .2), int(SS * 2.2))
    for i in range(8):
        a = i * math.pi / 4
        m = line(ic, [(c + math.cos(a) * s * .32, c + math.sin(a) * s * .32), (c + math.cos(a) * s * .44, c + math.sin(a) * s * .44)], 2.2, m)
    ic.paint(m, col)
    return ic


def mic_white(w=40, h=58, col=W, col2=None):
    return mic_icon(w, h, col, col2 or col)


def dog_sit_icon(s=46, col=W):
    """Sitting spaniel, side view facing right."""
    ic = Icon(s)
    k = s / 46
    P = lambda *pts: poly(ic, [(x * k, y * k) for x, y in pts])
    E = lambda x0, y0, x1, y1: ellipse(ic, x0 * k, y0 * k, x1 * k, y1 * k)
    m = union(E(23, 3, 37, 17), P((33, 8), (42, 11), (42, 16), (33, 17)),   # head + muzzle
              P((22, 12), (34, 14), (34, 32), (20, 32)),                      # neck / chest
              E(9, 22, 32, 43),                                               # haunch
              rrect(ic, 28 * k, 26 * k, 34 * k, 44 * k, 2.5 * k),             # front leg
              E(9, 38, 24, 45), E(28, 40, 37, 45),                           # paws
              line(ic, [(11 * k, 31 * k), (4 * k, 24 * k)], 3.6 * k))          # tail
    ic.paint(m, col, (214, 212, 224))
    ear = E(22, 7, 30, 23)
    ic.paint(ear, (200, 196, 212))
    ic.paint(E(34.5, 7.5, 37.5, 10.5), (60, 56, 70))   # eye
    return ic


def dog_jump_icon(s=46, col=W):
    ic = Icon(s)
    k = s / 46
    m = union(ellipse(ic, 10 * k, 14 * k, 36 * k, 28 * k), ellipse(ic, 31 * k, 6 * k, 44 * k, 19 * k),
              line(ic, [(14 * k, 25 * k), (4 * k, 34 * k)], 4 * k), line(ic, [(20 * k, 26 * k), (12 * k, 38 * k)], 4 * k),
              line(ic, [(31 * k, 24 * k), (40 * k, 33 * k)], 4 * k), line(ic, [(12 * k, 17 * k), (3 * k, 10 * k)], 3.5 * k),
              ellipse(ic, 34 * k, 9 * k, 40 * k, 22 * k))
    ic.paint(m, col)
    return ic


def dog_lie_icon(s=46, col=W):
    """Dog lying on its back, paws up (play dead)."""
    ic = Icon(s)
    k = s / 46
    E = lambda x0, y0, x1, y1: ellipse(ic, x0 * k, y0 * k, x1 * k, y1 * k)
    m = union(E(6, 24, 34, 38), E(29, 24, 43, 37), E(39, 30, 45, 36),
              line(ic, [(4 * k, 33 * k), (1.5 * k, 27 * k)], 3.2 * k))
    for x0, x1, top in ((12, 10, 12), (18, 18, 10), (25, 26, 11), (30, 33, 14)):
        m = union(m, line(ic, [(x0 * k, 27 * k), (x1 * k, top * k)], 3.6 * k), E(x1 - 2.6, top - 2.6, x1 + 2.6, top + 2.2))
    ic.paint(m, col, (214, 212, 224))
    ic.paint(E(30, 30, 37, 41), (200, 196, 212))   # ear flopped down
    ic.paint(line(ic, [(35 * k, 27 * k), (38 * k, 28 * k)], 1.4 * k), (60, 56, 70))   # closed eye
    return ic


def rotate_icon(s=44, col=W, both=True):
    ic = Icon(s)
    c = s / 2
    m = arc(ic, (5, 5, s - 5, s - 5), 200, 340 if both else 520, 3.6)
    m = union(m, poly(ic, [(s - 5 + 0.5, c - 10), (s - 13, c - 2), (s + 2, c + 1)]) if False else m)
    if both:
        m = arc(ic, (5, 5, s - 5, s - 5), 20, 160, 3.6, m)
        m = union(m, poly(ic, [(s * .72, s * .06), (s * .92, s * .26), (s * .66, s * .3)]),
                  poly(ic, [(s * .28, s * .94), (s * .08, s * .74), (s * .34, s * .7)]))
    else:
        m = union(m, poly(ic, [(s * .72, s * .02), (s * .96, s * .2), (s * .68, s * .32)]))
    ic.paint(m, col)
    return ic


def bark_icon(s=44, col=W):
    ic = Icon(s)
    c = s / 2
    m = ellipse(ic, c - 5, c - 5, c + 5, c + 5)
    for r in (11, 18):
        m = arc(ic, (c - r, c - r, c + r, c + r), -40, 40, 3.2, m)
        m = arc(ic, (c - r, c - r, c + r, c + r), 140, 220, 3.2, m)
    ic.paint(m, col)
    return ic


def lock_icon(s=22, col=(200, 198, 210)):
    ic = Icon(s)
    m = union(rrect(ic, s * .14, s * .44, s * .86, s * .96, 3), arc(ic, (s * .26, s * .06, s * .74, s * .62), 180, 360, s * .11))
    ic.paint(m, col)
    return ic


def duomo(w=300, h=170):
    """Milan cathedral facade at sunset: gable, six pinnacled buttresses, the
    forest of spires behind and the Madonnina on the tall central spire."""
    ic = Icon(w, h)
    cx, base = w / 2, h - 2
    gable = lambda x: 62 + abs(x - cx) * (34 / 110)
    # behind: spires of the nave and the central spire
    back = ic.mask()
    for i, x in enumerate(range(14, w - 10, 9)):
        top = 70 + (i * 37) % 22
        back = union(back, poly(ic, [(x - 2.6, 130), (x - 1.6, top + 7), (x, top), (x + 1.6, top + 7), (x + 2.6, 130)]))
    back = union(back, rrect(ic, 10, 118, w - 10, base, 1))
    back = union(back, poly(ic, [(cx - 17, 90), (cx - 10, 34), (cx - 3, 14), (cx, 6), (cx + 3, 14), (cx + 10, 34), (cx + 17, 90)]))
    ic.paint(back, (214, 160, 140), (120, 76, 76))
    ic.paint(ellipse(ic, cx - 2.6, 0, cx + 2.6, 7), (255, 226, 110), (240, 176, 40))
    # facade with the gable
    fac = poly(ic, [(38, base), (38, gable(38)), (cx, 62), (w - 38, gable(w - 38)), (w - 38, base)])
    # small spires along the gable
    for x in range(52, w - 46, 13):
        if abs(x - cx) < 6:
            continue
        g = gable(x)
        fac = union(fac, poly(ic, [(x - 2.2, g + 2), (x, g - 12), (x + 2.2, g + 2)]))
    ic.paint(fac, (252, 222, 190), (176, 120, 100))
    # six buttresses with tall pinnacles and statues
    for x, top in ((44, 50), (84, 40), (122, 30), (w - 122, 30), (w - 84, 40), (w - 44, 50)):
        bt = union(rrect(ic, x - 5, gable(x) - 4, x + 5, base, 1.5),
                   poly(ic, [(x - 4.4, gable(x) - 2), (x - 2.4, top + 8), (x, top), (x + 2.4, top + 8), (x + 4.4, gable(x) - 2)]))
        ic.paint(bt, (255, 238, 212), (196, 140, 112))
        ic.paint(ellipse(ic, x - 2, top - 5, x + 2, top + 1), (255, 236, 190))
    # windows (warm glow) and portals (dark)
    for x in (64, 103, w - 103, w - 64):
        ic.paint(rrect(ic, x - 5, 104, x + 5, 128, 5), (255, 206, 120), (236, 140, 70))
        ic.paint(rrect(ic, x - 7, 140, x + 7, base, 6), (110, 60, 52), (70, 36, 36))
    ic.paint(rrect(ic, cx - 9, 86, cx + 9, 120, 9), (255, 214, 130), (240, 150, 70))
    ic.paint(rrect(ic, cx - 12, 132, cx + 12, base, 11), (120, 66, 56), (70, 36, 36))
    shade(ic, union(back, fac), (70, 34, 50), 80, 0.86)
    return ic


PROPS = [
    ("Gear", gear_icon()), ("GearSmall", gear_icon(26)), ("Bag", bag_icon()), ("Speaker", speaker_icon()),
    ("Globe", globe_icon()), ("Info", info_icon()), ("Bright", bright_icon()), ("MicWhite", mic_white()),
    ("TrkSit", dog_sit_icon()), ("TrkPaw", B.paw(42, W, (214, 212, 224))), ("TrkRoll", rotate_icon()),
    ("TrkJump", dog_jump_icon()), ("TrkBark", bark_icon()), ("TrkSpin", rotate_icon(44, W, False)),
    ("TrkDead", dog_lie_icon()), ("Lock", lock_icon()), ("Duomo", duomo()), ("SunBig", sun_icon(52)),
    ("SunSmall", sun_icon()), ("MoonSmall", moon_icon()), ("CloudSmall", cloud_icon()), ("Wifi", wifi_icon()),
    ("WifiOff", wifi_icon(26, 20, (110, 108, 118))),
    ("BowlPinkBig", bowl_pink()), ("RedBall", red_ball()), ("Tub", tub(344, 132)), ("Bubble", bubble()),
    ("BubbleSmall", bubble(22)), ("Medkit", medkit()), ("GiftBig", gift()),
    ("Thought", thought()), ("IceBag", icebag()), ("Thermometer", thermometer()),
    ("HdrBowl", big(bowl_icon(), 46, 32)), ("HdrBall", big(ball_icon(), 40)), ("HdrPaw", big(paw_orange(), 38)),
    ("HdrMedic", big(medic_icon(), 40)), ("HdrHouse", big(house_icon(), 40)), ("HdrGift", big(gift_icon(), 40)), ("HdrDrop", B.drop(42)), ("HdrGamepad", gamepad_icon()), ("HdrTrophy", trophy_icon()),
    ("HdrBone", bone_icon()), ("HdrBars", bars_icon()), ("MicPink", mic_icon(26, 38)), ("CheckOn", check_box(30, True)),
    ("CheckOff", check_box(30, False)), ("Sparkle", sparkle()), ("SparkleSmall", sparkle(14)),
    ("ShopFront", big(shop_front(), 340, 264)), ("AccBow", acc_bow()), ("AccBandana", acc_bandana()), ("AccHat", acc_hat()),
    ("AccGlasses", acc_glasses()), ("AccCrown", acc_crown()),
    ("BeachBall", beach_ball()), ("BoneBig", bone(150, 100, -32, 150)), ("BoneA", bone(84, 36, 0)),
    ("BoneB", bone(80, 52, 28, 84)), ("BoneC", bone(80, 52, -24, 84)),
    ("MemoryCards", memory_cards()), ("TomatoBig", tomato_big()), ("Ribbon", ribbon()), ("Medal", medal()),
]


# ------------------------------------------------------------ v3.8 menu (mockup "Menu azioni")
MN = 52


def mn_food(s=MN, col=(244, 230, 222), col2=(222, 200, 190)):
    ic = Icon(s)
    k = s / 52
    # fork: three tines on a handle
    m = ic.mask()
    for x in (15, 20, 25):
        m = line(ic, [(x * k, 9 * k), (x * k, 20 * k)], 2.6 * k, m)
    m = union(m, rrect(ic, 13.5 * k, 18 * k, 26.5 * k, 25 * k, 5 * k), line(ic, [(20 * k, 24 * k), (20 * k, 44 * k)], 4.4 * k))
    # knife
    blade = poly(ic, [(32 * k, 8 * k), (39.5 * k, 14 * k), (39.5 * k, 28 * k), (33 * k, 28 * k)])
    m = union(m, blade, line(ic, [(36.2 * k, 27 * k), (36.2 * k, 44 * k)], 4.4 * k))
    ic.paint(m, col, col2)
    return ic


def mn_shower(s=MN, col=(128, 196, 244), col2=(84, 156, 226)):
    ic = Icon(s)
    k = s / 52
    head = union(arc(ic, (12 * k, 8 * k, 40 * k, 34 * k), 180, 360, 4 * k),
                 rrect(ic, 9 * k, 19 * k, 43 * k, 24 * k, 2.4 * k))
    pipe = line(ic, [(26 * k, 8 * k), (26 * k, 3 * k), (36 * k, 3 * k)], 3.4 * k)
    m = union(head, pipe)
    for row, xs in ((0, (14, 21, 28, 35, 42)), (1, (17.5, 24.5, 31.5, 38.5))):
        for x in xs:
            y = 30 * k + row * 9 * k
            m = union(m, poly(ic, B.drop_pts(x * k - 2 * k, y, 4.2 * k, 6.6 * k)))
    ic.paint(m, col, col2)
    return ic


def mn_vet(s=MN, col=(246, 150, 180), col2=(232, 104, 146)):
    ic = Icon(s)
    k = s / 52
    h = poly(ic, B.heart_pts(s / 2, s / 2 + 2 * k, s * 0.92))
    ic.paint(h, col, col2)
    pulse = line(ic, [(8 * k, 27 * k), (17 * k, 27 * k), (21 * k, 20 * k), (26 * k, 35 * k), (30 * k, 22 * k),
                      (33 * k, 27 * k), (44 * k, 27 * k)], 2.8 * k)
    ic.paint(mul(pulse, h), (255, 255, 255))
    gloss(ic, h, 50)
    return ic


def mn_gamepad(s=MN, col=(236, 234, 242), col2=(206, 204, 216)):
    ic = Icon(s, int(s * 0.72))
    w, h = ic.w, ic.h
    k = s / 52
    m = union(rrect(ic, 7 * k, 3 * k, w - 7 * k, h - 10 * k, 11 * k),
              ellipse(ic, 2 * k, 9 * k, 21 * k, h - 1), ellipse(ic, w - 21 * k, 9 * k, w - 2 * k, h - 1))
    ic.paint(m, col, col2)
    d = union(rrect(ic, 11 * k, 16 * k, 22 * k, 20 * k, 1.2), rrect(ic, 14.5 * k, 12.5 * k, 18.5 * k, 23.5 * k, 1.2))
    ic.paint(d, (58, 52, 74))
    for x, y in ((35, 14), (40, 19), (35, 24), (30, 19)):
        ic.paint(ellipse(ic, (x - 2.4) * k, (y - 2.4) * k, (x + 2.4) * k, (y + 2.4) * k), (58, 52, 74))
    return ic


def mn_moon(s=MN, col=(246, 170, 202), col2=(228, 120, 166)):
    ic = Icon(s)
    k = s / 52
    m = minus(ellipse(ic, 5 * k, 14 * k, 39 * k, 48 * k), ellipse(ic, 17 * k, 6 * k, 49 * k, 38 * k))
    ic.paint(m, col, col2)
    z = ic.mask()
    for (x, y, zs) in ((29, 16, 8.5), (40, 4, 10)):
        z = line(ic, [(x * k, y * k), ((x + zs) * k, y * k), (x * k, (y + zs) * k), ((x + zs) * k, (y + zs) * k)], 2.4 * k, z)
    ic.paint(z, col)
    return ic


def mn_tennis(s=MN):
    ic = Icon(s)
    k = s / 52
    m = ellipse(ic, 6 * k, 6 * k, 46 * k, 46 * k)
    ic.paint(m, (232, 250, 96), (190, 214, 40))
    seam = union(arc(ic, (-14 * k, 4 * k, 22 * k, 48 * k), -60, 60, 2.6 * k), arc(ic, (30 * k, 4 * k, 66 * k, 48 * k), 120, 240, 2.6 * k))
    ic.paint(mul(seam, m), (255, 255, 255))
    gloss(ic, m, 80)
    return ic


def mn_tree(s=MN):
    ic = Icon(s)
    k = s / 52
    ic.paint(rrect(ic, 23 * k, 30 * k, 29 * k, 48 * k, 2 * k), (196, 140, 96), (150, 100, 66))
    crown = union(ellipse(ic, 10 * k, 12 * k, 30 * k, 32 * k), ellipse(ic, 22 * k, 12 * k, 42 * k, 32 * k),
                  ellipse(ic, 15 * k, 3 * k, 37 * k, 25 * k), ellipse(ic, 14 * k, 18 * k, 38 * k, 37 * k))
    ic.paint(crown, (140, 226, 130), (70, 170, 90))
    gloss(ic, crown, 60)
    return ic


def mn_sunrise(s=MN):
    ic = Icon(s)
    k = s / 52
    c = s / 2
    m = ic.mask()
    for i in range(5):
        a = math.pi + (i + 1) * math.pi / 6
        m = line(ic, [(c + math.cos(a) * 17 * k, 32 * k + math.sin(a) * 17 * k),
                      (c + math.cos(a) * 23 * k, 32 * k + math.sin(a) * 23 * k)], 3 * k, m)
    ic.paint(m, (255, 206, 90))
    sun = minus(ellipse(ic, c - 12 * k, 20 * k, c + 12 * k, 44 * k), rrect(ic, 0, 33 * k, s, s, 0))
    ic.paint(sun, (255, 214, 100), (250, 150, 60))
    ic.paint(line(ic, [(6 * k, 37 * k), (46 * k, 37 * k)], 3.4 * k), (255, 170, 110))
    ic.paint(line(ic, [(14 * k, 44 * k), (38 * k, 44 * k)], 3.4 * k), (246, 140, 120))
    return ic


def hanger_icon(w=44, h=34, col=W):
    ic = Icon(w, h)
    c = w / 2
    m = arc(ic, (c - 5, 1.5, c + 5, 11.5), 180, 450, 2.4)
    m = line(ic, [(c, 11), (c, 14), (2.5, h - 5), (w - 2.5, h - 5), (c, 14)], 2.6, m)
    ic.paint(m, col, (214, 210, 226))
    return ic


MENU_PROPS = [
    ("MnFood", mn_food()), ("MnShower", mn_shower()), ("MnVet", mn_vet()), ("MnGamepad", mn_gamepad()),
    ("MnGear", gear_icon(50, (236, 234, 242))), ("MnMoon", mn_moon()), ("MnBall", mn_tennis()), ("MnTree", mn_tree()),
    ("MnTricks", B.star(46)), ("MnShop", bag_icon(48)), ("MnTrophy", big(trophy_icon(), 44, 50)),
    ("MnSunrise", mn_sunrise()),
    ("HdrHanger", hanger_icon()), ("PawHuge", B.paw(68)),
    ("MicPurple", mic_white(44, 64, (206, 176, 255), (168, 124, 240))), ("MicPurpleSmall", mic_white(26, 38, (200, 170, 255), (160, 118, 236))),
]
PROPS += MENU_PROPS
