#!/usr/bin/env python3
"""Cuts the animation frames of Pepita out of the asset-pack boards.

    python3 tools/asset_pipeline/extract.py MODEL_DIR [animation ids...]

Reads assets_manifest.json. For every animation with status "ready" (or the
ids given on the command line) it takes the `band` of its source board (the
row of the sprite sheet), finds the frames as separate blobs on the board's
dark background, and for each frame:

  1. crops it with a margin and upscales it x3 with EDSR (OpenCV dnn_superres),
  2. removes the background -> RGBA: "dark" matte (default; the boards' flat
     dark background, distance from its colour + filled holes + un-mixed
     edges) or rembg (isnet-general-use) with "matte": "rembg",
  3. drops the pieces that are not the dog (sparkles, labels, stray fur bits).

The frames of one animation keep their relative position (the board's rows
are drawn on a common ground line), so they are placed in a common cell.

Outputs (originals, never overwritten by the firmware build):
  assets_src/pepita/<id>/<id>_<n>.png   one RGBA PNG per frame, cropped
  assets_src/pepita/<id>/frames.json    cell size + offset of every frame
  assets_src/pepita/<id>_sheet.png      regular grid sheet (frames x 1), RGBA

Needs (Python venv): rembg[cpu], opencv-contrib-python-headless<5, pillow,
numpy, and EDSR_x3.pb (github.com/Saafke/EDSR_Tensorflow) in MODEL_DIR.
"""
import json
import os
import sys

import cv2
import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MANIFEST = os.path.join(ROOT, "assets_manifest.json")
SR = 3          # EDSR factor: board frames (~80 px) -> ~240 px, the home size
MARGIN = 8      # board px around each blob


def blobs(board, band, frames, minh):
    """Frames of a sheet row: connected bright blobs, left to right."""
    x0, y0, x1, y1 = band
    b = board[y0:y1, x0:x1].astype(int)
    fg = (b.max(-1) > 85).astype(np.uint8)
    fg = cv2.morphologyEx(fg, cv2.MORPH_CLOSE, np.ones((5, 5), np.uint8))
    n, _, st, _ = cv2.connectedComponentsWithStats(fg, 8)
    out = [(st[i, 0] + x0, st[i, 1] + y0, st[i, 2], st[i, 3]) for i in range(1, n)
           if st[i, 3] >= minh and st[i, 4] > 300]
    out.sort()
    if len(out) != frames:
        raise SystemExit(f"band {band}: found {len(out)} frames, the manifest says {frames}")
    return out


def matte_dark(up):
    """Alpha for a sprite on the boards' dark, flat background: distance from the
    background colour, holes filled (eyes, nose), edges un-mixed from the dark."""
    border = np.concatenate([up[:4].reshape(-1, 3), up[-4:].reshape(-1, 3), up[:, :4].reshape(-1, 3), up[:, -4:].reshape(-1, 3)])
    bg = np.median(border, 0)
    f = up.astype(np.float32)
    diff = np.abs(f - bg).max(-1)
    hard = (diff > 48).astype(np.uint8)
    hard = cv2.morphologyEx(hard, cv2.MORPH_CLOSE, np.ones((9, 9), np.uint8))
    h, w = hard.shape
    flood = hard.copy()
    mask = np.zeros((h + 2, w + 2), np.uint8)
    for (x, y) in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)):
        if flood[y, x] == 0:
            cv2.floodFill(flood, mask, (x, y), 2)
    solid = (flood != 2).astype(np.uint8)                       # holes filled
    inner = cv2.erode(solid, np.ones((5, 5), np.uint8))
    soft = np.clip((diff - 14) / 46.0, 0, 1)
    a = np.where(inner > 0, 1.0, np.where(cv2.dilate(solid, np.ones((5, 5), np.uint8)) > 0, soft, 0))
    a = cv2.GaussianBlur(a.astype(np.float32), (3, 3), 0) * (cv2.dilate(solid, np.ones((5, 5), np.uint8)) > 0)
    # un-mix the dark background from the edge pixels
    rgb = (f - (1 - a[..., None]) * bg) / np.maximum(a[..., None], 0.05)
    out = np.dstack([np.clip(rgb, 0, 255), a * 255]).astype(np.uint8)
    return out


def cut(img, session, sr, matte="dark"):
    up = sr.upsample(cv2.cvtColor(img, cv2.COLOR_RGB2BGR))
    up = cv2.cvtColor(up, cv2.COLOR_BGR2RGB)
    if matte == "dark":
        rgba = matte_dark(up)
    else:
        from rembg import remove
        rgba = np.array(remove(Image.fromarray(up), session=session).convert("RGBA"))
    al = rgba[..., 3]
    # keep the dog: the biggest piece and the ones close to it in size
    m = (al > 40).astype(np.uint8)
    n, lab, st, _ = cv2.connectedComponentsWithStats(cv2.dilate(m, np.ones((7, 7), np.uint8)), 8)
    if n > 2:
        big = st[1:, cv2.CC_STAT_AREA].max()
        keep = np.isin(lab, [i for i in range(1, n) if st[i, cv2.CC_STAT_AREA] >= big * 0.12])
        al[~keep] = 0
    al[al < 10] = 0
    rgba[..., 3] = al
    return rgba


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    model_dir = sys.argv[1]
    only = set(sys.argv[2:])
    man = json.load(open(MANIFEST))
    from rembg import new_session
    session = new_session("isnet-general-use")
    sr = cv2.dnn_superres.DnnSuperResImpl_create()
    sr.readModel(os.path.join(model_dir, f"EDSR_x{SR}.pb"))
    sr.setModel("edsr", SR)
    boards = {}
    for an in man["pepita"]["animations"]:
        if (only and an["id"] not in only) or (not only and an["status"] != "ready"):
            continue
        src = an["source"]
        if src["board"] not in boards:
            boards[src["board"]] = np.array(Image.open(os.path.join(ROOT, man["boards"][src["board"]]["file"])).convert("RGB"))
        board = boards[src["board"]]
        found = blobs(board, src["band"], an["frames"], src.get("min_h", 30))
        top = min(y for _, y, _, _ in found)
        out = os.path.join(ROOT, "assets_src", "pepita", an["id"])
        os.makedirs(out, exist_ok=True)
        frames = []
        for i, (x, y, w, h) in enumerate(found):
            cx0, cy0 = max(0, x - MARGIN), max(0, y - MARGIN)
            crop = board[cy0:y + h + MARGIN, cx0:x + w + MARGIN]
            rgba = cut(crop, session, sr, src.get("matte", "dark"))
            ys, xs = np.nonzero(rgba[..., 3])
            c = rgba[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
            Image.fromarray(c).save(os.path.join(out, f"{an['id']}_{i}.png"))
            # position in the row: horizontal centre of the blob, vertical as on the board
            fx = (xs.min() + xs.max()) / 2 - (x - cx0 + w / 2) * SR    # centre shift of the cut
            fy = (cy0 - top) * SR + ys.min()
            frames.append({"w": int(c.shape[1]), "h": int(c.shape[0]), "dx": float(fx), "y": int(fy)})
            print(f"{an['id']}_{i}: {c.shape[1]}x{c.shape[0]}")
        # common cell: every frame centred on the cell's axis, the row's ground kept
        y0 = min(f["y"] for f in frames)
        for f in frames:
            f["y"] -= y0
        half = max(f["w"] / 2 + abs(f["dx"]) for f in frames)
        cw = int(np.ceil(half * 2)) + 2
        ch = max(f["y"] + f["h"] for f in frames) + 1
        for f in frames:
            f["x"] = int(round(cw / 2 + f.pop("dx") - f["w"] / 2))
        sheet = Image.new("RGBA", (cw * len(frames), ch), (0, 0, 0, 0))
        for i, f in enumerate(frames):
            sheet.alpha_composite(Image.open(os.path.join(out, f"{an['id']}_{i}.png")), (i * cw + f["x"], f["y"]))
        sheet.save(os.path.join(ROOT, "assets_src", "pepita", f"{an['id']}_sheet.png"))
        json.dump({"id": an["id"], "cell": [cw, ch], "frames": frames}, open(os.path.join(out, "frames.json"), "w"), indent=1)
        print(f"{an['id']}: {len(frames)} frames, cell {cw}x{ch}")


if __name__ == "__main__":
    main()
