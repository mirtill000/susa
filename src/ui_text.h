// -----------------------------------------------------------------------------
//  ui_text.h - UTF-8 text on GFX fonts (ASCII only): Italian accented vowels
//  (à è é ì ò ù, À È É Ì Ò Ù) are drawn as the base letter plus an accent
//  stroke, so Claude's Italian replies display correctly. Also word-wrap
//  inside the round screen (each line gets the circle chord at its height).
// -----------------------------------------------------------------------------
#pragma once

#include <M5Unified.h>

namespace txt {

// ASCII copy of `utf8`: accented vowels become the base vowel. Returns the
// number of characters. `accents` (optional, same length as the result)
// receives 0, '`' (grave) or '\'' (acute) per character.
size_t toAscii(const char* utf8, char* out, size_t outSize, char* accents = nullptr);

int width(lgfx::LGFXBase* g, const char* utf8);
// Left-aligned at the baseline.
void draw(lgfx::LGFXBase* g, const char* utf8, int x, int baseline, uint16_t color);
void drawCentered(lgfx::LGFXBase* g, const char* utf8, int cx, int baseline, uint16_t color);

// Word-wrap centred on `cx` inside a circle of radius `r` around (cx, cy).
// Draws at most `maxChars` characters (typewriter effect) and `maxLines`
// lines (ellipsis on overflow). Returns the number of lines used; with
// draw = false it only measures.
int wrap(lgfx::LGFXBase* g, const char* utf8, int cx, int cy, int r, int firstBaseline,
         int lineH, int maxLines, uint16_t color, size_t maxChars = 9999, bool doDraw = true,
         int maxWidth = 9999);

}  // namespace txt
