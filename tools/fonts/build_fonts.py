#!/usr/bin/env python3
"""Builds the anti-aliased UI fonts (VLW, 8-bit alpha) used by the v3.7 pages.

    python3 tools/fonts/build_fonts.py

Writes assets/fonts/*.vlw. LovyanGFX/M5GFX draws VLW glyphs with real alpha
blending on the RGB565 canvas, so text looks smooth like in the mockups.

Sources (both free licences, see assets/fonts/LICENSES.txt):
  - Inter (OFL 1.1), Debian package fonts-inter;
  - DejaVu Serif Bold (Bitstream Vera licence), package fonts-dejavu-core.

Sizes were fitted to the text widths of the "Vita quotidiana" mockup on a
466 px screen.
"""
import os
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "assets", "fonts")
INTER = "/usr/share/fonts/opentype/inter/Inter-%s.otf"
SERIF = "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf"

TEXT = [chr(c) for c in range(0x20, 0x7F)] + list("°·×àèéìòóùÀÈÉÌÒÙ’–…€")
DIGITS = list(" 0123456789:.-")
HEAD = [c for c in TEXT if c.isalnum() or c in " !?.,:'’-°/+%"]   # big titles
NAME = [c for c in TEXT if c.isalnum() or c in " .-'’!"]   # pet names

# name, font file, pixel size, character set
FONTS = [
    ("head", INTER % "SemiBold", 34, HEAD),    # v3.8 scene titles, clock, pills
    ("title", INTER % "SemiBold", 28, TEXT),   # page titles ("Agenda")
    ("big", INTER % "SemiBold", 23, TEXT),     # "Ricorda:", "Acqua", "Lv.5"
    ("label", INTER % "SemiBold", 20, TEXT),   # tool names, "Trucchi fatti:"
    ("body", INTER % "Medium", 20, TEXT),      # list rows, laps, buttons
    ("small", INTER % "Medium", 17, TEXT),     # stats, percentages
    ("fact", INTER % "Medium", 16, TEXT),      # memory cards
    ("smallb", INTER % "SemiBold", 17, TEXT),  # "320 / 500 XP", "Carattere:"
    ("tiny", INTER % "Medium", 14, TEXT),      # tab captions
    ("digits", INTER % "Bold", 75, DIGITS),    # "02:16.2", "17:23"
    ("serif", SERIF, 31, NAME),
    ("lv", INTER % "SemiBold", 50, list(" Lv.0123456789")),   # v3.8 "Lv.5" on Progressi
    ("serifbig", SERIF, 46, list(" LevlUp!")),                # v3.8 arched "Level Up!"                # pet name on the Stato page
]


def glyph(font, ch):
    """(w, h, advance, dY, dX, bytes) for one character, origin on the baseline."""
    adv = int(round(font.getlength(ch)))
    if ch == " ":
        return 0, 0, adv, 0, 0, b""
    x0, y0, x1, y1 = font.getbbox(ch, anchor="ls")
    w, h = max(0, x1 - x0), max(0, y1 - y0)
    if w == 0 or h == 0:
        return 0, 0, adv, 0, 0, b""
    if w > 255:
        sys.exit("glyph too wide for VLW: %r" % ch)
    im = Image.new("L", (w, h), 0)
    ImageDraw.Draw(im).text((-x0, -y0), ch, font=font, fill=255, anchor="ls")
    return w, h, adv, -y0, x0, im.tobytes()


def build(name, path, size, chars):
    font = ImageFont.truetype(path, size)
    chars = sorted(set(chars), key=ord)
    glyphs = [(ord(c),) + glyph(font, c) for c in chars]
    ascent = -font.getbbox("d", anchor="ls")[1]
    descent = font.getbbox("p", anchor="ls")[3]
    out = bytearray(struct.pack(">6i", len(glyphs), 11, size, 0, ascent, descent))
    for code, w, h, adv, dy, dx, _ in glyphs:
        out += struct.pack(">7i", code, h, w, adv, dy, dx, 0)
    for g in glyphs:
        out += g[6]
    with open(os.path.join(OUT, name + ".vlw"), "wb") as f:
        f.write(out)
    return len(out)


def main():
    os.makedirs(OUT, exist_ok=True)
    total = 0
    for name, path, size, chars in FONTS:
        n = build(name, path, size, chars)
        total += n
        print("%-7s %3d px  %6d bytes" % (name, size, n))
    print("total %d bytes" % total)


if __name__ == "__main__":
    main()
