#!/usr/bin/env python3
"""Santa hat of the mockup's "Evento" screen, cut from sprites/natale.png.

    python3 tools/render_lab/santa.py

On the home Pepita keeps her whole body (and the rug): only the hat of the
event close-up goes on her head (rnd "santa", drawn scaled by the firmware).
The brim's lower edge is found column by column (red / white from the top),
smoothed against a 4th-degree fit, and the fur just under it is dropped.
"""
import os

import numpy as np
from PIL import Image
from scipy.ndimage import median_filter

HERE = os.path.dirname(os.path.abspath(__file__))
SPR = os.path.join(HERE, "sprites")
LEFT = 48      # the brim starts here (sprite x); left of it is the ear
FLAP = 262     # right of this the hat ends in its red flap, not the white brim
# eyes and nose (screen px) in the close-up and in the home pose "normale":
# the hat is moved onto her head by the similarity that maps one onto the other
NATALE_FACE = [(194.9, 231.9), (271.6, 243.4), (237.6, 257.8)]
NORMALE_FACE = [(210.3, 194.7), (263.6, 188.3), (242.0, 203.9)]


def main():
    idx = {l.split()[0]: tuple(map(int, l.split()[1:])) for l in open(os.path.join(SPR, "index.txt"))}
    x0, y0 = idx["natale"]
    a = np.array(Image.open(os.path.join(SPR, "natale.png")).convert("RGBA")).astype(int)
    h, w = a.shape[:2]
    r, g, b, al = a[..., 0], a[..., 1], a[..., 2], a[..., 3]
    red = (r > g + 35) & (np.abs(g - b) < 40)
    white = (r > 170) & (g > 165) & (b > 155) & (np.abs(r - b) < 45)
    hat = red | white

    edge = np.full(w, -1)
    for x in range(w):
        seen, miss, last = False, 0, -1
        for y in range(h):
            if al[y, x] < 8:
                if seen:
                    break
                continue
            if hat[y, x]:
                seen, miss, last = True, 0, y
            elif seen:
                miss += 1
                if miss > 2:
                    break
        edge[x] = last

    xs = np.arange(w)
    ok = (edge > 0) & (xs >= LEFT)
    fit = np.polyval(np.polyfit(xs[ok], edge[ok].astype(float), 4), xs)
    med = median_filter(np.where(ok, edge, 0), size=9)
    cut = np.where(ok, np.clip(med, fit - 8, fit + 3), -1)

    ys = np.arange(h)[:, None]
    m = np.clip((cut[None, :] + 1.5 - ys) / 2.0, 0, 1)         # 2 px feather
    m[:, xs < LEFT] = 0
    near = ys > cut[None, :] - 7
    m[near & ~hat] = 0
    m[(ys > cut[None, :] - 14) & ~white & (xs[None, :] < FLAP) & (xs[None, :] > 40)] = 0

    import cv2
    al = al * m
    pm = np.zeros((466, 466, 4), np.float32)              # premultiplied, screen coords
    pm[y0:y0 + h, x0:x0 + w, :3] = a[..., :3] * (al[..., None] / 255.0)
    pm[y0:y0 + h, x0:x0 + w, 3] = al
    M, _ = cv2.estimateAffinePartial2D(np.float32(NATALE_FACE), np.float32(NORMALE_FACE))
    pm = cv2.warpAffine(pm, M, (466, 466), flags=cv2.INTER_AREA)
    A = pm[..., 3]
    rgb = np.where(A[..., None] > 0.5, pm[..., :3] * 255.0 / np.maximum(A[..., None], 1e-3), 0)
    a = np.dstack([np.clip(rgb, 0, 255), np.clip(A, 0, 255)]).astype(np.uint8)
    a[..., 3][a[..., 3] < 10] = 0
    yy, xx = np.nonzero(a[..., 3] > 8)
    c = a[yy.min():yy.max() + 1, xx.min():xx.max() + 1]
    Image.fromarray(c).save(os.path.join(SPR, "santa.png"))
    idx["santa"] = (int(xx.min()), int(yy.min()))
    with open(os.path.join(SPR, "index.txt"), "w") as f:
        for n in sorted(idx):
            f.write(f"{n} {idx[n][0]} {idx[n][1]}\n")
    print("santa", c.shape[1], "x", c.shape[0], "at", idx["santa"])


if __name__ == "__main__":
    main()
