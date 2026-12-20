// -----------------------------------------------------------------------------
//  pet_art.cpp
// -----------------------------------------------------------------------------
#include "pet_art.h"

#include <math.h>
#include <stdio.h>

#include "avatar.h"
#include "sprite_anim.h"
#include "ui_aa.h"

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
constexpr uint16_t kPinkHat = rgb(255, 92, 154);
constexpr uint16_t kYellowCoat = rgb(255, 205, 40);
constexpr uint16_t kYellowCoatDark = rgb(205, 150, 20);
constexpr uint16_t kScarf = rgb(215, 40, 50);
constexpr uint16_t kScarfDark = rgb(150, 25, 35);
constexpr uint16_t kBrown = rgb(140, 90, 50);
constexpr uint16_t kBrownDark = rgb(95, 58, 30);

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
              bool flip, bool flipY = false) {
  for (int r = 0; r < h; ++r) {
    const char* row = rows[flipY ? h - 1 - r : r];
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

bool gRealistic = true;

// Layer ids of the realistic avatar, resolved once.
struct Ids {
  bool ok = false;
  int tail[3], body, bodyPaw, earL, earR, paw, head, eye[5], lid[2], mouth[4], neck[9], hat[9], glasses, crown;
  int eventHat[5];
  int run[4], sleep;
};
Ids gIds;

const Ids& ids() {
  if (!gIds.ok) {
    char n[24];
    for (int i = 0; i < 3; ++i) {
      snprintf(n, sizeof(n), "sit_tail%d", i);
      gIds.tail[i] = av::find(n);
    }
    gIds.body = av::find("sit_body");
    gIds.bodyPaw = av::find("sit_bodypaw");
    gIds.earL = av::find("sit_earL");
    gIds.earR = av::find("sit_earR");
    gIds.lid[0] = av::find("lid1");
    gIds.lid[1] = av::find("lid2");
    static const char* const kEv[5] = {"", "hat_santa", "hat_witch", "hat_bunny", "acc5h"};
    for (int i = 0; i < 5; ++i) gIds.eventHat[i] = i ? av::find(kEv[i]) : -1;
    gIds.paw = av::find("sit_paw");
    gIds.head = av::find("sit_head");
    static const char* const kEyes[5] = {"eye_open", "eye_happy", "eye_closed", "eye_big", "eye_sad"};
    for (int i = 0; i < 5; ++i) gIds.eye[i] = av::find(kEyes[i]);
    static const char* const kMouths[4] = {"mouth_smile", "mouth_tongue", "mouth_open", "mouth_flat"};
    for (int i = 0; i < 4; ++i) gIds.mouth[i] = av::find(kMouths[i]);
    for (int i = 0; i < 9; ++i) {
      snprintf(n, sizeof(n), "acc%dn", i);
      gIds.neck[i] = av::find(n);
      snprintf(n, sizeof(n), "acc%dh", i);
      gIds.hat[i] = av::find(n);
    }
    gIds.glasses = av::find("acc4e");
    gIds.crown = av::find("crown");
    for (int i = 0; i < 4; ++i) {
      snprintf(n, sizeof(n), "run%d", i);
      gIds.run[i] = av::find(n);
    }
    gIds.sleep = av::find("sleep");
    gIds.ok = true;
  }
  return gIds;
}

// Blush, thermometer and sweat drop (art coordinates, shared by both styles).
void drawExtras(lgfx::LGFXBase* g, const Px& p, int x, int y, int s, const Pose& pose, bool real) {
  if (pose.blush) {
    if (real) {
      av::glow(x + 10 * s, y + (int)(11.8f * s), 2 * s, 255, 90, 120, 150);
      av::glow(x + 22 * s, y + (int)(11.8f * s), 2 * s, 255, 90, 120, 150);
    } else {
      p.rect(8.5f, 12.2f, 2, 1, rgb(255, 130, 150));
      p.rect(21.5f, 12.2f, 2, 1, rgb(255, 130, 150));
    }
  }
  if (pose.thermometer) {  // from the left corner of the mouth
    const float my = real ? 13.6f : 15.0f, mx = real ? 14.6f : 14.0f;
    g->drawLine(x + (int)(mx * s), y + (int)(my * s), x + 7 * s, y + (int)((my + 3) * s), kWhite);
    g->drawLine(x + (int)(mx * s), y + (int)(my * s) + 1, x + 7 * s, y + (int)((my + 3) * s) + 1, kWhite);
    p.circle(7, my + 3, 0.9f, kRed);
  }
  if (pose.sweat) {
    p.circle(24.5f, 6.5f, 0.9f, rgb(150, 210, 255));
    p.tri(23.7f, 6.2f, 25.3f, 6.2f, 24.5f, 4.4f, rgb(150, 210, 255));
  }
}

}  // namespace

void setRealistic(bool on) { gRealistic = on; }
bool realistic() { return gRealistic && av::ready(); }

void begin() {
  for (const auto& e : art::kPalette) {
    const uint32_t c = e.rgb;
    gPal[(uint8_t)e.key] = rgb(c >> 16, (c >> 8) & 0xFF, c & 0xFF);
    gHas[(uint8_t)e.key] = true;
  }
}

uint16_t color(char key) { return (uint8_t)key < 128 ? gPal[(uint8_t)key] : 0; }

void drawSprite(lgfx::LGFXBase* g, const art::Sprite& sp, int x, int y, int s, bool flip,
                bool flipY) {
  drawRows(g, sp.rows, sp.w, sp.h, x, y, s, flip, flipY);
}


// ---- v3.9: Pepita from the mockups (tools/render_lab, rnd::) ----------------------------------
// All renders come from the same mockup screen scale: the "normale" pose is
// 238 px tall where the avatar box (32 art px) is 224 px (scale 7).
namespace {
constexpr float kRenderPerArtPx = 1.06f / 238.0f;   // render scale per avatar box px
float renderScale(int s) { return 32 * s * kRenderPerArtPx; }

const char* sitRender(Eyes eyes, Mouth mouth, uint8_t acc) {
  if (acc >= 4 && acc <= 8) {
    static const char* const kA[] = {"acc4", "acc5", "acc6", "acc7", "acc8"};
    return kA[acc - 4];
  }
  if (eyes == Eyes::Happy && mouth == Mouth::Tongue) return "felice";
  if (eyes == Eyes::Big) return "curiosa";
  return "normale";
}
}  // namespace

void drawRun(lgfx::LGFXBase* g, int x, int y, int s, int frame, bool flip, bool upsideDown) {
  if (realistic()) {
    // v3.9: the mockup's walking / belly-up Pepita (box 36 x 24 art px)
    // v3.10: running = the asset pack's "run" loop (6 frames, 10 fps)
    if (!upsideDown && anim::drawLoop("run", x + 18 * s, y + 24 * s, renderScale(s) * anim::kToRender, flip)) return;
    const char* n = upsideDown ? "morto" : "passeggiata";
    if (rnd::drawScaled(n, x + 18 * s, y + 24 * s, renderScale(s), 255, flip)) return;
    // Belly up, the painted ground shadow would float above her: clip it off.
    if (upsideDown) av::setClipTop(y + s * 5 / 2);
    av::drawLayer(ids().run[frame & 3], x, y, s / 8.0f, av::kRunW, av::kRunH, flip, upsideDown);
    if (upsideDown) av::setClipTop(0);
    return;
  }
  // Frames 1 and 3 mix the body/tail of one sprite with the legs of the other:
  // four distinct steps out of two drawings.
  const char* rows[24];
  frame &= 3;
  for (int r = 0; r < 24; ++r) {
    const bool legs = r >= 15;
    bool second;
    switch (frame) {
      case 0: second = false; break;
      case 1: second = legs; break;
      case 2: second = true; break;
      default: second = !legs; break;
    }
    rows[r] = second ? art::kRun2.rows[r] : art::kRun.rows[r];
  }
  drawRows(g, rows, 36, 24, x, y, s, flip, upsideDown);
}

void drawSitting(lgfx::LGFXBase* g, int x, int y, int s, Eyes eyes, Mouth mouth, uint8_t acc,
                 bool crown) {
  drawSitting(g, x, y, s, eyes, mouth, acc, crown, Pose());
}

void drawSleeping(lgfx::LGFXBase* g, int x, int y, int s) {
  if (realistic()) {
    // v3.9: curled up on her cushion as in the mockup (box 36 x 18 art px)
    if (rnd::drawScaled("stanca", x + 18 * s, y + 18 * s + 3 * s, renderScale(s))) return;
    av::drawLayer(ids().sleep, x, y, s / 8.0f, av::kSleepW, av::kSleepH);
    return;
  }
  drawSprite(g, art::kSleep, x, y, s);
}

void drawSitting(lgfx::LGFXBase* g, int x, int y, int s, Eyes eyes, Mouth mouth, uint8_t acc,
                 bool crown, const Pose& pose) {
  using namespace art;
  const Px p{g, x, y, s};
  if (realistic()) {
    // v3.9: the mockup render, bottom of the avatar box = her paws
    const char* n = sitRender(eyes, mouth, acc);
    const float rk = renderScale(s) * (n[0] == 'a' ? 0.72f : 1.0f);
    const bool santa = (EventHat)pose.eventHat == EventHat::Santa && acc != 4 && acc != 5 && acc != 6 && acc != 8;
    // v3.10: sitting quietly = the asset pack's "idle" loop (the Santa hat is fitted on the static pose)
    if (n[0] == 'n' && !santa && anim::drawLoop("idle", x + 16 * s, y + 32 * s, rk * anim::kToRender)) return;
    if (rnd::drawScaled(n, x + 16 * s, y + 32 * s, rk)) {
      if (n[0] == 'n' && (EventHat)pose.eventHat == EventHat::Santa && acc != 4 && acc != 5 && acc != 6 && acc != 8)
        rnd::drawWith("santa", n, x + 16 * s, y + 32 * s, rk);   // the mockup's Santa hat
      return;
    }
    const Ids& I = ids();
    const float k = s / 8.0f;
    const int B = av::kSitBox;
    auto L = [&](int id) { av::drawLayer(id, x, y, k, B, B); };
    auto ear = [&](int id, float pivX, float rot) {
      av::Place pl;
      pl.x = x + (int)lroundf(pose.lookX), pl.y = y + (int)lroundf(pose.lookY), pl.k = k, pl.bw = B, pl.bh = B;
      pl.pivX = pivX, pl.pivY = av::kEarPivotY, pl.rot = rot, pl.sy = pose.earStretch;
      pl.filter = true;  // always bilinear: no change of look when they start to move
      av::draw(id, pl);
    };
    if (pose.tail != 127) L(I.tail[pose.tail < -0.5f ? 0 : pose.tail > 0.5f ? 2 : 1]);
    L(pose.pawUp ? I.bodyPaw : I.body);
    if (acc < 9 && I.neck[acc] >= 0) L(I.neck[acc]);
    // The head (ears, face, hats) may turn a little towards the tilt: parallax.
    const int hx = x + (int)lroundf(pose.lookX), hy = y + (int)lroundf(pose.lookY);
    auto H = [&](int id) { av::drawLayer(id, hx, hy, k, B, B); };
    ear(I.earL, av::kEarPivotLX, pose.earL);
    ear(I.earR, av::kEarPivotRX, -pose.earR);
    if (pose.pawUp) L(I.paw);
    H(I.head);
    int e = 0;
    switch (eyes) {
      case Eyes::Happy: e = 1; break;
      case Eyes::Closed: e = 2; break;
      case Eyes::Big: e = 3; break;
      case Eyes::Sad: e = 4; break;
      default: break;
    }
    H(I.eye[e]);
    if (e == 0 && pose.lids >= 1 && pose.lids <= 2) H(I.lid[pose.lids - 1]);
    H(I.mouth[(int)mouth & 3]);
    if (acc == 4 || eyes == Eyes::Sunglasses) H(I.glasses);
    const bool hat = acc < 9 && I.hat[acc] >= 0;
    if (hat) H(I.hat[acc]);
    if (!hat && pose.eventHat && pose.eventHat < 5) H(I.eventHat[pose.eventHat]);
    if (crown && !hat && !pose.eventHat) H(I.crown);
    drawExtras(g, p, x, y, s, pose, true);
    return;
  }
  // Fluffy tail peeking out on the right, behind the body.
  if (pose.tail != 127) {
    const float t = pose.tail;
    p.circle(27.5f + t * 0.4f, 24.5f, 2.6f, color('K'));
    p.circle(28.5f + t * 0.8f, 22.0f, 2.4f, color('K'));
    p.circle(27.5f + t * 0.4f, 24.5f, 1.9f, color('R'));
    p.circle(28.5f + t * 0.8f, 22.0f, 1.7f, color('O'));
  }
  if (pose.pawUp) {
    // Copy of the sprite without the right front foot, then the raised paw.
    static char buf[4][40];
    const char* rows[32];
    for (int r = 0; r < 32; ++r) rows[r] = kSit.rows[r];
    for (int r = 28; r < 32; ++r) {
      strlcpy(buf[r - 28], kSit.rows[r], sizeof(buf[0]));
      for (int c = 17; c < 24; ++c) buf[r - 28][c] = '.';
      rows[r] = buf[r - 28];
    }
    drawRows(g, rows, kSit.w, kSit.h, x, y, s, false);
  } else {
    drawRows(g, kSit.rows, kSit.w, kSit.h, x, y, s, false);
  }

  if (acc == 4) eyes = Eyes::Sunglasses;
  if (eyes == Eyes::Open && pose.lids >= 2) eyes = Eyes::Closed;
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
    case 5:  // party hat, pink and yellow stripes
      p.tri(11.5f, 3.2f, 20.5f, 3.2f, 16, -7, kPinkHat);
      p.tri(13.2f, -0.2f, 18.8f, -0.2f, 16, -7, kGold);
      p.tri(14.6f, -3.6f, 17.4f, -3.6f, 16, -7, kPinkHat);
      p.circle(16, -7.2f, 1.4f, kWhite);
      p.rect(11, 2.6f, 10, 0.9f, kGold);
      crown = false;
      break;
    case 6: {  // flower crown
      static const uint16_t petals[] = {rgb(255, 120, 170), rgb(255, 220, 80), rgb(170, 130, 255),
                                        rgb(255, 255, 255)};
      for (int i = 0; i < 6; ++i) {
        const float fx = 9.5f + i * 2.6f;
        const float fy = 2.8f - (i == 0 || i == 5 ? -1.0f : (i == 1 || i == 4 ? 0.2f : 0.6f));
        p.circle(fx + 1.2f, fy + 0.6f, 0.7f, kGreen);
        p.circle(fx, fy, 1.25f, petals[i % 4]);
        p.circle(fx, fy, 0.45f, kGold);
      }
      crown = false;
      break;
    }
    case 7:  // red scarf with a hanging end
      p.rect(kCollarX0 - 1, kCollarY - 0.5f, kCollarX1 - kCollarX0 + 3, 2.2f, kScarf);
      p.rect(kCollarX0 - 1, kCollarY + 1.2f, kCollarX1 - kCollarX0 + 3, 0.5f, kScarfDark);
      p.rect(18.5f, kCollarY + 1, 2.6f, 6, kScarf);
      p.rect(18.5f, kCollarY + 6.4f, 2.6f, 0.8f, kScarfDark);
      for (int i = 0; i < 3; ++i) p.rect(18.7f + i * 0.9f, kCollarY + 7.2f, 0.4f, 1.0f, kScarf);
      break;
    case 8:  // yellow raincoat + sou'wester hat
      p.rect(9.5f, kCollarY + 0.5f, 13, 9, kYellowCoat);
      p.tri(9.5f, kCollarY + 0.5f, 6.5f, kCollarY + 9.5f, 9.5f, kCollarY + 9.5f, kYellowCoat);
      p.tri(22.5f, kCollarY + 0.5f, 25.5f, kCollarY + 9.5f, 22.5f, kCollarY + 9.5f, kYellowCoat);
      p.rect(15.6f, kCollarY + 0.5f, 0.8f, 9, kYellowCoatDark);
      p.circle(14.6f, kCollarY + 3, 0.5f, kYellowCoatDark);
      p.circle(14.6f, kCollarY + 6, 0.5f, kYellowCoatDark);
      p.rect(9.5f, kCollarY + 0.2f, 13, 0.9f, kYellowCoatDark);
      p.rect(5.5f, 2.6f, 21, 1.6f, kYellowCoat);
      p.rect(5.5f, 3.8f, 21, 0.5f, kYellowCoatDark);
      g->fillEllipse(x + 16 * s, y + (int)(2.0f * s), (int)(5.5f * s), (int)(3.4f * s), kYellowCoat);
      crown = false;
      break;
    default: break;
  }

  const bool hatAcc = acc == 4 || acc == 5 || acc == 6 || acc == 8;
  if (!hatAcc && pose.eventHat) {
    crown = false;
    switch ((EventHat)pose.eventHat) {
      case EventHat::Santa:
        p.tri(10.5f, 3.4f, 21.5f, 3.4f, 19, -4.5f, kRed);
        p.tri(19, -4.5f, 21.5f, 3.4f, 23.5f, -1.5f, kRed);
        p.rect(9.5f, 2.6f, 13, 1.8f, kWhite);
        p.circle(23.6f, -1.4f, 1.3f, kWhite);
        break;
      case EventHat::Witch:
        p.rect(6.5f, 3.0f, 19, 1.3f, rgb(70, 40, 100));
        p.tri(11, 3.2f, 21, 3.2f, 18.5f, -7, rgb(85, 50, 120));
        p.tri(18.5f, -7, 17.6f, -4.5f, 21.5f, -8.2f, rgb(85, 50, 120));
        p.rect(11.6f, 1.6f, 9, 1.2f, rgb(245, 130, 30));
        break;
      case EventHat::Bunny:
        p.circle(12.5f, -1.5f, 1.6f, kWhite);
        p.rect(10.9f, -5.5f, 3.2f, 4, kWhite);
        p.circle(19.5f, -1.5f, 1.6f, kWhite);
        p.rect(17.9f, -5.5f, 3.2f, 4, kWhite);
        p.rect(11.9f, -4.8f, 1.2f, 3.6f, rgb(255, 150, 180));
        p.rect(18.9f, -4.8f, 1.2f, 3.6f, rgb(255, 150, 180));
        p.rect(9.5f, 2.6f, 13, 0.8f, rgb(255, 150, 180));
        break;
      case EventHat::Party:
        p.tri(11.5f, 3.2f, 20.5f, 3.2f, 16, -7, kPinkHat);
        p.tri(13.2f, -0.2f, 18.8f, -0.2f, 16, -7, kGold);
        p.tri(14.6f, -3.6f, 17.4f, -3.6f, 16, -7, kPinkHat);
        p.circle(16, -7.2f, 1.4f, kWhite);
        break;
      default: break;
    }
  }

  if (pose.pawUp) {  // raised right paw at chest height
    p.circle(21.5f, 21.5f, 2.9f, color('K'));
    p.circle(21.5f, 21.5f, 2.2f, color('W'));
    p.rect(20.3f, 22.2f, 0.4f, 1.3f, color('w'));
    p.rect(22.1f, 22.2f, 0.4f, 1.3f, color('w'));
  }
  drawExtras(g, p, x, y, s, pose, false);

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

void drawCushion(lgfx::LGFXBase* g, int cx, int cy, int w, int h, uint8_t style) {
  uint16_t c = color('G'), d = color('g');
  if (style == 1) { c = rgb(80, 130, 230); d = rgb(45, 80, 170); }
  else if (style == 2) { c = rgb(240, 130, 175); d = rgb(190, 80, 125); }
  g->fillEllipse(cx, cy, w / 2, h / 2, c);
  g->fillEllipse(cx, cy + h / 5, w / 2 - 4, h / 3, d);
  g->fillEllipse(cx, cy - h / 8, w / 2 - 10, h / 3, c);
}

void drawRug(lgfx::LGFXBase* g, int cx, int cy, int w, int h) {
  g->fillEllipse(cx, cy, w / 2, h / 2, rgb(150, 60, 70));
  g->fillEllipse(cx, cy, w / 2 - 8, h / 2 - 5, rgb(205, 95, 90));
  g->fillEllipse(cx, cy, w / 2 - 20, h / 2 - 11, rgb(240, 180, 110));
  g->fillEllipse(cx, cy, w / 2 - 32, max(2, h / 2 - 17), rgb(205, 95, 90));
}

void drawBone(lgfx::LGFXBase* g, int cx, int cy, int len, uint16_t c) {
  const int r = max(3, len / 6);
  g->fillRect(cx - len / 2, cy - r / 2, len, r, c);
  g->fillCircle(cx - len / 2, cy - r / 2, r * 2 / 3 + 1, c);
  g->fillCircle(cx - len / 2, cy + r / 2, r * 2 / 3 + 1, c);
  g->fillCircle(cx + len / 2, cy - r / 2, r * 2 / 3 + 1, c);
  g->fillCircle(cx + len / 2, cy + r / 2, r * 2 / 3 + 1, c);
}

void drawKennel(lgfx::LGFXBase* g, int cx, int ground, int sz) {
  const int w = sz, h = sz * 3 / 4;
  g->fillRect(cx - w / 2, ground - h, w, h, kBrown);
  for (int i = 1; i < 4; ++i) g->drawFastHLine(cx - w / 2, ground - h + i * h / 4, w, kBrownDark);
  g->fillTriangle(cx - w / 2 - 8, ground - h, cx + w / 2 + 8, ground - h, cx, ground - h - sz / 2,
                  kScarf);
  g->fillTriangle(cx - w / 2 + 2, ground - h - 2, cx + w / 2 - 2, ground - h - 2, cx,
                  ground - h - sz / 2 + 8, kScarfDark);
  g->fillRoundRect(cx - w / 4, ground - h * 2 / 3, w / 2, h * 2 / 3, w / 4, 0x0000);
  g->fillRoundRect(cx - w / 6, ground - h - sz / 5 - 4, w / 3, sz / 7, 2, kGold);
}

void drawGift(lgfx::LGFXBase* g, int cx, int cy, int sz) {
  const int h = sz / 2;
  g->fillRect(cx - h, cy - h / 3, 2 * h, h * 4 / 3, rgb(90, 160, 255));
  g->fillRect(cx - h - 3, cy - h * 2 / 3, 2 * h + 6, h / 3 + 2, rgb(120, 185, 255));
  g->fillRect(cx - h / 6, cy - h * 2 / 3, h / 3, h * 5 / 3, kPinkHat);
  g->fillEllipse(cx - h / 3, cy - h * 5 / 6, h / 3, h / 5, kPinkHat);
  g->fillEllipse(cx + h / 3, cy - h * 5 / 6, h / 3, h / 5, kPinkHat);
  g->fillCircle(cx, cy - h * 3 / 4, h / 7 + 1, rgb(200, 50, 110));
}

void drawCloud(lgfx::LGFXBase* g, int cx, int cy, int sz, uint16_t c) {
  const int r = sz / 4;
  g->fillCircle(cx - r, cy, r, c);
  g->fillCircle(cx + r, cy, r * 5 / 6, c);
  g->fillCircle(cx, cy - r / 2, r * 6 / 5, c);
  g->fillRoundRect(cx - 2 * r, cy, 4 * r, r, r / 2, c);
}

void drawFlower(lgfx::LGFXBase* g, int cx, int cy, int r, uint16_t petal) {
  for (int i = 0; i < 5; ++i) {
    const float a = i * 1.2566f;
    g->fillCircle(cx + (int)(cosf(a) * r), cy + (int)(sinf(a) * r), r * 2 / 3 + 1, petal);
  }
  g->fillCircle(cx, cy, r * 2 / 3, kGold);
}

void drawLeaf(lgfx::LGFXBase* g, int cx, int cy, int sz, float ang, uint16_t c) {
  const float ca = cosf(ang), sa = sinf(ang);
  const int lx = (int)(ca * sz), ly = (int)(sa * sz);
  const int wx = (int)(-sa * sz / 3), wy = (int)(ca * sz / 3);
  g->fillTriangle(cx - lx, cy - ly, cx + lx, cy + ly, cx + wx, cy + wy, c);
  g->fillTriangle(cx - lx, cy - ly, cx + lx, cy + ly, cx - wx, cy - wy, c);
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
    case Icon::Bag:
      g->fillRoundRect(cx - h * 3 / 4, cy - h / 3, h * 3 / 2, h * 4 / 3, h / 5, c);
      g->drawArc(cx, cy - h / 3, h * 2 / 5, h * 2 / 5 - max(2, sz / 14), 180, 360, c);
      g->fillCircle(cx, cy + h / 4, h / 5, 0x0000);
      break;
    case Icon::Calendar:
      g->fillRoundRect(cx - h * 4 / 5, cy - h * 3 / 5, h * 8 / 5, h * 3 / 2, h / 6, c);
      g->fillRect(cx - h * 3 / 5, cy - h / 5, h * 6 / 5, h, 0x0000);
      for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 2; ++j)
          g->fillRect(cx - h / 2 + i * h * 2 / 5, cy + j * h * 2 / 5, h / 4, h / 4, c);
      g->fillRect(cx - h / 2, cy - h * 4 / 5, h / 6, h / 3, c);
      g->fillRect(cx + h / 3, cy - h * 4 / 5, h / 6, h / 3, c);
      break;
    case Icon::Note:
      g->fillRoundRect(cx - h * 2 / 3, cy - h, h * 4 / 3, h * 2, h / 6, c);
      for (int i = 0; i < 4; ++i)
        g->fillRect(cx - h / 2, cy - h * 3 / 5 + i * h * 2 / 5, i == 3 ? h * 3 / 5 : h, max(2, sz / 16), 0x0000);
      break;
    case Icon::Paw:
      g->fillEllipse(cx, cy + h / 4, h / 2, h * 2 / 5, c);
      g->fillCircle(cx - h * 3 / 5, cy - h / 5, h / 5, c);
      g->fillCircle(cx - h / 5, cy - h / 2, h / 5, c);
      g->fillCircle(cx + h / 5, cy - h / 2, h / 5, c);
      g->fillCircle(cx + h * 3 / 5, cy - h / 5, h / 5, c);
      break;
    case Icon::Coin:
      g->fillCircle(cx, cy, h, kGold);
      g->fillCircle(cx, cy, h * 3 / 4, rgb(255, 225, 90));
      g->fillEllipse(cx, cy, h / 4, h / 2, kGold);
      g->fillCircle(cx - h / 3, cy - h / 3, max(1, h / 7), kWhite);
      break;
    case Icon::Medic:
      g->fillRoundRect(cx - h, cy - h, 2 * h, 2 * h, h / 3, kWhite);
      g->fillRect(cx - h / 5, cy - h * 2 / 3, h * 2 / 5, h * 4 / 3, c);
      g->fillRect(cx - h * 2 / 3, cy - h / 5, h * 4 / 3, h * 2 / 5, c);
      break;
    case Icon::Drop:
      g->fillCircle(cx, cy + h / 4, h * 3 / 5, c);
      g->fillTriangle(cx - h * 3 / 5 + 1, cy + h / 6, cx + h * 3 / 5 - 1, cy + h / 6, cx, cy - h, c);
      g->fillCircle(cx - h / 4, cy + h / 4, max(1, h / 7), kWhite);
      break;
    case Icon::Dice: {
      g->fillRoundRect(cx - h * 4 / 5, cy - h * 4 / 5, h * 8 / 5, h * 8 / 5, h / 4, c);
      const int d = h / 2, r = max(2, h / 6);
      g->fillCircle(cx - d, cy - d, r, 0x0000);
      g->fillCircle(cx, cy, r, 0x0000);
      g->fillCircle(cx + d, cy + d, r, 0x0000);
      break;
    }
    case Icon::Gift:
      drawGift(g, cx, cy + h / 6, sz);
      break;
    case Icon::Cloud:
      drawCloud(g, cx, cy + h / 5, sz, c);
      break;
    case Icon::Phone:
      g->fillRoundRect(cx - h / 2, cy - h, h, 2 * h, h / 5, c);
      g->fillRect(cx - h * 2 / 5, cy - h * 4 / 5, h * 4 / 5, h * 3 / 2, 0x0000);
      g->fillCircle(cx, cy + h * 5 / 6, max(1, h / 10), 0x0000);
      break;
    case Icon::Gamepad:
      g->fillRoundRect(cx - h, cy - h / 2, 2 * h, h, h / 2, c);
      g->fillRect(cx - h * 3 / 5, cy - h / 12 - 1, h / 2, max(2, h / 6), 0x0000);
      g->fillRect(cx - h * 2 / 5 - 1, cy - h / 4, max(2, h / 6), h / 2, 0x0000);
      g->fillCircle(cx + h / 3, cy - h / 8, max(2, h / 8), 0x0000);
      g->fillCircle(cx + h * 3 / 5, cy + h / 8, max(2, h / 8), 0x0000);
      break;
    case Icon::List:
      for (int i = 0; i < 3; ++i) {
        const int yy = cy - h * 2 / 3 + i * h * 2 / 3;
        g->fillRoundRect(cx - h, yy - h / 5, h * 2 / 5, h * 2 / 5, 2, c);
        g->fillRect(cx - h / 3, yy - max(1, sz / 20), h * 4 / 3, max(2, sz / 10), c);
      }
      break;
    case Icon::Sunrise:
      g->fillArc(cx, cy + h / 4, h * 2 / 3, 0, 180, 360, c);   // upper half only (no black cut-out)
      g->fillRect(cx - h, cy + h / 4, 2 * h, max(2, sz / 14), c);
      for (int i = 0; i < 5; ++i) {
        const float a = 3.14159f + i * 3.14159f / 4;
        g->drawLine(cx + (int)(cosf(a) * h * 0.8f), cy + h / 4 + (int)(sinf(a) * h * 0.8f),
                    cx + (int)(cosf(a) * h), cy + h / 4 + (int)(sinf(a) * h), c);
      }
      break;
    // ---- v3.4 glass UI icons ----
    case Icon::Wrench: {
      const int t = max(3, sz / 7);
      for (int k = -t / 2; k <= t / 2; ++k) g->drawLine(cx - h * 2 / 3 + k, cy + h * 2 / 3, cx + h / 5 + k, cy - h / 5, c);
      g->fillArc(cx + h / 3, cy - h / 3, h / 2, h / 4, 0, 270, c);   // open jaw towards the top right
      g->fillCircle(cx - h * 2 / 3, cy + h * 2 / 3, t * 2 / 3 + 1, c);
      break;
    }
    case Icon::Brain:
      g->fillCircle(cx - h / 3, cy - h / 4, h / 2, c);
      g->fillCircle(cx + h / 3, cy - h / 4, h / 2, c);
      g->fillCircle(cx - h / 2, cy + h / 4, h * 2 / 5, c);
      g->fillCircle(cx + h / 2, cy + h / 4, h * 2 / 5, c);
      g->fillCircle(cx, cy + h / 3, h * 2 / 5, c);
      g->drawFastVLine(cx, cy - h * 2 / 3, h * 4 / 3, rgb(120, 40, 80));
      g->drawArc(cx - h / 3, cy, h / 4, h / 4 - 1, 180, 360, rgb(120, 40, 80));
      g->drawArc(cx + h / 3, cy - h / 4, h / 4, h / 4 - 1, 0, 180, rgb(120, 40, 80));
      break;
    case Icon::Chef:
      g->fillCircle(cx - h / 2, cy - h / 4, h / 2, c);
      g->fillCircle(cx + h / 2, cy - h / 4, h / 2, c);
      g->fillCircle(cx, cy - h / 2, h * 3 / 5, c);
      g->fillRect(cx - h / 2 - 1, cy - h / 6, h + 2, h * 2 / 3, c);
      g->fillRoundRect(cx - h * 2 / 3, cy + h / 2, h * 4 / 3, h / 3 + 1, 2, c);
      break;
    case Icon::Laptop:
      g->drawRoundRect(cx - h * 2 / 3, cy - h * 2 / 3, h * 4 / 3, h, 3, c);
      g->drawRoundRect(cx - h * 2 / 3 + 1, cy - h * 2 / 3 + 1, h * 4 / 3 - 2, h - 2, 2, c);
      g->fillRoundRect(cx - h, cy + h / 2, 2 * h, max(3, h / 5), 2, c);
      break;
    case Icon::Flame:
      g->fillCircle(cx, cy + h / 4, h * 3 / 5, c);
      g->fillTriangle(cx - h * 3 / 5, cy + h / 5, cx + h * 3 / 5, cy + h / 5, cx + h / 6, cy - h, c);
      g->fillCircle(cx, cy + h / 3, h / 3, rgb(255, 210, 60));
      break;
    case Icon::Tomato:
      g->fillEllipse(cx, cy + h / 6, h * 4 / 5, h * 2 / 3 + 1, c);
      g->fillCircle(cx - h / 3, cy - h / 6, h / 6, rgb(255, 150, 130));
      g->fillTriangle(cx - h / 2, cy - h / 2, cx + h / 2, cy - h / 2, cx, cy - h / 4, rgb(70, 170, 70));
      g->fillRect(cx - 1, cy - h, 3, h / 2, rgb(70, 170, 70));
      break;
    case Icon::Shop:
      g->fillRect(cx - h * 3 / 4, cy - h / 6, h * 3 / 2, h, c);
      for (int i = 0; i < 4; ++i) {
        const int x = cx - h + i * h / 2;
        g->fillArc(x + h / 4, cy - h / 3, h / 4, 0, 0, 180, i % 2 ? kWhite : c);
        g->fillRect(x, cy - h * 3 / 4, h / 2, h * 5 / 12, i % 2 ? kWhite : c);
      }
      g->fillRect(cx - h / 5, cy + h / 4, h * 2 / 5, h * 7 / 12, rgb(60, 40, 50));
      break;
    case Icon::Info:
      g->drawCircle(cx, cy, h, c);
      g->drawCircle(cx, cy, h - 1, c);
      g->fillCircle(cx, cy - h / 2, max(1, h / 7), c);
      g->fillRect(cx - max(1, h / 8), cy - h / 5, max(2, h / 4), h * 3 / 4, c);
      break;
    case Icon::Globe:
      g->drawCircle(cx, cy, h, c);
      g->drawCircle(cx, cy, h - 1, c);
      g->drawEllipse(cx, cy, h / 2, h, c);
      g->drawFastHLine(cx - h, cy, 2 * h, c);
      g->drawFastHLine(cx - h * 4 / 5, cy - h / 2, h * 8 / 5, c);
      g->drawFastHLine(cx - h * 4 / 5, cy + h / 2, h * 8 / 5, c);
      break;
    case Icon::Wifi:
      for (int i = 0; i < 3; ++i) {
        const int r = h / 3 + i * h / 3 + 1;
        g->fillArc(cx, cy + h / 2, r, r - max(2, h / 6), 225, 315, c);
      }
      g->fillCircle(cx, cy + h / 2, max(2, h / 6), c);
      break;
    case Icon::Speaker:
      g->fillRect(cx - h, cy - h / 3, h / 2, h * 2 / 3, c);
      g->fillTriangle(cx - h / 2, cy - h / 3, cx, cy - h, cx, cy + h, c);
      g->fillTriangle(cx - h / 2, cy - h / 3, cx - h / 2, cy + h / 3, cx, cy + h, c);
      g->drawArc(cx + h / 6, cy, h / 2, h / 2 - 2, 300, 60, c);
      g->drawArc(cx + h / 6, cy, h * 9 / 10, h * 9 / 10 - 2, 300, 60, c);
      break;
    case Icon::Play:
      g->fillTriangle(cx - h / 2, cy - h * 2 / 3, cx - h / 2, cy + h * 2 / 3, cx + h * 2 / 3, cy, c);
      break;
    case Icon::Pause:
      g->fillRoundRect(cx - h / 2, cy - h * 2 / 3, h / 3 + 1, h * 4 / 3, 2, c);
      g->fillRoundRect(cx + h / 6, cy - h * 2 / 3, h / 3 + 1, h * 4 / 3, 2, c);
      break;
    case Icon::Stop:
      g->fillRoundRect(cx - h / 2, cy - h / 2, h, h, max(2, h / 5), c);
      break;
    case Icon::Smile:
      g->fillCircle(cx, cy, h, c);
      g->fillCircle(cx - h / 3, cy - h / 4, max(1, h / 7), rgb(60, 40, 20));
      g->fillCircle(cx + h / 3, cy - h / 4, max(1, h / 7), rgb(60, 40, 20));
      g->fillArc(cx, cy + h / 8, h / 2, h / 2 - max(2, h / 6), 20, 160, rgb(60, 40, 20));
      break;
    case Icon::Hanger:
      g->drawArc(cx, cy - h * 2 / 3, h / 4, h / 4 - 2, 180, 90, c);
      g->drawLine(cx, cy - h / 2, cx, cy - h / 4, c);
      for (int k = 0; k < 2; ++k) {
        g->drawLine(cx, cy - h / 4 + k, cx - h, cy + h / 2 + k, c);
        g->drawLine(cx, cy - h / 4 + k, cx + h, cy + h / 2 + k, c);
      }
      g->fillRect(cx - h, cy + h / 2, 2 * h, 2, c);
      break;
    case Icon::Coffee:
      g->fillRoundRect(cx - h * 2 / 3, cy - h / 4, h, h * 3 / 4 + 2, 3, c);
      g->drawArc(cx + h / 3, cy + h / 8, h / 4, h / 4 - 2, 270, 90, c);
      for (int i = -1; i <= 1; ++i) g->drawLine(cx - h / 6 + i * h / 4, cy - h * 3 / 4, cx - h / 6 + i * h / 4 + 2, cy - h / 2, c);
      break;
    case Icon::Bright:
      g->fillCircle(cx, cy, h / 3, c);
      for (int i = 0; i < 8; ++i) {
        const float a = i * 3.14159f / 4;
        g->drawLine(cx + (int)(cosf(a) * h * 0.55f), cy + (int)(sinf(a) * h * 0.55f), cx + (int)(cosf(a) * h * 0.9f),
                    cy + (int)(sinf(a) * h * 0.9f), c);
      }
      break;
    default: break;
  }
}

}  // namespace pa
