// PC preview of the gallery firmware: renders a few states of src/gallery to
// shots/*.ppm (made into PNG / GIF by preview.sh). Same drawing code as the watch.
#include <M5GFX.h>
#include <stdio.h>

#include "gallery.h"

extern "C" const uint8_t _binary_assets_gallery_bin_start[], _binary_assets_gallery_bin_end[];
extern "C" const uint8_t _binary_assets_backgrounds_bin_start[], _binary_assets_backgrounds_bin_end[];
extern "C" const uint8_t _binary_assets_fonts_head_vlw_start[], _binary_assets_fonts_head_vlw_end[];
extern "C" const uint8_t _binary_assets_fonts_small_vlw_start[], _binary_assets_fonts_small_vlw_end[];
extern "C" const uint8_t _binary_assets_fonts_body_vlw_start[], _binary_assets_fonts_body_vlw_end[];

static LGFX_Sprite gC;

static void save(const char* name) {
  char path[160];
  snprintf(path, sizeof(path), "shots/%s.ppm", name);
  FILE* f = fopen(path, "wb");
  fprintf(f, "P6\n466 466\n255\n");
  const uint16_t* b = (const uint16_t*)gC.getBuffer();
  for (int y = 0; y < 466; ++y)
    for (int x = 0; x < 466; ++x) {
      const int dx = x - 233, dy = y - 233;
      uint8_t px[3] = {32, 32, 36};   // outside the round panel
      if (dx * dx + dy * dy <= 233 * 233) {
        const uint16_t v = (uint16_t)((b[y * 466 + x] >> 8) | (b[y * 466 + x] << 8));
        px[0] = (uint8_t)(((v >> 11) & 31) * 255 / 31);
        px[1] = (uint8_t)(((v >> 5) & 63) * 255 / 63);
        px[2] = (uint8_t)((v & 31) * 255 / 31);
      }
      fwrite(px, 1, 3, f);
    }
  fclose(f);
}

int main() {
  gC.setColorDepth(16);
  gC.createSprite(466, 466);
  static lgfx::PointerWrapper w[3];
  static lgfx::VLWfont head, small, body;
  w[0].set(_binary_assets_fonts_head_vlw_start, _binary_assets_fonts_head_vlw_end - _binary_assets_fonts_head_vlw_start);
  w[1].set(_binary_assets_fonts_small_vlw_start, _binary_assets_fonts_small_vlw_end - _binary_assets_fonts_small_vlw_start);
  w[2].set(_binary_assets_fonts_body_vlw_start, _binary_assets_fonts_body_vlw_end - _binary_assets_fonts_body_vlw_start);
  head.loadFont(&w[0]);
  small.loadFont(&w[1]);
  body.loadFont(&w[2]);
  gal::setFonts(&head, &small, &body);
  if (!gal::begin(_binary_assets_gallery_bin_start, _binary_assets_gallery_bin_end - _binary_assets_gallery_bin_start)) {
    printf("bad pack\n");
    return 1;
  }
  gal::setBackgrounds(_binary_assets_backgrounds_bin_start,
                      _binary_assets_backgrounds_bin_end - _binary_assets_backgrounds_bin_start);
  uint32_t t = 1000;
  char nm[48];
  gal::go(0, t);
  // the first page, one full loop of its animation (frames f_<n> -> GIF)
  for (int i = 0; i < 16; ++i, t += 50) {
    gal::update(t);
    gal::render(&gC, t);
    snprintf(nm, sizeof(nm), "f_%02d", i);
    save(nm);
  }
  gal::render(&gC, t); save("01_pagina");
  gal::togglePause(t); gal::render(&gC, t); save("02_pausa"); gal::togglePause(t);
  gal::touchDown(380, 240, t); gal::touchMove(240, 240, t + 120); gal::update(t + 120); gal::render(&gC, t + 120); save("03_trascina");
  gal::touchUp(240, 240, t + 140);
  for (int i = 0; i < 20; ++i) { t += 20; gal::update(t); }
  gal::render(&gC, t); save("04_seconda");
  gal::go(11, t); gal::render(&gC, t); save("05_segnaposto");
  gal::go(31, t);   // the newest page: its loop too (r_<n> -> galleria_2.gif)
  for (int i = 0; i < 80; ++i, t += 50) {
    gal::update(t);
    gal::render(&gC, t);
    snprintf(nm, sizeof(nm), "r_%02d", i);
    save(nm);
  }
  save("06_pagina_2");
  // every background with a few pages on it (s_<n> -> docs/sfondi.png), then none
  static const int pages[] = {1, 3, 13, 18, 20, 25, 29, 34};
  for (int b = 0; b < gal::backgroundCount(); ++b) {
    gal::setBackground(b, t);
    gal::go(pages[b % 8], t);
    t += 2000;   // toast gone, a few frames in
    gal::update(t);
    gal::render(&gC, t);
    snprintf(nm, sizeof(nm), "s_%02d", b);
    save(nm);
  }
  gal::setBackground(0, t);
  gal::render(&gC, t);
  save("07_sfondo_nome");
  gal::setBackground(-1, t);
  t += 2000;
  gal::update(t);
  gal::render(&gC, t);
  save("08_senza_sfondo");
  printf("%d animations\n", gal::count());
  return 0;
}
