// -----------------------------------------------------------------------------
//  pet_art.cpp
// -----------------------------------------------------------------------------
#include "pet_art.h"

#include <math.h>

namespace pa {
namespace {

uint16_t gPal[128] = {0};
bool gHas[128] = {false};

constexpr uint16_t kRed = rgb(225, 45, 55);
constexpr uint16_t kGold = rgb(255, 200, 40);
constexpr uint16_t kBlue = rgb(50, 110, 235);
constexpr uint16_t kBlueDark = rgb(25, 60, 160);
constexpr uint16_t kGreen = rgb(60, 175, 80);
constexpr uint16_t kGreenDark = rgb(30, 110, 50);
constexpr uint16_t kBeanie = rgb(150, 90, 230);
constexpr uint16_t kBeanieDark = rgb(100, 55, 170);
constexpr uint16_t kGlass = rgb(15, 15, 20);
constexpr uint16_t kWhite = 0xFFFF;

const char* const* eyePatch(Eyes e, bool right) {
  using namespace art;
  switch (e) {
    case Eyes::Happy: return right ? kEyeHappyR : kEyeHappyL;
    case Eyes::Closed: return right ? kEyeClosedR : kEyeClosedL;
    case Eyes::Big: return right ? kEyeBigR : kEyeBigL;
    case Eyes::Sad: return right ? kEyeSadR : kEyeSadL;
    default: return right ? kEyeOpenR : kEyeOpenL;
  }
}

const char* const* mouthPatch(Mouth m) {
  using namespace art;
  switch (m) {
    case Mouth::Tongue: return kMouthTongue;
    case Mouth::Open: return kMouthOpen;
    case Mouth::Flat: return kMouthFlat;
    default: return kMouthSmile;
  }
}

// Runs of equal colour per row -> one fillRect each.
void drawRows(lgfx::LGFXBase* g, const char* const* rows, int w, int h, int x, int y, int s,
              bool flip) {
  for (int r = 0; r < h; ++r) {
    const char* row = rows[r];
    int c = 0;
    while (c < w) {
      const char k = row[c];
      int e = c + 1;
      while (e < w && row[e] == k) ++e;
      if (k != '.' && (uint8_t)k < 128 && gHas[(uint8_t)k]) {
        const int sx = flip ? x + (w - e) * s : x + c * s;
        g->fillRect(sx, y + r * s, (e - c) * s, s, gPal[(uint8_t)k]);
      }
      c = e;
    }
  }
}

// Art-pixel helpers for accessories (coordinates in sprite pixels).
struct Px {
  lgfx::LGFXBase* g;
  int x, y, s;
  void rect(float ax, float ay, float w, float h, uint16_t c) const {
    g->fillRect(x + (int)(ax * s), y + (int)(ay * s), (int)(w * s), (int)(h * s), c);
  }
  void tri(float x0, float y0, float x1, float y1, float x2, float y2, uint16_t c) const {
    g->fillTriangle(x + (int)(x0 * s), y + (int)(y0 * s), x + (int)(x1 * s), y + (int)(y1 * s),
                    x + (int)(x2 * s), y + (int)(y2 * s), c);
  }
  void circle(float cx, float cy, float r, uint16_t c) const {
    g->fillCircle(x + (int)(cx * s), y + (int)(cy * s), max(1, (int)(r * s)), c);
  }
};

}  // namespace

void begin() {
  for (const auto& e : art::kPalette) {
    const uint32_t c = e.rgb;
    gPal[(uint8_t)e.key] = rgb(c >> 16, (c >> 8) & 0xFF, c & 0xFF);
    gHas[(uint8_t)e.key] = true;
  }
}

uint16_t color(char key) { return (uint8_t)key < 128 ? gPal[(uint8_t)key] : 0; }

void drawSprite(lgfx::LGFXBase* g, const art::Sprite& sp, int x, int y, int s, bool flip) {
  drawRows(g, sp.rows, sp.w, sp.h, x, y, s, flip);
}

void drawSitting(lgfx::LGFXBase* g, int x, int y, int s, Eyes eyes, Mouth mouth, uint8_t acc,
                 bool crown) {
  using namespace art;
  drawRows(g, kSit.rows, kSit.w, kSit.h, x, y, s, false);
  const Px p{g, x, y, s};

  if (acc == 4) eyes = Eyes::Sunglasses;
  if (eyes != Eyes::Sunglasses) {
    drawRows(g, eyePatch(eyes, false), 4, 4, x + kEyeLX * s, y + kEyeY * s, s, false);
    drawRows(g, eyePatch(eyes, true), 4, 4, x + kEyeRX * s, y + kEyeY * s, s, false);
  }
  drawRows(g, mouthPatch(mouth), 4, 4, x + kMouthX * s, y + kMouthY * s, s, false);

  switch (acc) {
    case 1:  // red collar with a gold tag
      p.rect(kCollarX0, kCollarY, kCollarX1 - kCollarX0 + 1, 1, kRed);
      p.circle(16, kCollarY + 1.6f, 0.9f, kGold);
      break;
    case 2:  // blue bow tie
      p.tri(12, kCollarY - 1.2f, 12, kCollarY + 2.2f, 16, kCollarY + 0.5f, kBlue);
      p.tri(20, kCollarY - 1.2f, 20, kCollarY + 2.2f, 16, kCollarY + 0.5f, kBlue);
      p.rect(15, kCollarY - 0.3f, 2, 1.6f, kBlueDark);
      break;
    case 3:  // green bandana
      p.rect(kCollarX0 - 1, kCollarY, kCollarX1 - kCollarX0 + 3, 1, kGreenDark);
      p.tri(kCollarX0 - 1, kCollarY + 1, kCollarX1 + 2, kCollarY + 1, 16, kCollarY + 6, kGreen);
      p.circle(14, kCollarY + 2.5f, 0.35f, kWhite);
      p.circle(17.5f, kCollarY + 2.5f, 0.35f, kWhite);
      p.circle(16, kCollarY + 4, 0.35f, kWhite);
      break;
    case 4: {  // beanie + sunglasses
      p.rect(kEyeLX - 0.5f, kEyeY + 0.5f, 5, 3, kGlass);
      p.rect(kEyeRX - 0.5f, kEyeY + 0.5f, 5, 3, kGlass);
      p.rect(kEyeLX + 4.5f, kEyeY + 1, kEyeRX - kEyeLX - 5, 0.7f, kGlass);
      p.rect(kEyeLX + 0.5f, kEyeY + 1, 1, 0.8f, kWhite);
      p.rect(kEyeRX + 0.5f, kEyeY + 1, 1, 0.8f, kWhite);
      g->fillEllipse(x + 16 * s, y + (int)(4.2f * s), 8 * s, (int)(4.2f * s), kBeanie);
      p.rect(7.5f, 3.8f, 17, 2.2f, kBeanieDark);
      for (int i = 0; i < 4; ++i) p.rect(10 + i * 3.4f, 0.8f, 0.7f, 2.8f, kBeanieDark);
      p.circle(16, -0.6f, 1.6f, rgb(255, 120, 150));
      crown = false;
      break;
    }
    default: break;
  }

  if (crown) {
    const float b = kHeadTopY + 0.6f;
    p.rect(11, b - 2, 10, 2, kGold);
    p.tri(11, b - 2, 12.5f, b - 5.5f, 14, b - 2, kGold);
    p.tri(14, b - 2, 16, b - 6.5f, 18, b - 2, kGold);
    p.tri(18, b - 2, 19.5f, b - 5.5f, 21, b - 2, kGold);
    p.circle(16, b - 1, 0.8f, kRed);
    p.circle(12.5f, b - 5.5f, 0.6f, kWhite);
    p.circle(19.5f, b - 5.5f, 0.6f, kWhite);
  }
}

void drawHeart(lgfx::LGFXBase* g, int cx, int cy, int size, uint16_t c) {
  const int r = max(2, size / 4);
  g->fillCircle(cx - r, cy - r / 2, r, c);
  g->fillCircle(cx + r, cy - r / 2, r, c);
  g->fillTriangle(cx - 2 * r, cy - r / 4, cx + 2 * r, cy - r / 4, cx, cy + (int)(r * 1.9f), c);
}

void drawHeartOutline(lgfx::LGFXBase* g, int cx, int cy, int size, uint16_t c) {
  drawHeart(g, cx, cy, size, c);
  drawHeart(g, cx, cy + 1, size - 6, 0x0000);
}

void drawTennisBall(lgfx::LGFXBase* g, int cx, int cy, int r) {
  g->fillCircle(cx, cy, r, color('Y'));
  g->fillCircle(cx + r / 4, cy + r / 4, r * 2 / 3, color('Y'));
  g->drawArc(cx - r, cy, r, r - max(1, r / 6), -60, 60, kWhite);
  g->drawArc(cx + r, cy, r, r - max(1, r / 6), 120, 240, kWhite);
  g->drawCircle(cx, cy, r, color('y'));
}

void drawCushion(lgfx::LGFXBase* g, int cx, int cy, int w, int h) {
  g->fillEllipse(cx, cy, w / 2, h / 2, color('G'));
  g->fillEllipse(cx, cy + h / 5, w / 2 - 4, h / 3, color('g'));
  g->fillEllipse(cx, cy - h / 8, w / 2 - 10, h / 3, color('G'));
}

void drawTree(lgfx::LGFXBase* g, int x, int ground, int h) {
  const int tw = max(4, h / 8);
  g->fillRect(x - tw / 2, ground - h / 2, tw, h / 2, rgb(120, 75, 40));
  g->fillCircle(x, ground - h * 3 / 4, h / 3, kGreenDark);
  g->fillCircle(x - h / 6, ground - h * 2 / 3, h / 4, kGreen);
  g->fillCircle(x + h / 6, ground - h * 5 / 6, h / 5, rgb(90, 200, 100));
}

void drawIcon(lgfx::LGFXBase* g, Icon icon, int cx, int cy, int sz, uint16_t c) {
  const int h = sz / 2;
  switch (icon) {
    case Icon::Bowl:
      g->fillCircle(cx - h / 3, cy - h / 6, h / 5, rgb(160, 100, 50));
      g->fillCircle(cx + h / 4, cy - h / 5, h / 5, rgb(140, 85, 40));
      g->fillCircle(cx, cy - h / 3, h / 5, rgb(180, 115, 60));
      g->fillRect(cx - h, cy - h / 8, 2 * h, h / 5, c);
      g->fillTriangle(cx - h, cy, cx + h, cy, cx + h * 2 / 3, cy + h / 2, c);
      g->fillTriangle(cx - h, cy, cx - h * 2 / 3, cy + h / 2, cx + h * 2 / 3, cy + h / 2, c);
      break;
    case Icon::Ball:
      drawTennisBall(g, cx, cy, h * 3 / 4);
      break;
    case Icon::Tree:
      drawTree(g, cx, cy + h, sz);
      break;
    case Icon::Tub:
      g->fillRoundRect(cx - h, cy - h / 6, 2 * h, h * 2 / 3, h / 4, c);
      g->fillRect(cx - h * 2 / 3, cy + h / 2, h / 5, h / 4, c);
      g->fillRect(cx + h / 2, cy + h / 2, h / 5, h / 4, c);
      g->fillCircle(cx - h / 3, cy - h / 3, h / 5, kWhite);
      g->fillCircle(cx + h / 6, cy - h / 2, h / 6, rgb(180, 220, 255));
      g->fillCircle(cx + h / 2, cy - h / 3, h / 7, kWhite);
      break;
    case Icon::Heart:
      drawHeart(g, cx, cy, sz, c);
      break;
    case Icon::Trophy:
      g->fillRect(cx - h / 2, cy - h * 3 / 4, h, h * 3 / 4, c);
      g->fillCircle(cx, cy, h / 2, c);
      g->drawCircle(cx - h * 2 / 3, cy - h / 3, h / 4, c);
      g->drawCircle(cx + h * 2 / 3, cy - h / 3, h / 4, c);
      g->fillRect(cx - h / 8, cy + h / 3, h / 4, h / 3, c);
      g->fillRect(cx - h / 2, cy + h * 2 / 3, h, h / 5, c);
      break;
    case Icon::Bolt:
      g->fillTriangle(cx + h / 4, cy - h, cx - h / 2, cy + h / 8, cx + h / 8, cy + h / 8, c);
      g->fillTriangle(cx - h / 8, cy - h / 8, cx + h / 2, cy - h / 8, cx - h / 4, cy + h, c);
      break;
    case Icon::Gear:
      for (int i = 0; i < 8; ++i) {
        const float a = i * 3.14159f / 4;
        g->fillCircle(cx + (int)(cosf(a) * h * 0.75f), cy + (int)(sinf(a) * h * 0.75f), h / 5, c);
      }
      g->fillCircle(cx, cy, h * 3 / 4 - 1, c);
      g->fillCircle(cx, cy, h / 3, 0x0000);
      break;
    case Icon::Mic:
      g->fillRoundRect(cx - h / 3, cy - h, h * 2 / 3, h * 5 / 4, h / 3, c);
      g->drawArc(cx, cy - h / 6, h * 2 / 3, h * 2 / 3 - max(2, sz / 16), 0, 180, c);
      g->fillRect(cx - max(1, sz / 32), cy + h / 2, max(2, sz / 16), h / 3, c);
      g->fillRect(cx - h / 3, cy + h * 5 / 6, h * 2 / 3, max(2, sz / 16), c);
      break;
    case Icon::Bell:
      g->fillCircle(cx, cy - h / 6, h * 2 / 3, c);
      g->fillRect(cx - h * 2 / 3, cy - h / 6, h * 4 / 3, h / 2, c);
      g->fillRoundRect(cx - h * 7 / 8, cy + h / 3, h * 7 / 4, h / 5, 2, c);
      g->fillCircle(cx, cy + h * 2 / 3, h / 5, c);
      g->fillCircle(cx, cy - h * 7 / 8, h / 7, c);
      break;
    case Icon::Timer:
      g->fillCircle(cx, cy + h / 8, h * 7 / 8, c);
      g->fillCircle(cx, cy + h / 8, h * 5 / 8, 0x0000);
      g->drawLine(cx, cy + h / 8, cx, cy - h / 3, c);
      g->drawLine(cx, cy + h / 8, cx + h / 3, cy + h / 8, c);
      g->fillRect(cx - h / 4, cy - h, h / 2, h / 6, c);
      break;
    case Icon::Check: {
      const int t = max(3, sz / 9);
      for (int i = -t / 2; i <= t / 2; ++i) {
        g->drawLine(cx - h * 2 / 3, cy + i, cx - h / 6, cy + h / 2 + i, c);
        g->drawLine(cx - h / 6, cy + h / 2 + i, cx + h * 2 / 3, cy - h / 2 + i, c);
      }
      break;
    }
    case Icon::Cross: {
      const int t = max(3, sz / 9);
      for (int i = -t / 2; i <= t / 2; ++i) {
        g->drawLine(cx - h / 2 + i, cy - h / 2, cx + h / 2 + i, cy + h / 2, c);
        g->drawLine(cx + h / 2 + i, cy - h / 2, cx - h / 2 + i, cy + h / 2, c);
      }
      break;
    }
    case Icon::Moon:
      g->fillCircle(cx, cy, h, c);
      g->fillCircle(cx + h / 2, cy - h / 3, h * 5 / 6, 0x0000);
      break;
    case Icon::Sun:
      for (int i = 0; i < 8; ++i) {
        const float a = i * 3.14159f / 4;
        g->drawLine(cx + (int)(cosf(a) * h * 0.65f), cy + (int)(sinf(a) * h * 0.65f),
                    cx + (int)(cosf(a) * h), cy + (int)(sinf(a) * h), c);
      }
      g->fillCircle(cx, cy, h / 2, c);
      break;
    case Icon::Lock:
      g->fillRoundRect(cx - h * 2 / 3, cy - h / 6, h * 4 / 3, h, 3, c);
      g->drawArc(cx, cy - h / 6, h / 2, h / 2 - max(2, sz / 12), 180, 360, c);
      break;
    case Icon::Star:
      g->fillTriangle(cx, cy - h, cx - h * 3 / 5, cy + h * 4 / 5, cx + h * 3 / 5, cy + h * 4 / 5, c);
      g->fillTriangle(cx - h, cy - h / 4, cx + h, cy - h / 4, cx, cy + h / 3, c);
      break;
    default: break;
  }
}

}  // namespace pa
