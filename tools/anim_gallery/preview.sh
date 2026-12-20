#!/usr/bin/env bash
# PC preview of the gallery firmware (src/gallery) with M5GFX's desktop backend.
#   bash tools/anim_gallery/preview.sh   -> tools/anim_gallery/shots/*.png, docs/galleria*.{png,gif}
# Reuses the M5GFX objects compiled by tools/screen_preview/build.sh (run it once first).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$here/../.."
sp="$root/tools/screen_preview"
m5gfx="$sp/.m5gfx"
[ -d "$sp/obj" ] && [ -d "$m5gfx" ] || bash "$sp/build.sh"
sdl_cflags="$(pkg-config --cflags sdl2 2>/dev/null || echo -I/usr/include/SDL2)"
sdl_libs="$(pkg-config --libs sdl2 2>/dev/null || echo -lSDL2)"
mkdir -p "$here/shots"
(cd "$root" && ld -r -b binary -o "$here/pack.o" assets/gallery.bin assets/backgrounds.bin assets/fonts/head.vlw assets/fonts/small.vlw assets/fonts/body.vlw)
g++ -O2 -std=gnu++17 -w -I"$root/src/gallery" -I"$m5gfx/src" $sdl_cflags \
  "$here/preview.cpp" "$root/src/gallery/gallery.cpp" "$here/pack.o" "$sp"/obj/*.o $sdl_libs -lpthread -o "$here/preview"
cd "$here" && rm -f shots/*.ppm shots/*.png && ./preview
python3 - "$here/shots" "$root/docs" <<'PY'
import glob, os, sys
from PIL import Image
shots, docs = sys.argv[1], sys.argv[2]
fr, fr2, sf = [], [], []
for f in sorted(glob.glob(os.path.join(shots, '*.ppm'))):
    im = Image.open(f).convert('RGB')
    os.remove(f)
    b = os.path.basename(f)
    if b.startswith('f_'):
        fr.append(im.resize((350, 350), Image.LANCZOS))
    elif b.startswith('r_'):
        fr2.append(im.resize((350, 350), Image.LANCZOS))
    elif b.startswith('s_'):
        sf.append(im.resize((300, 300), Image.LANCZOS))
    else:
        im.save(f[:-4] + '.png')
for name, seq in (('galleria.gif', fr), ('galleria_2.gif', fr2)):
    if seq:
        seq[0].save(os.path.join(docs, name), save_all=True, append_images=seq[1:], duration=50, loop=0)
if sf:   # every background with a page on it
    cols = 4
    sheet = Image.new('RGB', (300 * cols, 300 * ((len(sf) + cols - 1) // cols)), (24, 24, 28))
    for i, im in enumerate(sf):
        sheet.paste(im, ((i % cols) * 300, (i // cols) * 300))
    sheet.save(os.path.join(docs, 'sfondi.png'), optimize=True)
pngs = sorted(glob.glob(os.path.join(shots, '*.png')))
sheet = Image.new('RGB', (300 * len(pngs), 300), (24, 24, 28))
for i, p in enumerate(pngs):
    sheet.paste(Image.open(p).resize((300, 300), Image.LANCZOS), (i * 300, 0))
sheet.save(os.path.join(docs, 'galleria.png'), optimize=True)
print(len(pngs), 'shots,', len(fr), 'gif frames')
PY
