#!/usr/bin/env python3
"""Cuts Pepita out of the user's mockups (v3.9 "render" sprites).

    python3 tools/render_lab/extract.py MOCKUP_DIR

For each pose: crop the screen circle from the mockup, upscale it 3x with
EDSR (OpenCV dnn_superres), remove the background with rembg (isnet), scale
to the 466 px display and keep the dog at the exact place it has in the
mockup. Writes tools/render_lab/sprites/<name>.png (RGBA, screen size crop)
and sprites/index.txt (name x y). Needs: rembg, opencv-contrib-python-headless<5,
the EDSR_x3.pb model (github.com/Saafke/EDSR_Tensorflow) in MODEL_DIR.
"""
import os
import sys

import cv2
import numpy as np
from PIL import Image
from rembg import new_session, remove

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "sprites")
SCREEN = 466

M8 = "05480_8c8a68c3.png"   # "Tutte le schermate e le funzionalita v3.3"
MD = "05480_da32b1a8.png"   # "Tutte le schermate v3.3" (eventi)
XS = [421, 591, 761, 931, 1100, 1268, 1437]
POSES = []
for i, n in enumerate(["normale", "felice", "curiosa", "affamata", "stanca", "allerta", "malata"]):
    POSES.append((n, M8, XS[i], 93, 82))
for i, n in enumerate(["mangia", "gioca", "passeggiata", "bagnetto", "veterinario", "bentornato", "regalo"]):
    POSES.append((n, M8, XS[i], 297, 82))
for i, n in enumerate(["seduta", "zampa", "rotola", "salta", "abbaia", "gira", "morto"]):
    POSES.append((n, M8, XS[i], 489, 82))
for x, n in ((761, "acc5"), (931, "acc6"), (1100, "acc7"), (1268, "acc8"), (1437, "acc4")):
    POSES.append((n, M8, x, 679, 82))
POSES.append(("levelup", M8, 1437, 882, 82))
POSES.append(("natale", MD, 1263, 875, 77))

# per pose: min area of a kept piece relative to the largest
KEEP = {}
# per pose: background model when isnet misses (u2net keeps the rug / the tub)
MODEL = {"stanca": "u2net", "bagnetto": "u2net"}
# per pose: rows below this screen y are dropped (the mockup's pill, ribbon or
# caption there is drawn by the firmware), with a soft 18 px fade above it
YCUT = {"bagnetto": 386, "levelup": 320, "natale": 404}
# per pose: below this screen y, near-black pixels (floor, frame) are dropped
DARK = {"stanca": 372, "levelup": 296}


def main():
    src = sys.argv[1]
    model = sys.argv[2] if len(sys.argv) > 2 else os.path.join(src, "..", "models")
    only = set(sys.argv[3:])
    os.makedirs(OUT, exist_ok=True)
    sr = cv2.dnn_superres.DnnSuperResImpl_create()
    sr.readModel(os.path.join(model, "EDSR_x3.pb"))
    sr.setModel("edsr", 3)
    sessions = {}
    idx = {}
    ip = os.path.join(OUT, "index.txt")
    if os.path.exists(ip):
        for l in open(ip):
            n, x, y = l.split()
            idx[n] = (int(x), int(y))
    for name, f, cx, cy, r in POSES:
        if only and name not in only:
            continue
        im = cv2.imread(os.path.join(src, f))
        crop = im[cy - r:cy + r, cx - r:cx + r]
        up = sr.upsample(crop)
        rgb = Image.fromarray(cv2.cvtColor(up, cv2.COLOR_BGR2RGB))
        mdl = MODEL.get(name, "isnet-general-use")
        if mdl not in sessions:
            sessions[mdl] = new_session(mdl)
        cut = remove(rgb, session=sessions[mdl], post_process_mask=True)
        cut = cut.resize((SCREEN, SCREEN), Image.LANCZOS)
        a = np.array(cut)
        alpha = a[:, :, 3]
        if name in YCUT:
            yc = YCUT[name]
            fade = np.clip((yc - np.arange(SCREEN)) / 18.0, 0, 1)[:, None]
            alpha = (alpha * fade).astype(np.uint8)
        if name in DARK:
            lum = a[:, :, :3].max(axis=2)
            rows = np.arange(SCREEN)[:, None] >= DARK[name]
            alpha = np.where(rows & (lum < 62), 0, alpha).astype(np.uint8)
        # keep the big pieces (dog + props touching it), drop floating marks
        n, lab, st, _ = cv2.connectedComponentsWithStats((alpha > 96).astype(np.uint8), 8)
        if n > 1:
            big = st[1:, cv2.CC_STAT_AREA].max()
            frac = KEEP.get(name, 0.12)
            keep = np.zeros_like(alpha, bool)
            for k in range(1, n):
                if st[k, cv2.CC_STAT_AREA] >= frac * big:
                    keep |= lab == k
            keep = cv2.dilate(keep.astype(np.uint8), np.ones((7, 7), np.uint8)) > 0
            alpha = np.where(keep, alpha, 0)
        alpha[alpha < 10] = 0
        # outside the round screen nothing exists
        yy, xx = np.mgrid[0:SCREEN, 0:SCREEN]
        alpha[(xx - SCREEN / 2) ** 2 + (yy - SCREEN / 2) ** 2 > (SCREEN / 2 - 2) ** 2] = 0
        a[:, :, 3] = alpha
        ys, xs = np.nonzero(alpha)
        x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
        Image.fromarray(a[y0:y1, x0:x1]).save(os.path.join(OUT, name + ".png"))
        idx[name] = (int(x0), int(y0))
        print(f"{name:12s} {x1 - x0}x{y1 - y0} at {x0},{y0}")
    with open(ip, "w") as fo:
        for n in sorted(idx):
            fo.write(f"{n} {idx[n][0]} {idx[n][1]}\n")


if __name__ == "__main__":
    main()
