#!/usr/bin/env bash
# PC preview of the pepita firmware (src/pepita) with M5GFX's desktop backend.
#   bash tools/pepita_preview/preview.sh   -> docs/pepita.png, docs/pepita.gif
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
g++ -O2 -std=gnu++17 -w -I"$root/src/pepita" -I"$m5gfx/src" $sdl_cflags \
  "$here/preview.cpp" "$root"/src/pepita/{sprites,pet,ui}.cpp "$here/pack.o" "$sp"/obj/*.o $sdl_libs -lpthread -o "$here/preview"
cd "$here" && rm -f shots/*.ppm shots/*.png && ./preview
python3 - "$here/shots" "$root/docs" <<'PY'
import glob, os, sys
from PIL import Image
shots, docs = sys.argv[1], sys.argv[2]
gif = []
for f in sorted(glob.glob(os.path.join(shots, '*.ppm'))):
    im = Image.open(f).convert('RGB')
    os.remove(f)
    if os.path.basename(f).startswith('g_'):
        gif.append(im.resize((260, 260), Image.LANCZOS).quantize(128))
    else:
        im.save(f[:-4] + '.png')
if gif:
    gif[0].save(os.path.join(docs, 'pepita.gif'), save_all=True, append_images=gif[1:], duration=100, loop=0)
pngs = sorted(glob.glob(os.path.join(shots, '*.png')))
cols = 4
sheet = Image.new('RGB', (300 * cols, 300 * ((len(pngs) + cols - 1) // cols)), (24, 24, 28))
for i, p in enumerate(pngs):
    sheet.paste(Image.open(p).resize((300, 300), Image.LANCZOS), ((i % cols) * 300, (i // cols) * 300))
sheet.save(os.path.join(docs, 'pepita.png'), optimize=True)
print(len(pngs), 'shots,', len(gif), 'gif frames')
PY
