#!/usr/bin/env python3
"""Render the pixel art in src/sprite_data.h to a PNG for quick visual checks.

    python3 tools/preview_sprites.py [out.png]

Needs Pillow (pip install pillow). Parses the C++ header directly, so the PNG
always matches what the firmware draws (minus procedural extras).
"""
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
SRC = (ROOT / "src" / "sprite_data.h").read_text()

palette = {k: int(v, 16) for k, v in re.findall(r"\{'(.)',\s*0x([0-9A-Fa-f]{6})\}", SRC)}


def rows(name):
    m = re.search(r"%s\[\]\s*=\s*\{(.*?)\};" % re.escape(name), SRC, re.S)
    return re.findall(r'"([^"]*)"', m.group(1))


def const(name):
    return int(re.search(r"\b%s = (\d+)" % name, SRC).group(1))


def paint(img, data, ox, oy, s):
    d = ImageDraw.Draw(img)
    for y, row in enumerate(data):
        for x, ch in enumerate(row):
            if ch == ".":
                continue
            c = palette[ch]
            d.rectangle([ox + x * s, oy + y * s, ox + x * s + s - 1, oy + y * s + s - 1],
                        fill=((c >> 16) & 255, (c >> 8) & 255, c & 255))


def check(name, data):
    widths = {len(r) for r in data}
    if len(widths) != 1:
        bad = [(i, len(r)) for i, r in enumerate(data) if len(r) != max(widths)]
        sys.exit(f"{name}: rows of different length {bad}")
    unknown = {ch for r in data for ch in r} - set(palette) - {"."}
    if unknown:
        sys.exit(f"{name}: unknown palette keys {unknown}")


S = 8
sit, sleep, run, run2 = rows("kSitRows"), rows("kSleepRows"), rows("kRunRows"), rows("kRun2Rows")
for n, d in (("kSitRows", sit), ("kSleepRows", sleep), ("kRunRows", run)):
    check(n, d)
eyes = [("Open", "kEyeOpenL", "kEyeOpenR"), ("Happy", "kEyeHappyL", "kEyeHappyR"),
        ("Closed", "kEyeClosedL", "kEyeClosedR"), ("Big", "kEyeBigL", "kEyeBigR"), ("Sad", "kEyeSadL", "kEyeSadR")]
mouths = ["kMouthTongue", "kMouthSmile", "kMouthOpen", "kMouthFlat", "kMouthOpen"]
elx, erx, ey = const("kEyeLX"), const("kEyeRX"), const("kEyeY")
mx, my = const("kMouthX"), const("kMouthY")

img = Image.new("RGB", (5 * 34 * S + 20, 2 * 34 * S + 30 * S), (0, 0, 0))
for i, (label, l, r) in enumerate(eyes):
    ox = 10 + i * 34 * S
    paint(img, sit, ox, 10, S)
    paint(img, rows(l), ox + elx * S, 10 + ey * S, S)
    paint(img, rows(r), ox + erx * S, 10 + ey * S, S)
    paint(img, rows(mouths[i]), ox + mx * S, 10 + my * S, S)
paint(img, sleep, 10, 10 + 34 * S, S)
paint(img, run, 10 + 40 * S, 10 + 34 * S, S)
paint(img, run2, 10 + 80 * S, 10 + 34 * S, S)
out = sys.argv[1] if len(sys.argv) > 1 else "sprites_preview.png"
img.save(out)
print("wrote", out)
