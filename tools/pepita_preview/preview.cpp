// PC preview of the pepita firmware: drives src/pepita (same code as the watch)
// through a few situations and writes shots/*.ppm (made into PNG / GIF by
// preview.sh). Time is simulated: no RTC, no buttons, no flash.
#include <M5GFX.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "pet.h"
#include "sprites.h"
#include "ui.h"

extern "C" const uint8_t _binary_assets_gallery_bin_start[], _binary_assets_gallery_bin_end[];
extern "C" const uint8_t _binary_assets_backgrounds_bin_start[], _binary_assets_backgrounds_bin_end[];
extern "C" const uint8_t _binary_assets_fonts_head_vlw_start[], _binary_assets_fonts_head_vlw_end[];
extern "C" const uint8_t _binary_assets_fonts_small_vlw_start[], _binary_assets_fonts_small_vlw_end[];
extern "C" const uint8_t _binary_assets_fonts_body_vlw_start[], _binary_assets_fonts_body_vlw_end[];

static LGFX_Sprite gC;
static uint32_t gMs = 1000;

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

static tm gLocal;
static void setDate(int y, int mo, int d, int h, int mi) {
  gLocal = tm();
  gLocal.tm_year = y - 1900, gLocal.tm_mon = mo - 1, gLocal.tm_mday = d, gLocal.tm_hour = h, gLocal.tm_min = mi;
  gLocal.tm_isdst = -1;
  mktime(&gLocal);   // fills the weekday
  ui::setClock(true, gLocal);
}

// runs the UI for `ms` (behaviour only, no drawing)
static void run(uint32_t ms) {
  for (uint32_t end = gMs + ms; gMs < end; gMs += 20) ui::update(gMs);
}
static void shot(const char* name) {
  ui::update(gMs);
  ui::render(&gC, gMs);
  save(name);
}
static void tap(int x, int y) {
  ui::touchDown(x, y, gMs);
  ui::touchUp(x, y, gMs + 80);
  gMs += 100;
}
static void swipe(int x0, int y0, int x1, int y1) {
  ui::touchDown(x0, y0, gMs);
  ui::touchUp(x1, y1, gMs + 200);
  gMs += 220;
}
static void needs(float a, float b, float c, float d) {
  pet::State& s = pet::state();
  s.need[0] = a, s.need[1] = b, s.need[2] = c, s.need[3] = d;
}
// a run of frames for the GIF (g_NNN)
static int gGif = 0;
static void film(uint32_t ms) {
  char nm[32];
  for (uint32_t end = gMs + ms; gMs < end; gMs += 100) {
    snprintf(nm, sizeof(nm), "g_%03d", gGif++);
    shot(nm);
  }
}

int main() {
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();
  srand(7);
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
  if (!spr::begin(_binary_assets_gallery_bin_start, _binary_assets_gallery_bin_end - _binary_assets_gallery_bin_start,
                  _binary_assets_backgrounds_bin_start,
                  _binary_assets_backgrounds_bin_end - _binary_assets_backgrounds_bin_start)) {
    printf("bad pack\n");
    return 1;
  }
  setDate(2026, 12, 20, 17, 42);
  pet::reset(mktime(&gLocal) - 12 * 86400);
  ui::begin(&head, &small, &body);
  needs(70, 80, 75, 60);
  run(1500);
  shot("01_home");                      // December: home at Christmas
  swipe(233, 360, 233, 160);
  run(400);
  shot("02_menu");
  tap(233 + 158 * 0, 233 - 158);        // Pappa (top of the ring)
  run(2500);
  shot("03_pappa");
  run(6000);
  needs(90, 85, 95, 60);
  swipe(233, 360, 233, 160);
  tap(233, 233 + 158);                  // Nanna: Energia 95 -> "Non ho sonno!"
  run(600);
  shot("04_rifiuto");
  run(3000);
  swipe(233, 360, 233, 160);
  {
    // Gioca: third button (index 2) on the ring of 8
    tap(233 + 158, 233);
    run(3000);
    shot("05_gioca");
    run(6000);
  }
  swipe(233, 360, 233, 160);
  tap(233 - 112, 233 - 112);            // Stato (index 7, top-left)
  run(300);
  shot("06_stato_dal_menu");
  ui::show(ui::TRICKS, gMs);
  run(300);
  shot("07_trucchi");
  tap(233, 233 - 140);                  // Seduta
  run(3000);
  shot("08_seduta");
  run(4000);
  ui::act("rotola", gMs);
  run(450);
  shot("08b_rotola");
  run(2500);
  ui::show(ui::STATUS, gMs);
  run(300);
  shot("09_stato");
  ui::show(ui::BGPICK, gMs);
  tap(450, 233);
  tap(450, 233);
  run(300);
  shot("10_sfondo");
  ui::back(gMs);
  ui::show(ui::CLOCK, gMs);
  run(200);
  shot("11_ora");
  ui::back(gMs);
  // a spring walk
  setDate(2027, 4, 12, 10, 5);
  ui::act("passeggio", gMs);
  run(1500);
  shot("12_passeggio");
  run(9000);
  // hungry and sad
  needs(18, 40, 60, 50);
  run(1500);
  shot("13_affamata");
  needs(60, 15, 60, 50);
  run(1500);
  shot("14_triste");
  // night: asleep
  setDate(2027, 4, 12, 23, 10);
  needs(60, 60, 30, 50);
  ui::act("nanna", gMs);
  run(2500);
  shot("15_nanna");
  // summer, a bath
  setDate(2027, 7, 3, 9, 30);
  needs(60, 60, 60, 20);
  tap(233, 300);                        // wakes her up
  run(5000);
  ui::act("bagnetto", gMs);
  run(2500);
  shot("16_bagnetto");
  run(6000);
  ui::act("passeggio", gMs);
  run(4500);
  shot("17_spiaggia");
  run(6000);

  // GIF: a little story (cuddles, menu, food)
  setDate(2026, 12, 20, 17, 42);
  needs(55, 70, 70, 70);
  run(3000);
  film(1500);
  tap(233, 300);
  film(2500);
  swipe(233, 360, 233, 160);
  film(700);
  tap(233, 233 - 158);
  film(6000);
  printf("ok, %d gif frames\n", gGif);
  return 0;
}
