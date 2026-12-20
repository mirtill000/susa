#!/usr/bin/env python3
"""Backgrounds for the gallery firmware: backgrounds/catalog.json -> assets/backgrounds.bin

Each background is a full-screen image of a set (a zip folder copied as-is in
backgrounds/<set>/), stored as a JPEG decoded on the watch when it is shown.

assets/backgrounds.bin ("BGS1", little endian):
  char magic[4] "BGS1", u16 count, u16 pad
  count x 64 B: char id[16], char name[32] (UTF-8, NUL padded),
                u32 offset, u32 size (JPEG), i16 ground_y, u16 width, u16 height, u16 pad
  JPEG data
Run with the project's Python (PIL): python tools/anim_gallery/pack_bg.py
"""
import io
import json
import os
import struct

from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
CAT = os.path.join(ROOT, "backgrounds", "catalog.json")
OUT = os.path.join(ROOT, "assets", "backgrounds.bin")
W = H = 466


def fixed(s, n):
    b = s.encode("utf-8")[:n - 1]
    return b + b"\0" * (n - len(b))


def main():
    cat = json.load(open(CAT))
    q = cat.get("qualita", 85)
    entries, blobs = [], []
    for s in cat["sfondi"]:
        im = Image.open(os.path.join(ROOT, "backgrounds", s["set"], s["file"])).convert("RGB")
        if im.size != (W, H):   # cover the round panel, centred
            k = max(W / im.width, H / im.height)
            im = im.resize((round(im.width * k), round(im.height * k)), Image.LANCZOS)
            l, t = (im.width - W) // 2, (im.height - H) // 2
            im = im.crop((l, t, l + W, t + H))
        buf = io.BytesIO()
        im.save(buf, "JPEG", quality=s.get("qualita", q), optimize=True)   # baseline: what the watch decodes
        blobs.append(buf.getvalue())
        entries.append(s)
        print(f"{s['id']:16s} {s['nome']:22s} {len(blobs[-1]) // 1024:4d} KB")
    head = b"BGS1" + struct.pack("<HH", len(entries), 0)
    base = len(head) + 64 * len(entries)
    table, body = b"", b""
    for s, data in zip(entries, blobs):
        table += (fixed(s["id"], 16) + fixed(s["nome"], 32) +
                  struct.pack("<IIhHHH", base + len(body), len(data), s.get("terra_y", cat.get("terra_y", 378)), W, H, 0))
        body += data
    with open(OUT, "wb") as f:
        f.write(head + table + body)
    print(f"backgrounds.bin {(base + len(body)) // 1024} KB, {len(entries)} backgrounds")


if __name__ == "__main__":
    main()
