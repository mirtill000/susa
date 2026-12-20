#!/usr/bin/env python3
"""Builds assets/renders.bin: Pepita's static renders + the animations of the manifest.

    python3 tools/asset_pipeline/build.py

Inputs
  tools/render_lab/sprites/*.png + index.txt   static renders (mockup poses, at their screen place)
  assets_manifest.json                         animations with status "ready"
  assets_src/pepita/<id>/<id>_<n>.png          their frames (from extract.py)
  assets_src/pepita/<id>/frames.json           cell size and frame offsets

Format "RND1" (little endian)
  0   char[4] "RND1"
  4   u16 sprite count N
  6   u16 animation count A            (0 in packs older than 3.10)
  8   N x 32-byte sprite entries:
        char name[12] (NUL padded), i16 x, i16 y, u16 w, u16 h,
        u32 offset, u32 size, u16 colours, u16 pad
      static render: x, y = top-left on the 466 px screen
      animation frame "<id>.<n>": x, y = top-left inside the animation cell
  8+32N  A x 24-byte animation entries:
        char name[12], u16 first sprite, u16 frames, u16 cell w, u16 cell h,
        u8 fps, u8 flags (bit 0: loop), u16 pad
  then the sprite data: palette (colours x RGBA) + zlib(palette indices, w*h)

Each sprite has its own 256-colour palette (libimagequant, else PIL), so a
frame costs ~1 byte/px in PSRAM while drawn and ~0.3 byte/px in flash.
"""
import json
import os
import struct
import zlib

from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RENDERS = os.path.join(ROOT, "tools", "render_lab", "sprites")
OUT = os.path.join(ROOT, "assets", "renders.bin")


def quantize(im):
    try:
        import imagequant
        return imagequant.quantize_pil_image(im, dithering_level=1.0, max_colors=256)
    except ImportError:
        return im.quantize(256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.FLOYDSTEINBERG)


def encode(im):
    q = quantize(im)
    ncol = len(q.getpalette()[:768]) // 3
    # the palette alpha is read back from an RGBA conversion (imagequant keeps it there)
    back = q.convert("RGBA")
    seen = {}
    for p, c in zip(q.getdata(), back.getdata()):
        seen.setdefault(p, c)
    rgba = b"".join(bytes(seen.get(i, (0, 0, 0, 0))) for i in range(ncol))
    return ncol, rgba + zlib.compress(bytes(q.getdata()), 9)


def main():
    sprites = []   # (name, x, y, image)
    for l in open(os.path.join(RENDERS, "index.txt")):
        n, x, y = l.split()
        sprites.append((n, int(x), int(y), Image.open(os.path.join(RENDERS, n + ".png")).convert("RGBA")))
    sprites.sort(key=lambda s: s[0])
    anims = []
    man = json.load(open(os.path.join(ROOT, "assets_manifest.json")))
    for an in man["pepita"]["animations"]:
        if an["status"] != "ready":
            continue
        d = os.path.join(ROOT, "assets_src", "pepita", an["id"])
        fr = json.load(open(os.path.join(d, "frames.json")))
        if len(an["id"]) > 9:
            raise SystemExit(f"animation id {an['id']!r}: at most 9 characters")
        first = len(sprites)
        for i, f in enumerate(fr["frames"]):
            sprites.append((f"{an['id']}.{i}", f["x"], f["y"], Image.open(os.path.join(d, f"{an['id']}_{i}.png")).convert("RGBA")))
        anims.append((an["id"], first, len(fr["frames"]), fr["cell"][0], fr["cell"][1], an["fps"], 1 if an["loop"] else 0))

    head = b"RND1" + struct.pack("<HH", len(sprites), len(anims))
    base = len(head) + 32 * len(sprites) + 24 * len(anims)
    entries, body = b"", b""
    for n, x, y, im in sprites:
        ncol, data = encode(im)
        entries += struct.pack("<12shhHHIIHH", n.encode()[:11], x, y, im.width, im.height, base + len(body), len(data), ncol, 0)
        body += data
        print(f"{n:12s} {im.width:3d}x{im.height:<3d} {len(data) // 1024:3d} KB")
    table = b"".join(struct.pack("<12sHHHHBBH", n.encode()[:11], first, cnt, cw, ch, fps, flags, 0)
                     for n, first, cnt, cw, ch, fps, flags in anims)
    with open(OUT, "wb") as f:
        f.write(head + entries + table + body)
    for a in anims:
        print(f"animation {a[0]}: {a[2]} frames, cell {a[3]}x{a[4]}, {a[5]} fps, {'loop' if a[6] else 'one-shot'}")
    print("renders.bin", (base + len(body)) // 1024, "KB")


if __name__ == "__main__":
    main()
