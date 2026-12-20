// -----------------------------------------------------------------------------
//  ui_text.cpp
// -----------------------------------------------------------------------------
#include "ui_text.h"

#include <math.h>

namespace txt {
namespace {

constexpr size_t kMax = 320;

// Glyph box from the font's own metrics: accents are centred on the ink (not
// on the advance width) and sit above the x-height for lowercase letters
// (above the dot for 'i').
struct Box {
  int xOff, w, top;  // top: negative offset from the baseline
};
Box glyphBox(lgfx::LGFXBase* g, char c) {
  const lgfx::IFont* f = g->getFont();
  const char ref = (c >= 'a' && c <= 'z' && c != 'i') ? 'o' : c;  // 'i': above the dot
  if (f && f->getType() == lgfx::IFont::font_type_t::ft_gfx) {
    const auto* gf = static_cast<const lgfx::GFXfont*>(f);
    auto in = [&](char k) { return (uint8_t)k >= gf->first && (uint8_t)k <= gf->last; };
    if (in(c) && in(ref)) {
      const auto& gc = gf->glyph[(uint8_t)c - gf->first];
      const auto& gr = gf->glyph[(uint8_t)ref - gf->first];
      return {gc.xOffset, gc.width, gr.yOffset};
    }
  }
  const char one[2] = {c, 0};
  return {0, (int)g->textWidth(one), -(int)(g->fontHeight() * 0.5f)};
}

void drawAccents(lgfx::LGFXBase* g, const char* ascii, const char* acc, size_t n, int x,
                 int baseline, uint16_t color) {
  char prefix[kMax + 1];
  for (size_t i = 0; i < n; ++i) {
    if (!acc[i]) continue;
    memcpy(prefix, ascii, i);
    prefix[i] = 0;
    const int x0 = x + g->textWidth(prefix);
    if (acc[i] == 'o') {  // degree sign, drawn over a space
      const int r = max(2, (int)(g->fontHeight() / 9));
      const int top = baseline - (int)(g->fontHeight() * 0.62f);
      g->drawCircle(x0 + r + 1, top + r, r, color);
      if (r > 2) g->drawCircle(x0 + r + 1, top + r, r - 1, color);
      continue;
    }
    const Box b = glyphBox(g, ascii[i]);
    const int top = baseline + b.top;
    const int s = max(3, (int)(g->fontHeight() / 8));   // accent size
    const int mx = x0 + b.xOff + b.w / 2;
    const int y1 = top - 2, y0 = y1 - s - 1;
    for (int t = 0; t < 2; ++t) {
      if (acc[i] == '`') g->drawLine(mx - s / 2 + t, y0, mx + s / 2 + t, y1, color);
      else g->drawLine(mx + s / 2 + t, y0, mx - s / 2 + t, y1, color);
    }
  }
}

// Anti-aliased VLW fonts (ui_fonts) carry the accented glyphs themselves.
bool isVlw(lgfx::LGFXBase* g) {
  const lgfx::IFont* f = g->getFont();
  return f && f->getType() == lgfx::IFont::font_type_t::ft_vlw;
}

// Back from toAscii(): base letters + accent marks to UTF-8.
void fromAscii(const char* a, const char* acc, size_t n, char* out, size_t outSize) {
  static const char kGrave[] = "aeiouAEIOU";
  static const uint8_t kGraveCode[] = {0xA0, 0xA8, 0xAC, 0xB2, 0xB9, 0x80, 0x88, 0x8C, 0x92, 0x99};
  size_t o = 0;
  for (size_t i = 0; i < n && o + 3 < outSize; ++i) {
    const char c = a[i], m = acc ? acc[i] : 0;
    uint8_t code = 0;
    if (m == 'o') {
      out[o++] = (char)0xC2;
      out[o++] = (char)0xB0;
      continue;
    }
    if (m == '`') {
      const char* p = strchr(kGrave, c);
      if (p && c) code = kGraveCode[p - kGrave];
    } else if (m == '\'') {
      if (c == 'e') code = 0xA9;
      else if (c == 'o') code = 0xB3;
      else if (c == 'E') code = 0x89;
    }
    if (code) {
      out[o++] = (char)0xC3;
      out[o++] = (char)code;
    } else {
      out[o++] = c;
    }
  }
  out[o] = 0;
}

}  // namespace

size_t toAscii(const char* s, char* out, size_t outSize, char* acc) {
  size_t n = 0;
  if (!s || outSize == 0) return 0;
  const uint8_t* p = reinterpret_cast<const uint8_t*>(s);
  while (*p && n + 1 < outSize) {
    char c = 0, a = 0;
    if (*p < 0x80) {
      c = (char)*p++;
    } else if (*p == 0xC2 && p[1] == 0xB0) {  // degree sign
      c = ' ';
      a = 'o';
      p += 2;
    } else if (*p == 0xC3 && p[1]) {
      switch (p[1]) {
        case 0xA0: c = 'a'; a = '`'; break;
        case 0xA8: c = 'e'; a = '`'; break;
        case 0xA9: c = 'e'; a = '\''; break;
        case 0xAC: c = 'i'; a = '`'; break;
        case 0xB2: c = 'o'; a = '`'; break;
        case 0xB3: c = 'o'; a = '\''; break;
        case 0xB9: c = 'u'; a = '`'; break;
        case 0x80: c = 'A'; a = '`'; break;
        case 0x88: c = 'E'; a = '`'; break;
        case 0x89: c = 'E'; a = '\''; break;
        case 0x8C: c = 'I'; a = '`'; break;
        case 0x92: c = 'O'; a = '`'; break;
        case 0x99: c = 'U'; a = '`'; break;
        default: c = '?'; break;
      }
      p += 2;
    } else {
      // Skip any other multi-byte sequence.
      ++p;
      while ((*p & 0xC0) == 0x80) ++p;
      continue;
    }
    out[n] = c;
    if (acc) acc[n] = a;
    ++n;
  }
  out[n] = 0;
  return n;
}

int width(lgfx::LGFXBase* g, const char* s) {
  if (isVlw(g)) return g->textWidth(s);
  char a[kMax + 1];
  toAscii(s, a, sizeof(a));
  return g->textWidth(a);
}

void draw(lgfx::LGFXBase* g, const char* s, int x, int baseline, uint16_t color) {
  g->setTextColor(color);
  g->setTextDatum(lgfx::textdatum_t::baseline_left);
  if (isVlw(g)) {
    g->drawString(s, x, baseline);
    return;
  }
  char a[kMax + 1], acc[kMax + 1];
  const size_t n = toAscii(s, a, sizeof(a), acc);
  g->setTextColor(color);
  g->setTextDatum(lgfx::textdatum_t::baseline_left);
  g->drawString(a, x, baseline);
  drawAccents(g, a, acc, n, x, baseline, color);
}

void drawCentered(lgfx::LGFXBase* g, const char* s, int cx, int baseline, uint16_t color) {
  draw(g, s, cx - width(g, s) / 2, baseline, color);
}

int wrap(lgfx::LGFXBase* g, const char* s, int cx, int cy, int r, int firstBaseline, int lineH,
         int maxLines, uint16_t color, size_t maxChars, bool doDraw, int maxWidth) {
  char a[kMax + 1], acc[kMax + 1];
  size_t total = toAscii(s, a, sizeof(a), acc);
  if (maxChars < total) total = maxChars;
  size_t pos = 0;
  int lines = 0;
  const int asc = (int)(g->fontHeight() * 0.7f);
  while (pos < total && lines < maxLines) {
    const int base = firstBaseline + lines * lineH;
    const int dy = max(abs(base - asc - cy), abs(base + 4 - cy));
    int maxW = dy < r ? (int)(2 * sqrtf((float)(r * r - dy * dy))) - 16 : 0;
    maxW = min(maxW, maxWidth);
    if (maxW <= 20) break;
    while (pos < total && a[pos] == ' ') ++pos;
    // Longest prefix that fits, preferring a break at a space.
    char line[kMax + 4];
    size_t n = 0, lastSpace = 0;
    while (pos + n < total) {
      line[n] = a[pos + n];
      line[n + 1] = 0;
      if (g->textWidth(line) > maxW) break;
      if (a[pos + n] == ' ') lastSpace = n;
      ++n;
    }
    const bool more = pos + n < total;
    if (more && lastSpace > 0) n = lastSpace;
    if (n == 0) n = 1;
    line[n] = 0;
    const bool lastLine = lines == maxLines - 1;
    bool ellipsis = false;
    if (lastLine && pos + n < total && maxChars >= 9999) {
      while (n > 1 && g->textWidth((String(line) + "...").c_str()) > maxW) line[--n] = 0;
      ellipsis = true;
    }
    if (doDraw) {
      char shown[kMax + 4];
      memcpy(shown, line, n + 1);
      if (ellipsis) strcat(shown, "...");
      const int x = cx - g->textWidth(shown) / 2;
      g->setTextColor(color);
      g->setTextDatum(lgfx::textdatum_t::baseline_left);
      if (isVlw(g)) {
        char utf[kMax * 2 + 8];
        fromAscii(line, acc + pos, n, utf, sizeof(utf) - 4);
        if (ellipsis) strcat(utf, "...");
        g->drawString(utf, x, base);
      } else {
        g->drawString(shown, x, base);
        drawAccents(g, line, acc + pos, n, x, base, color);
      }
    }
    pos += n;
    ++lines;
  }
  return lines;
}

}  // namespace txt
