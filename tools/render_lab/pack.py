#!/usr/bin/env python3
"""Packs the mockup renders of Pepita (sprites/*.png) into assets/renders.bin.

    python3 tools/render_lab/pack.py

Format "RND1": u16 count, then per sprite a 32-byte entry
  name[12] (NUL padded), i16 x, i16 y (top-left on the 466 px screen),
  u16 w, u16 h, u32 offset, u32 size, u16 colours, u16 pad
and at `offset` the palette (colours x RGBA) followed by the zlib-compressed
palette indices (w*h bytes). Each sprite has its own 256-colour palette
(libimagequant when available, else PIL), so the fur keeps its shading.
"""
import os
import struct
import zlib

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SPR = os.path.join(HERE, "sprites")
OUT = os.path.join(HERE, "..", "..", "assets", "renders.bin")


def quantize(im):
    try:
        import imagequant
        return imagequant.quantize_pil_image(im, dithering_level=1.0, max_colors=256)
    except ImportError:
        return im.quantize(256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.FLOYDSTEINBERG)


def main():
    idx = {}
    for l in open(os.path.join(SPR, "index.txt")):
        n, x, y = l.split()
        idx[n] = (int(x), int(y))
    names = sorted(idx)
    head = b"RND1" + struct.pack("<HH", len(names), 0)
    body = b""
    base = len(head) + 32 * len(names)
    entries = b""
    for n in names:
        im = Image.open(os.path.join(SPR, n + ".png")).convert("RGBA")
        q = quantize(im)
        pal = q.getpalette()[:768]
        trns = q.info.get("transparency", b"")
        ncol = len(pal) // 3
        rgba = bytearray()
        for i in range(ncol):
            a = trns[i] if isinstance(trns, (bytes, bytearray)) and i < len(trns) else 255
            rgba += bytes(pal[i * 3:i * 3 + 3]) + bytes([a])
        # imagequant keeps alpha in the palette: read it back from an RGBA conversion
        if not trns:
            back = q.convert("RGBA")
            seen = {}
            for p, c in zip(q.getdata(), back.getdata()):
                seen.setdefault(p, c)
            rgba = bytearray()
            for i in range(ncol):
                c = seen.get(i, (0, 0, 0, 0))
                rgba += bytes(c)
        data = bytes(rgba) + zlib.compress(bytes(q.getdata()), 9)
        x, y = idx[n]
        entries += struct.pack("<12shhHHIIHH", n.encode()[:11], x, y, im.width, im.height,
                               base + len(body), len(data), ncol, 0)
        body += data
        print(f"{n:12s} {im.width}x{im.height} {ncol} col {len(data) // 1024} KB")
    with open(OUT, "wb") as f:
        f.write(head + entries + body)
    print("renders.bin", (len(head) + len(entries) + len(body)) // 1024, "KB")


if __name__ == "__main__":
    main()
