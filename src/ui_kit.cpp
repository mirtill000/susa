// -----------------------------------------------------------------------------
//  ui_kit.cpp - glass UI pieces (see ui_kit.h).
// -----------------------------------------------------------------------------
#include "ui_kit.h"

#include <math.h>
#include <string.h>

#include <algorithm>

#include "ui_style.h"
#include "ui_text.h"

using namespace uistyle;

namespace kit {

namespace {
inline void unpack(uint16_t c, int& r, int& g, int& b) {
  r = (c >> 11) & 0x1F;
  g = (c >> 5) & 0x3F;
  b = c & 0x1F;
  r = (r << 3) | (r >> 2);
  g = (g << 2) | (g >> 4);
  b = (b << 3) | (b >> 2);
}
inline uint16_t pack(int r, int g, int b) {
  r = r < 0 ? 0 : (r > 255 ? 255 : r);
  g = g < 0 ? 0 : (g > 255 ? 255 : g);
  b = b < 0 ? 0 : (b > 255 ? 255 : b);
  return pa::rgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
}
// Half width of a rounded rectangle of corner radius r at row `dy` from its top/bottom edge.
inline int roundInset(int r, int fromEdge) {
  if (fromEdge >= r) return 0;
  const float d = (float)(r - fromEdge) - 0.5f;
  return r - (int)lroundf(sqrtf(fmaxf(0.0f, (float)(r * r) - d * d)));
}
}  // namespace

uint16_t mix(uint16_t a, uint16_t b, float t) {
  if (t <= 0) return a;
  if (t >= 1) return b;
  int ar, ag, ab, br, bg, bb;
  unpack(a, ar, ag, ab);
  unpack(b, br, bg, bb);
  return pack(ar + (int)((br - ar) * t), ag + (int)((bg - ag) * t), ab + (int)((bb - ab) * t));
}

uint16_t scale(uint16_t c, float k) {
  int r, g, b;
  unpack(c, r, g, b);
  return pack((int)(r * k), (int)(g * k), (int)(b * k));
}

uint16_t lighten(uint16_t c, float t) { return mix(c, 0xFFFF, t); }

void pageBg(G* g, int cx, int cy, int r) {
  g->fillScreen(kBgCenter);
  // vignette: darker rings towards the bezel
  const int r0 = r * 45 / 100;
  const int steps = 14;
  for (int i = 0; i < steps; ++i) {
    const int ro = r0 + (r + 20 - r0) * (i + 1) / steps;
    const int ri = r0 + (r + 20 - r0) * i / steps;
    const float t = (float)(i + 1) / steps;
    g->fillArc(cx, cy, ro, ri, 0, 360, mix(kBgCenter, kBgEdge, t * t * (3 - 2 * t)));
  }
  // corners outside the circle
  // glossy rim (brighter at the top left, like light on the glass)
  g->drawArc(cx, cy, r - 1, r - 3, 180, 330, pa::rgb(70, 60, 78));
  g->drawArc(cx, cy, r - 1, r - 2, 120, 180, pa::rgb(40, 34, 46));
  g->drawArc(cx, cy, r - 1, r - 2, 330, 400, pa::rgb(40, 34, 46));
}

void title(G* g, int cx, int baseline, ic::Id icon, const char* text) {
  g->setFont(kFTitle);
  const int tw = txt::width(g, text), iw = ic::width(icon), gap = 16;
  const int x0 = cx - (tw + iw + gap) / 2;
  ic::draw(icon, x0 + iw / 2, baseline - 10);
  txt::draw(g, text, x0 + iw + gap, baseline, kWhite);
}

void pageDots(G* g, int cx, int y, int n, int sel) {
  const int gap = 18, x0 = cx - (n - 1) * gap / 2;
  for (int i = 0; i < n; ++i) {
    if (i == sel) aa::disc(x0 + i * gap, y, 5.5f, aa::rgb(250, 218, 84), aa::rgb(236, 192, 52));
    else aa::disc(x0 + i * gap, y, 5.5f, aa::rgb(66, 64, 72), aa::rgb(56, 54, 62));
  }
  (void)g;
}

int pinkPill(G* g, int cx, int cy, const char* text, int h, int minW, const lgfx::IFont* font) {
  g->setFont(font ? font : kFTitle);
  const int tw = text ? txt::width(g, text) : 36;
  const int w = std::max(minW, tw + 76);
  const float x = cx - w / 2.0f, y = cy - h / 2.0f;
  aa::shadow(cx, cy + h / 2.0f, w / 2.0f - 6, 8, 120);
  aa::rrect(x, y, w, h, h / 2.0f, aa::rgb(238, 132, 166), aa::rgb(196, 76, 116));
  aa::rrect(x + 4, y + 3, w - 8, h * 0.42f, h * 0.21f, aa::rgb(255, 196, 214), aa::rgb(244, 150, 182), 110);
  aa::rrectStroke(x, y, w, h, h / 2.0f, 1.8f, aa::rgb(255, 178, 204), 200);
  if (text) {
    txt::drawCentered(g, text, cx, cy + 10, rgb(255, 240, 246));
  } else {
    aa::tri(cx - 11, cy - 15, cx - 11, cy + 15, cx + 16, cy, aa::rgb(255, 255, 255));
  }
  return w;
}

void sceneDots(int cx, int y, int n, int sel) {
  const int gap = 25, x0 = cx - (n - 1) * gap / 2;
  for (int i = 0; i < n; ++i) {
    if (i == sel) aa::disc(x0 + i * gap, y, 5.5f, aa::rgb(255, 255, 255), aa::rgb(230, 230, 236));
    else aa::disc(x0 + i * gap, y, 5.0f, aa::rgb(96, 94, 104), aa::rgb(80, 78, 88));
  }
}

void headTitle(G* g, int cx, int baseline, ic::Id icon, const char* text, const lgfx::IFont* font) {
  g->setFont(font ? font : kFHead);
  const int tw = txt::width(g, text), iw = ic::width(icon), gap = 14;
  const int x0 = cx - (tw + iw + gap) / 2;
  ic::draw(icon, x0 + iw / 2, baseline - 12);
  txt::draw(g, text, x0 + iw + gap + 1, baseline + 2, 0x0000);   // soft drop shadow (bright backdrops)
  txt::draw(g, text, x0 + iw + gap, baseline, 0xFFFF);
}

int split2(G* g, const char* src, char* l1, char* l2, size_t n, int maxW) {
  l2[0] = 0;
  if (txt::width(g, src) <= maxW) {
    strlcpy(l1, src, n);
    return 1;
  }
  // Longest prefix ending at a space that fits on the first line.
  const size_t len = strlen(src);
  size_t cut = 0;
  for (size_t i = 1; i < len && i < n; ++i) {
    if (src[i] != ' ') continue;
    char tmp[160];
    strlcpy(tmp, src, std::min(sizeof(tmp), i + 1));
    if (txt::width(g, tmp) <= maxW) cut = i;
    else break;
  }
  if (cut == 0) {   // one long word: just shorten it
    fit(g, src, l1, n, maxW);
    return 1;
  }
  strlcpy(l1, src, std::min(n, cut + 1));
  fit(g, src + cut + 1, l2, n, maxW);
  return 2;
}

void header(G* g, int cx, int baseline, pa::Icon icon, uint16_t iconColor, const char* text,
            const lgfx::IFont* font) {
  g->setFont(font ? font : kFontMed);
  const int tw = txt::width(g, text);
  const int is = 26, gap = 10;
  const int x0 = cx - (tw + is + gap) / 2;
  pa::drawIcon(g, icon, x0 + is / 2, baseline - 8, is, iconColor);
  txt::draw(g, text, x0 + is + gap, baseline, kWhite);
}

void gradRect(G* g, int x, int y, int w, int h, int r, uint16_t top, uint16_t bottom) {
  if (h <= 0 || w <= 0) return;
  r = min(r, min(w, h) / 2);
  for (int i = 0; i < h; ++i) {
    const int inset = max(roundInset(r, i), roundInset(r, h - 1 - i));
    g->drawFastHLine(x + inset, y + i, w - 2 * inset, mix(top, bottom, (float)i / max(1, h - 1)));
  }
}

void gradDisc(G* g, int cx, int cy, int r, uint16_t top, uint16_t bottom) {
  for (int dy = -r; dy <= r; ++dy) {
    const int hw = (int)lroundf(sqrtf((float)(r * r - dy * dy)));
    g->drawFastHLine(cx - hw, cy + dy, 2 * hw + 1, mix(top, bottom, (float)(dy + r) / (2 * r)));
  }
  g->drawArc(cx, cy, r, r - 2, 200, 340, lighten(top, 0.35f));   // glossy rim
}

void pill(G* g, int cx, int cy, int w, int h, const char* text, uint16_t top, uint16_t bottom,
          uint16_t textColor, const lgfx::IFont* font) {
  gradRect(g, cx - w / 2, cy - h / 2, w, h, h / 2, top, bottom);
  g->drawFastHLine(cx - w / 2 + h / 2, cy - h / 2 + 1, w - h, lighten(top, 0.3f));
  if (text && *text) {
    g->setFont(font ? font : kFontSmallBold);
    txt::drawCentered(g, text, cx, cy + 6, textColor);
  }
}

int pillAuto(G* g, int cx, int cy, const char* text, int minW, int h, uint16_t top, uint16_t bottom,
             uint16_t textColor, const lgfx::IFont* font) {
  g->setFont(font ? font : kFontSmallBold);
  const int w = max(minW, txt::width(g, text) + 44);
  pill(g, cx, cy, w, h, text, top, bottom, textColor, font);
  return w;
}

void chip(G* g, int cx, int cy, int w, int h, const char* text, uint16_t border, uint16_t textColor) {
  g->fillRoundRect(cx - w / 2, cy - h / 2, w, h, h / 2, kGlass);
  g->drawRoundRect(cx - w / 2, cy - h / 2, w, h, h / 2, border);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, text, cx, cy + 6, textColor);
}

void card(G* g, int x, int y, int w, int h, int r, bool selected) {
  g->fillRoundRect(x, y, w, h, r, selected ? kGlassHi : kGlass);
  g->drawRoundRect(x, y, w, h, r, selected ? kPurple : kGlassEdge);
  if (selected) g->drawRoundRect(x + 1, y + 1, w - 2, h - 2, r - 1, mix(kPurple, kGlassHi, 0.5f));
  g->drawFastHLine(x + r, y + 1, w - 2 * r, selected ? lighten(kPurple, 0.3f) : kGlassLine);
}

void roundButton(G* g, int cx, int cy, int r, uint16_t color, pa::Icon icon, int iconSize) {
  gradDisc(g, cx, cy, r, lighten(color, 0.12f), scale(color, 0.62f));
  pa::drawIcon(g, icon, cx, cy, iconSize ? iconSize : r, kWhite);
}

void roundButtonText(G* g, int cx, int cy, int r, uint16_t color, const char* text) {
  gradDisc(g, cx, cy, r, lighten(color, 0.12f), scale(color, 0.62f));
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, text, cx, cy + 6, kWhite);
}

void checkbox(G* g, int cx, int cy, int s, bool on) {
  const int x = cx - s / 2, y = cy - s / 2;
  if (on) {
    g->fillRoundRect(x, y, s, s, 4, kYellow);
    const int t = max(2, s / 8);
    for (int k = 0; k < t; ++k) {
      g->drawLine(x + s / 4, cy + k - 1, x + s * 5 / 12, cy + s / 5 + k - 1, kBlack);
      g->drawLine(x + s * 5 / 12, cy + s / 5 + k - 1, x + s * 3 / 4, cy - s / 5 + k - 1, kBlack);
    }
  } else {
    g->drawRoundRect(x, y, s, s, 4, kWhite);
    g->drawRoundRect(x + 1, y + 1, s - 2, s - 2, 3, kWhite);
  }
}

void toggle(G* g, int cx, int cy, bool on) {
  const int w = 48, h = 26;
  if (on) gradRect(g, cx - w / 2, cy - h / 2, w, h, h / 2, lighten(kPurple, 0.15f), scale(kPurple, 0.75f));
  else g->fillRoundRect(cx - w / 2, cy - h / 2, w, h, h / 2, kFaint);
  g->fillCircle(on ? cx + w / 2 - h / 2 : cx - w / 2 + h / 2, cy, h / 2 - 3, kWhite);
}

void bar(G* g, int x, int y, int w, int h, float frac, uint16_t color) {
  g->fillRoundRect(x, y, w, h, h / 2, pa::rgb(44, 38, 54));
  frac = constrain(frac, 0.0f, 1.0f);
  if (frac <= 0) return;
  const int fw = max(h, (int)(w * frac));
  gradRect(g, x, y, fw, h, h / 2, lighten(color, 0.18f), scale(color, 0.8f));
}

void dots(G* g, int cx, int y, int n, int sel, uint16_t on) {
  const int gap = n > 8 ? 12 : 14;
  const int x0 = cx - (n - 1) * gap / 2;
  for (int i = 0; i < n; ++i) {
    if (i == sel) g->fillCircle(x0 + i * gap, y, 4, on);
    else g->fillCircle(x0 + i * gap, y, 3, pa::rgb(70, 62, 82));
  }
}

void fit(G* g, const char* src, char* out, size_t n, int maxW) {
  strlcpy(out, src, n);
  if (txt::width(g, out) <= maxW) return;
  size_t len = strlen(out);
  while (len > 1) {
    --len;
    while (len > 0 && ((uint8_t)out[len] & 0xC0) == 0x80) --len;  // UTF-8 boundary
    out[len] = 0;
    char tmp[160];
    snprintf(tmp, sizeof(tmp), "%s...", out);
    if (txt::width(g, tmp) <= maxW) {
      strlcpy(out, tmp, n);
      return;
    }
  }
}

int chord(int r, int cy, int y) {
  const int d = y - cy;
  return d * d >= r * r ? 0 : (int)sqrtf((float)(r * r - d * d));
}

void arrows(G* g, int cx, int cy, int dx, uint16_t color) {
  // v3.8: anti-aliased, as in the mockups
  const uint32_t c = aa::rgb((color >> 11 & 31) * 255 / 31, (color >> 5 & 63) * 255 / 63, (color & 31) * 255 / 31);
  aa::tri(cx - dx, cy, cx - dx + 20, cy - 17, cx - dx + 20, cy + 17, c);
  aa::tri(cx + dx, cy, cx + dx - 20, cy - 17, cx + dx - 20, cy + 17, c);
  (void)g;
}

}  // namespace kit
