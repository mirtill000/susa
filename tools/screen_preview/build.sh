#!/usr/bin/env bash
# Renders every CavieBuddy screen to PNG on a Linux/macOS PC using the real UI
# code (src/ui_renderer.cpp, pet_art.cpp, ui_text.cpp ...) and M5GFX's desktop
# backend - handy to tweak the pixel art and layouts without flashing.
#   Needs: g++, SDL2 headers (apt install libsdl2-dev), git, python3 + Pillow.
#   Output: tools/screen_preview/shots/*.png and docs/screens.png
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$here/../.."
m5gfx="$here/.m5gfx"
[ -d "$m5gfx" ] || git clone --depth 1 --branch 0.3.1 https://github.com/m5stack/M5GFX.git "$m5gfx"
sdl_cflags="$(pkg-config --cflags sdl2 2>/dev/null || echo -I/usr/include/SDL2)"
sdl_libs="$(pkg-config --libs sdl2 2>/dev/null || echo -lSDL2)"
mkdir -p "$here/obj" "$here/shots"
# M5GFX core + desktop platform (compiled once)
find "$m5gfx/src" \( -name '*.cpp' -o -name '*.c' \) \
  | grep -Ev '/platforms/(esp|rp|samd|spresense|arduino_default|stm32|framebuffer|opencv)' \
  | while read -r f; do
      o="$here/obj/$(echo "$f" | md5sum | cut -c1-12).o"
      [ -f "$o" ] && continue
      case "$f" in
        *.c) gcc -O1 -c "$f" -I"$m5gfx/src" $sdl_cflags -o "$o" ;;
        *)   g++ -O1 -std=c++17 -c "$f" -I"$m5gfx/src" $sdl_cflags -o "$o" ;;
      esac
    done
src="$root/src"
(cd "$root" && ld -r -b binary -o "$here/pack.o" assets/pepita.avp assets/room_day.jpg assets/room_eve.jpg assets/room_scene.jpg \
  assets/room_night.jpg assets/park.jpg assets/g_meadow.jpg assets/g_night.jpg assets/g_snow.jpg \
  assets/g_garden.jpg assets/g_wood.jpg assets/icons.png assets/renders.bin assets/fonts/head.vlw assets/fonts/title.vlw assets/fonts/big.vlw assets/fonts/label.vlw assets/fonts/body.vlw assets/fonts/small.vlw assets/fonts/fact.vlw assets/fonts/smallb.vlw assets/fonts/tiny.vlw assets/fonts/digits.vlw assets/fonts/serif.vlw assets/fonts/lv.vlw assets/fonts/serifbig.vlw)
g++ -O1 -std=gnu++17 -w -I"$here/stub" -I"$src" -I"$root/include" -I"$m5gfx/src" $sdl_cflags \
  "$here/preview.cpp" "$here/stubs.cpp" "$here/stubs_v3.cpp" "$src/ui_renderer.cpp" \
  "$src/ui_screens.cpp" "$src/ui_games.cpp" "$src/ui_text.cpp" "$src/ui_fonts.cpp" "$src/ui_aa.cpp" "$src/ui_kit.cpp" "$src/backdrop.cpp" "$src/pet_art.cpp" "$src/sprite_anim.cpp" "$src/avatar.cpp" "$src/relax.cpp" "$src/events.cpp" "$here/pack.o" \
  "$src/pet_state.cpp" "$src/games.cpp" "$src/settings.cpp" "$src/progress.cpp" "$src/tools.cpp" \
  "$here"/obj/*.o $sdl_libs -lpthread -o "$here/preview"
cd "$here" && rm -f shots/*.ppm && ./preview > /dev/null
python3 - "$here/shots" "$root/docs/screens.png" <<'PY'
import glob, os, sys
from PIL import Image
shots, sheet_path = sys.argv[1], sys.argv[2]
# f_<anim>_<n>: frames of an animation -> docs/anim_<anim>.gif (kept out of the sheet)
frames = {}
for f in sorted(glob.glob(os.path.join(shots, 'f_*.ppm'))):
    a = os.path.basename(f)[2:].rsplit('_', 1)[0]
    frames.setdefault(a, []).append(Image.open(f).convert('RGB').resize((233, 233), Image.LANCZOS))
    os.remove(f)
for a, ims in frames.items():
    ms = {'idle': 334, 'run': 100}.get(a, 150)
    ims[0].save(os.path.join(os.path.dirname(sheet_path), f'anim_{a}.gif'), save_all=True, append_images=ims[1:], duration=ms, loop=0)
files = sorted(glob.glob(os.path.join(shots, '*.ppm')))
cols, size = 8, 240
rows = (len(files) + cols - 1) // cols
sheet = Image.new('RGB', (cols * size, rows * size), (24, 24, 28))
for i, f in enumerate(files):
    im = Image.open(f).convert('RGB')
    im.save(f[:-4] + '.png')
    os.remove(f)
    sheet.paste(im.resize((size, size), Image.LANCZOS), ((i % cols) * size, (i // cols) * size))
sheet.save(sheet_path, optimize=True)
print(f'{len(files)} screens -> {shots}/*.png and {sheet_path}')
PY
