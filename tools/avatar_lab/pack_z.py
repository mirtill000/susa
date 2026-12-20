#!/usr/bin/env python3
"""Compresses assets/pepita.avp in place (v3.8): "AVPZ" + raw size (u32 LE) +
zlib stream of the original AVP3 pack. The firmware inflates it once into PSRAM
at boot (avatar.cpp). Running it on an already compressed pack does nothing.

    python3 tools/avatar_lab/pack_z.py
"""
import os
import struct
import zlib

PATH = os.path.join(os.path.dirname(__file__), "..", "..", "assets", "pepita.avp")


def load(path=PATH):
    """The plain AVP3 bytes, whatever the file holds."""
    d = open(path, "rb").read()
    if d[:4] == b"AVPZ":
        return zlib.decompress(d[8:])
    return d


def main():
    raw = load()
    z = b"AVPZ" + struct.pack("<I", len(raw)) + zlib.compress(raw, 9)
    open(PATH, "wb").write(z)
    print("pepita.avp: %d -> %d bytes" % (len(raw), len(z)))


if __name__ == "__main__":
    main()
