#!/usr/bin/env python3
"""Packs the animation catalog into assets/gallery.bin for the gallery firmware.

    python3 tools/anim_gallery/pack.py

Reads animations/catalog.json (the list, in display order) and, for every
animation whose "stato" is "pronta", the folder given in "cartella" exactly as
it comes from the zip: assets_manifest.json (fps, loop, frame size) and
individual/*.png (frames, sorted by name). Animations still "da creare" are
packed as placeholders (name, plan, description, no frames).

Format "GAL1" (little endian)
  0    char[4] "GAL1", u16 animations A, u16 frames F
  8    A x 256-byte entries:
         char id[16], char name[40], char group[16], char desc[160]  (UTF-8, NUL padded)
         u16 first frame, u16 frames (0 = placeholder), u16 cell w, u16 cell h,
         u16 planned frames, u8 fps, u8 flags (1 loop, 2 ready), u8 priority,
         u8 loop_from (intro once, then loop from this 0-based frame; 0 = whole loop), u8 pad[10]
  8+256A  F x 20-byte frames:
         i16 x, i16 y (top-left inside the cell), u16 w, u16 h,
         u32 offset, u32 size, u16 colours, u16 pad
  data: palette (colours x RGBA) + zlib(palette indices), one per frame.
Frames are cropped to their visible pixels and keep their place in the cell,
so the registration of the zip is preserved exactly.
"""
import glob
import json
import os
import struct
import zlib

from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "assets", "gallery.bin")


def quantize(im):
    try:
        import imagequant
        return imagequant.quantize_pil_image(im, dithering_level=1.0, max_colors=256)
    except ImportError:
        return im.quantize(256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.FLOYDSTEINBERG)


def encode(im):
    q = quantize(im)
    ncol = len(q.getpalette()[:768]) // 3
    idx = q.tobytes()
    back = q.convert("RGBA").tobytes()   # palette alpha as imagequant left it
    seen = {}
    for i, p in enumerate(idx):
        if p not in seen:
            seen[p] = back[i * 4:i * 4 + 4]
            if len(seen) == ncol:
                break
    pal = b"".join(seen.get(i, b"\0\0\0\0") for i in range(ncol))
    return ncol, pal + zlib.compress(idx, 9)


def defringe(im, band=3):
    """For frames cut from a white background by flood fill: the 1-3 px rim
    left around the outline takes the colour of the fur just inside, and its
    outermost pixel is softened. Only the packed copy changes, never the zip."""
    import cv2
    import numpy as np
    a = np.array(im).astype(np.float32)
    rgb, al = a[..., :3], a[..., 3] / 255.0
    solid = (al > 0.05).astype(np.uint8)
    dist = cv2.distanceTransform(solid, cv2.DIST_L2, 3)
    rim = (dist > 0) & (dist <= band)
    inner = (dist > band + 0.5).astype(np.float32)
    num = cv2.blur(rgb * inner[..., None], (9, 9))
    den = cv2.blur(inner, (9, 9))[..., None]
    fill = np.where(den > 1e-3, num / np.maximum(den, 1e-3), rgb)
    rgb[rim] = fill[rim]
    al[(dist > 0) & (dist <= 1)] *= 0.55
    return Image.fromarray(np.dstack([np.clip(rgb, 0, 255), al * 255]).astype(np.uint8), "RGBA")


def drop_white_bg(im, thr=250):
    """Leftover patches of a white background (trapped between ears, back and
    tail): near-pure white regions that touch the transparent area are cleared.
    The fur's whites are cream (< 250) and stay. Packed copy only."""
    import cv2
    import numpy as np
    a = np.array(im).astype(np.int32)
    al = a[..., 3]
    clear = (al < 10).astype(np.uint8)
    white = ((a[..., :3].min(-1) >= thr) & (al >= 10)).astype(np.uint8)
    _, lab = cv2.connectedComponents(white, connectivity=8)
    touch = cv2.dilate(clear, np.ones((3, 3), np.uint8)) > 0
    ids = np.unique(lab[touch & (white > 0)])
    a[..., 3][np.isin(lab, ids[ids > 0])] = 0
    return Image.fromarray(a.astype(np.uint8), "RGBA")


def close_holes(im, edge=2):
    """For frames whose black parts (pupils, nose) were keyed out as background:
    transparent pockets fully enclosed by the body are made opaque again, in the
    near-black they had. The outer outline is never touched. Packed copy only."""
    import cv2
    import numpy as np
    from scipy import ndimage
    a = np.array(im).astype(np.int32)
    al = a[..., 3]
    solid = al > 16
    filled = ndimage.binary_fill_holes(solid)
    holes = filled & ~solid
    ring = cv2.dilate(holes.astype(np.uint8), np.ones((3, 3), np.uint8)) > 0
    dist = cv2.distanceTransform(filled.astype(np.uint8), cv2.DIST_L2, 3)
    fix = (holes | (ring & (al < 255)) | (al < 255)) & (dist > edge)   # also see-through specks inside
    k = al[fix, None] / 255.0                      # blend what is left over a warm black
    a[..., :3][fix] = (a[..., :3][fix] * k + np.array([22, 14, 12]) * (1 - k)).astype(np.int32)
    a[..., 3][fix] = 255
    lab, n = ndimage.label(a[..., 3] > 0)          # stray specks around the outline
    if n > 1:
        sizes = ndimage.sum(np.ones_like(lab), lab, range(1, n + 1))
        a[..., 3][np.isin(lab, 1 + np.nonzero(sizes < 200)[0])] = 0
    return Image.fromarray(a.astype(np.uint8), "RGBA")


def drop_specks(im, min_px=200):
    """Removes small pieces not attached to the dog: specks around the outline
    and decorations baked in by mistake (a "z" over a sleeping head). Packed copy only."""
    import numpy as np
    from scipy import ndimage
    import cv2
    a = np.array(im)
    lab, n = ndimage.label(a[..., 3] > 0)
    if n > 1:
        sizes = ndimage.sum(np.ones_like(lab), lab, range(1, n + 1))
        a[..., 3][np.isin(lab, 1 + np.nonzero(sizes < min_px)[0])] = 0
    # thin drawings touching the outline (the "z"): what an opening removes, kept
    # only when it spans at least 8x8 px, so the fur's 1-2 px edge lines stay
    solid = (a[..., 3] > 40).astype(np.uint8)
    k = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (7, 7))
    body = cv2.dilate(cv2.morphologyEx(solid, cv2.MORPH_OPEN, k), np.ones((3, 3), np.uint8))
    lab, n = ndimage.label((a[..., 3] > 0) & (body == 0), structure=np.ones((3, 3)))
    for sl, i in zip(ndimage.find_objects(lab), range(1, n + 1)):
        if sl[0].stop - sl[0].start >= 8 and sl[1].stop - sl[1].start >= 8:
            a[..., 3][lab == i] = 0
    return Image.fromarray(a, "RGBA")


def align_offsets(files, rect):
    """Per-frame shift that keeps a still object (bowl, paws) where it is in a
    reference frame: `rect` = [x0, y0, x1, y1] around it in frame 1, or
    [x0, y0, x1, y1, ref] for 1-based frame `ref`. It is found in every frame by
    template matching; frames where it is not recognisable (score < 0.8, e.g. the
    dog still standing) take the shift of the nearest frame where it is.
    Only the frame offsets change, the pixels are not resampled."""
    import cv2
    import numpy as np

    def rgb(f):
        im = Image.open(f).convert("RGBA")
        bg = Image.new("RGBA", im.size, (0, 0, 0, 255))
        bg.alpha_composite(im)
        return np.array(bg.convert("RGB")).astype(np.float32)

    x0, y0, x1, y1 = rect[:4]
    ref = rect[4] - 1 if len(rect) > 4 else 0
    tpl = rgb(files[ref])[y0:y1, x0:x1]
    found = []
    for f in files:
        r = cv2.matchTemplate(rgb(f), tpl, cv2.TM_CCOEFF_NORMED)
        _, score, _, (x, y) = cv2.minMaxLoc(r)
        found.append((x0 - x, y0 - y) if score >= 0.8 else None)
    good = [i for i, v in enumerate(found) if v is not None]
    return [v if v is not None else found[min(good, key=lambda g: abs(g - i))] for i, v in enumerate(found)]


def drop_far(im, max_dist=30):
    """Drops pieces lying farther than `max_dist` px from the dog (bits of a
    decoration cut by the frame edge), keeping marks drawn next to it. Packed copy only."""
    import cv2
    import numpy as np
    from scipy import ndimage
    a = np.array(im)
    lab, n = ndimage.label(a[..., 3] > 0)
    if n > 1:
        sizes = ndimage.sum(np.ones_like(lab), lab, range(1, n + 1))
        main = lab == (np.argmax(sizes) + 1)
        dist = cv2.distanceTransform((~main).astype(np.uint8), cv2.DIST_L2, 3)
        for i in range(1, n + 1):
            m = lab == i
            if dist[m].min() > max_dist:
                a[..., 3][m] = 0
    return Image.fromarray(a, "RGBA")


def fixed(s, n):
    b = s.encode("utf-8")[:n - 1]
    return b + b"\0" * (n - len(b))


def write_list(cat):
    """docs/ANIMAZIONI.md: the list to create, from the catalog."""
    sp = cat["spec"]
    L = ["# Animazioni di Pepita - elenco e specifiche", "",
         "Generato da `animations/catalog.json` con `python3 tools/anim_gallery/pack.py`.", "",
         "Stato: **pronta** = nello zip e nel firmware galleria; **da creare** = segnaposto nella galleria.",
         "Priorità: 1 = serve subito (Home, cure base, trucchi principali), 2 = poi, 3 = extra.", "",
         "## Specifiche comuni (per ogni zip)", "",
         f"- Frame {sp['frame_size_px'][0]}×{sp['frame_size_px'][1]} px, {sp['format']}.",
         f"- Linea di terra fissa: le zampe appoggiate stanno a y = {sp['ground_line_y']} px in ogni frame."]
    L += [f"- {r}" for r in sp["rules"]]
    L += ["", "## Elenco", "",
          "| # | id (nome file) | Animazione | Gruppo | Priorità | Frame | fps | Tipo | Vista | Cosa succede | Stato |",
          "|---|---|---|---|---|---|---|---|---|---|---|"]
    for i, a in enumerate(cat["animations"], 1):
        L.append(f"| {i} | `{a['id']}` | {a['nome']} | {a['gruppo']} | {a['priorita']} | {a['frames']} | {a['fps']} | "
                 f"{'loop' if a['loop'] else 'una volta'} | {a['vista']} | {a['descrizione']} | **{a['stato']}** |")
    L += ["", "## Come consegnarle", "",
          "Uno zip per animazione, con la stessa struttura di quello di `corri`:", "", "```",
          "individual/pepita_<id>_01.png ... _NN.png",
          "spritesheets/pepita_<id>_<colonne>x<righe>.png   (facoltativo)",
          "assets_manifest.json o manifest.json   (frame, dimensione, fps consigliati, loop)", "```", "",
          "Io lo metto in `animations/<id>/`, porto lo stato a \"pronta\" nel catalogo, rigenero",
          "`assets/gallery.bin` e la galleria la mostra al suo posto.", ""]
    open(os.path.join(ROOT, "docs", "ANIMAZIONI.md"), "w").write("\n".join(L))


def normalize(ims, target=None):
    """Same size and footing for frames drawn at different scales ("normalizza").

    Each frame is scaled so that sqrt(visible area) matches the median frame,
    then placed with its lowest row (the paws) on the median baseline and its
    alpha centroid on the median centroid. Resampled with LANCZOS (Pillow
    premultiplies alpha), on the same cell. With `target` (a number) the
    size becomes that sqrt(area) in pixels, to match the other animations
    (palpebre ~180, felice ~165): then the paws go 12 px above the cell's
    bottom, centred."""
    import numpy as np
    stats = []
    for im in ims:
        al = np.asarray(im.getchannel("A"), dtype=np.float64) / 255.0
        ys, xs = np.nonzero(al > 0.08)
        stats.append((np.sqrt(al.sum()), ys.max(), (al.sum(axis=0) * np.arange(al.shape[1])).sum() / al.sum()))
    size = float(np.median([s[0] for s in stats]))
    base = float(np.median([s[1] for s in stats]))
    cx = float(np.median([s[2] for s in stats]))
    if target:
        size, base, cx = float(target), ims[0].height - 13.0, ims[0].width / 2.0
    out = []
    for im, (sz, bot, mx) in zip(ims, stats):
        k = size / sz
        w, h = max(1, round(im.width * k)), max(1, round(im.height * k))
        sc = im.resize((w, h), Image.LANCZOS)
        cell = Image.new("RGBA", im.size, (0, 0, 0, 0))
        ox, oy = round(cx - mx * k), round(base - bot * k)
        cell.alpha_composite(sc, (max(0, ox), max(0, oy)), (max(0, -ox), max(0, -oy)))
        out.append(cell)
    return out


def main():
    cat = json.load(open(os.path.join(ROOT, "animations", "catalog.json")))
    write_list(cat)
    anims, frames = [], []   # frames: (x, y, image)
    for a in cat["animations"]:
        first, cw, ch, fps, loop, cnt = len(frames), 0, 0, a["fps"], a["loop"], 0
        if a.get("stato") == "pronta":
            d = os.path.join(ROOT, a["cartella"])
            # the zips name it assets_manifest.json or manifest.json, with
            # suggested_fps / recommended_fps / fps
            mf = next(os.path.join(d, n) for n in ("assets_manifest.json", "manifest.json")
                      if os.path.exists(os.path.join(d, n)))
            man = json.load(open(mf))
            pb = man.get("playback", {})   # some zips nest fps / loop in "playback"
            if isinstance(pb, str):        # ...others describe it in words ("one-shot ...")
                pb = {"loop": not ("one-shot" in pb or "once" in pb)} if pb else {}
            fps = (a.get("fps_override") or man.get("suggested_fps") or man.get("recommended_fps") or
                   man.get("fps_recommended") or man.get("fps") or pb.get("fps") or fps)
            loop = man.get("loop", pb.get("loop", loop))
            if a.get("loop_da"):           # intro + loop: loops whatever the zip says
                loop = True
            files = sorted(glob.glob(os.path.join(d, "individual", "*.png")))
            if not files:
                raise SystemExit(f"{a['id']}: no frames in {d}/individual")
            shift = align_offsets(files, a["allinea_su"]) if a.get("allinea_su") else [(0, 0)] * len(files)
            ims = [Image.open(f).convert("RGBA") for f in files]
            if a.get("normalizza"):   # frames drawn at different scales / places
                n = a["normalizza"]
                ims = normalize(ims, None if n is True else float(n))
            for im, (dx, dy) in zip(ims, shift):
                if a.get("chiudi_buchi"):   # pupils / nose keyed out as background
                    im = close_holes(im)
                if a.get("togli_puntini"):   # stray specks / baked-in decorations
                    im = drop_specks(im)
                if a.get("togli_isolati"):   # far-away bits of a cut decoration
                    im = drop_far(im, a["togli_isolati"])
                if a.get("togli_sfondo_bianco"):   # white background patches left in the frame
                    im = drop_white_bg(im)
                if a.get("pulisci_bordo"):   # white rim from a flood-filled background
                    im = defringe(im)
                cw, ch = max(cw, im.width), max(ch, im.height)
                bb = im.getchannel("A").point(lambda v: 255 if v > 3 else 0).getbbox()
                if not bb:
                    bb = (0, 0, 1, 1)
                frames.append((bb[0] + dx, bb[1] + dy, im.crop(bb)))
            cnt = len(files)
        flags = (1 if loop else 0) | (2 if cnt else 0)
        anims.append(fixed(a["id"], 16) + fixed(a["nome"], 40) + fixed(a.get("gruppo", ""), 16) +
                     fixed(a.get("descrizione", ""), 160) +
                     struct.pack("<HHHHHBBBB10x", first, cnt, cw, ch, a["frames"], fps, flags, a.get("priorita", 3),
                                 max(0, a.get("loop_da", 1) - 1) if cnt else 0))
        print(f"{a['id']:12s} {'%d frame %dx%d' % (cnt, cw, ch) if cnt else 'da creare'}")
    head = b"GAL1" + struct.pack("<HH", len(anims), len(frames))
    base = len(head) + 256 * len(anims) + 20 * len(frames)
    table, body = b"", b""
    for x, y, im in frames:
        ncol, data = encode(im)
        table += struct.pack("<hhHHIIHH", x, y, im.width, im.height, base + len(body), len(data), ncol, 0)
        body += data
    with open(OUT, "wb") as f:
        f.write(head + b"".join(anims) + table + body)
    print(f"gallery.bin {(base + len(body)) // 1024} KB, {len(anims)} animations, {len(frames)} frames")


if __name__ == "__main__":
    main()
