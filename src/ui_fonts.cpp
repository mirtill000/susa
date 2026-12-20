// -----------------------------------------------------------------------------
//  ui_fonts.cpp
// -----------------------------------------------------------------------------
#include "ui_fonts.h"

#define FONT_BIN(n)                                                  \
  extern "C" const uint8_t _binary_assets_fonts_##n##_vlw_start[]; \
  extern "C" const uint8_t _binary_assets_fonts_##n##_vlw_end[];
FONT_BIN(head)
FONT_BIN(title)
FONT_BIN(big)
FONT_BIN(label)
FONT_BIN(body)
FONT_BIN(small)
FONT_BIN(fact)
FONT_BIN(smallb)
FONT_BIN(tiny)
FONT_BIN(digits)
FONT_BIN(serif)
FONT_BIN(lv)
FONT_BIN(serifbig)
#undef FONT_BIN

namespace uifont {

namespace {

struct Entry {
  lgfx::VLWfont* font;
  const uint8_t* start;
  const uint8_t* end;
  lgfx::PointerWrapper wrap;
};

#define E(n) {&n, _binary_assets_fonts_##n##_vlw_start, _binary_assets_fonts_##n##_vlw_end, {}}
Entry gFonts[] = {E(head), E(title), E(big), E(label), E(body), E(small), E(fact), E(smallb), E(tiny), E(digits), E(serif), E(lv), E(serifbig)};
#undef E

bool gDone = false, gOk = false;

}  // namespace

// Defined after the wrappers so that they are destroyed first at exit.
lgfx::VLWfont head, title, big, label, body, small, fact, smallb, tiny, digits, serif, lv, serifbig;

bool init() {
  if (gDone) return gOk;
  gDone = true;
  gOk = true;
  for (Entry& e : gFonts) {
    // The wrapper must outlive the font: glyph bitmaps are read through it.
    e.wrap.set(e.start, (uint32_t)(e.end - e.start));
    if (!e.font->loadFont(&e.wrap)) gOk = false;
  }
  Serial.printf("[ui] vlw fonts %s\n", gOk ? "ok" : "FAILED");
  return gOk;
}

}  // namespace uifont
