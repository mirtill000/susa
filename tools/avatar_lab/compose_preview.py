"""Composes layers from out/layer_*.png like the watch does (for a quick look)."""
import os, sys
from PIL import Image
D = os.path.join(os.path.dirname(__file__), "out")
import struct
pack = open(os.path.join(os.path.dirname(__file__), "..", "..", "assets", "pepita.avp"), "rb").read()
n = struct.unpack_from("<4sHH", pack)[1]
meta = {}
for i in range(n):
    name, ox, oy, w, h, off = struct.unpack_from("<20shhHHI", pack, 8 + i * 32)
    meta[name.rstrip(b"\0").decode()] = (ox, oy)
def comp(names, size=(256, 256), pad=60, bg=(0, 0, 0)):
    im = Image.new("RGBA", (size[0] + 2 * pad, size[1] + 2 * pad), bg + (255,))
    for nm in names:
        L = Image.open(os.path.join(D, f"layer_{nm}.png"))
        ox, oy = meta[nm]
        im.alpha_composite(L, (ox + pad, oy + pad))
    return im.convert("RGB")
sets = [
 ["sit_tail1", "sit_body", "sit_ears", "sit_head", "eye_open", "mouth_tongue"],
 ["sit_tail0", "sit_bodypaw", "sit_ears", "sit_head", "eye_happy", "mouth_smile", "acc2n"],
 ["sit_tail2", "sit_body", "acc3n", "sit_ears", "sit_head", "eye_big", "mouth_open", "crown"],
 ["sit_body", "acc7n", "sit_ears", "sit_head", "eye_sad", "mouth_flat", "acc4h", "acc4e"],
 ["sit_body", "acc8n", "sit_ears", "sit_head", "eye_closed", "mouth_smile", "acc8h"],
 ["sit_body", "acc1n", "sit_ears", "sit_head", "eye_open", "mouth_smile", "acc5h"],
 ["sit_body", "sit_ears", "sit_head", "eye_happy", "mouth_tongue", "acc6h"],
]
row = [comp(s) for s in sets]
runs = [comp([f"run{i}"], (288, 192)) for i in range(4)] + [comp(["sleep"], (288, 144))]
W = sum(r.width for r in row[:4])
sheet = Image.new("RGB", (max(W, sum(r.width for r in runs[:3])), row[0].height * 2 + runs[0].height * 2), (30, 30, 30))
x = 0
for i, r in enumerate(row):
    sheet.paste(r, ((i % 4) * r.width, (i // 4) * r.height))
y0 = row[0].height * 2
for i, r in enumerate(runs):
    sheet.paste(r, ((i % 3) * r.width, y0 + (i // 3) * r.height))
sheet.save(sys.argv[1] if len(sys.argv) > 1 else os.path.join(D, "compose.png"))
