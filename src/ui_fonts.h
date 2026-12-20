// -----------------------------------------------------------------------------
//  ui_fonts.h - anti-aliased UI fonts (Inter + DejaVu Serif, VLW 8-bit alpha)
//  embedded from assets/fonts/ (tools/fonts/build_fonts.py). They are drawn
//  with real alpha blending on the canvas, like the text in the mockups.
//  ui_text (txt::) passes UTF-8 straight to them: accents and ° are real
//  glyphs. Call uifont::init() once before the first frame.
// -----------------------------------------------------------------------------
#pragma once

#include <M5Unified.h>

namespace uifont {

bool init();   // false if a font failed to load (the GFX fonts stay usable)

extern lgfx::VLWfont head;     // Inter SemiBold 34: scene titles, clock, pills (v3.8)
extern lgfx::VLWfont title;    // Inter SemiBold 28: page titles
extern lgfx::VLWfont big;      // Inter SemiBold 23
extern lgfx::VLWfont label;    // Inter SemiBold 20
extern lgfx::VLWfont body;     // Inter Medium 20
extern lgfx::VLWfont small;    // Inter Medium 17
extern lgfx::VLWfont fact;     // Inter Medium 16
extern lgfx::VLWfont smallb;   // Inter SemiBold 17
extern lgfx::VLWfont tiny;     // Inter Medium 14
extern lgfx::VLWfont digits;   // Inter Bold 75, digits : . - only
extern lgfx::VLWfont serif;
extern lgfx::VLWfont lv;        // Inter SemiBold 50, "Lv.0-9" only (v3.8)
extern lgfx::VLWfont serifbig;  // DejaVu Serif Bold 46, "Level Up!" only (v3.8)    // DejaVu Serif Bold 31, letters and digits

}  // namespace uifont
