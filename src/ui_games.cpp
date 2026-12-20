// -----------------------------------------------------------------------------
//  ui_games.cpp - drawing of the arcade (logic in games.cpp). v3.5 restyle from
//  the games mockups: painted backgrounds (backdrop.h: meadow, night garden,
//  snow, lawn, wooden board), a shared HUD (stopwatch chip, coloured bezel
//  arc, hearts, glass chips over the photos), glowing props, a bigger Pepita,
//  and the "Bravo! +XP" result screen.
//    Touch games : Catch, Reflex, Orbit, Simon, Dig, Runner, Rhythm
//    Motion games: Maze, Balance, Sled, Frisbee, Says, Fireflies, Steady
// -----------------------------------------------------------------------------
#include <math.h>

#include "avatar.h"
#include "backdrop.h"
#include "games.h"
#include "pet_art.h"
#include "ui_kit.h"
#include "ui_renderer.h"
#include "ui_style.h"
#include "ui_text.h"

using namespace uistyle;

namespace {

constexpr uint16_t kSimonOn[4] = {rgb(255, 86, 140), rgb(70, 150, 255), rgb(70, 210, 100),
                                  rgb(255, 200, 50)};
constexpr uint16_t kBoneColor = rgb(245, 235, 215);
constexpr uint16_t kChipEdge = rgb(120, 108, 140);
constexpr uint16_t kGold = rgb(255, 206, 70);
constexpr uint16_t kGoldLo = rgb(214, 150, 30);
constexpr uint16_t kLime = rgb(200, 255, 110);

// Pseudo icons for hudChip (drawn here, not in pet_art).
constexpr pa::Icon kNoIcon = pa::Icon::Count;
constexpr pa::Icon kIconStopwatch = (pa::Icon)250;
constexpr pa::Icon kIconBone = (pa::Icon)251;

void polar(int cx, int cy, float deg, float r, int& x, int& y) {
  const float a = deg * kPi / 180.0f;
  x = cx + (int)(sinf(a) * r);
  y = cy - (int)(cosf(a) * r);
}

bool flashing(const games::View& v, uint32_t now, uint32_t ms = 350) {
  return v.flashMs && now - v.flashMs < ms;
}

uint32_t leftMs(uint32_t total, uint32_t elapsed) { return total - min<uint32_t>(total, elapsed); }

// Stopwatch outline (no black cut-outs: it sits on photos too).
void stopwatch(lgfx::LGFXBase* g, int cx, int cy, int s, uint16_t c) {
  const int r = s / 2, t = max(2, s / 8);
  g->fillArc(cx, cy + 1, r, r - t, 0, 360, c);
  g->fillRect(cx - s / 8, cy - r - t, s / 4 + 1, t + 1, c);
  g->fillArc(cx, cy + 1, r + t, r, 300, 330, c);
  g->drawLine(cx, cy + 1, cx, cy - r / 2 + 1, c);
  g->drawLine(cx + 1, cy + 1, cx + 1, cy - r / 2 + 1, c);
  g->drawLine(cx, cy + 1, cx + r / 2, cy + 1, c);
}

// Text with a soft dark shadow, readable on the photos.
void shadowText(lgfx::LGFXBase* g, const char* t, int cx, int y, uint16_t c) {
  txt::drawCentered(g, t, cx + 2, y + 2, rgb(20, 14, 10));
  txt::drawCentered(g, t, cx, y, c);
}

// Biscuit, bone or kibble of the Balance tower.
void drawTreat(lgfx::LGFXBase* g, int i, int x, int y) {
  switch (i % 3) {
    case 0:
      kit::gradRect(g, x - 18, y - 7, 36, 14, 6, rgb(226, 172, 100), rgb(176, 116, 56));
      g->fillCircle(x - 8, y, 1, rgb(130, 80, 36));
      g->fillCircle(x, y - 1, 1, rgb(130, 80, 36));
      g->fillCircle(x + 8, y, 1, rgb(130, 80, 36));
      break;
    case 1: pa::drawBone(g, x, y, 36, kBoneColor); break;
    default:
      g->fillEllipse(x, y + 1, 16, 8, rgb(120, 72, 36));
      g->fillEllipse(x, y, 15, 7, rgb(168, 108, 58));
      g->fillEllipse(x - 4, y - 2, 6, 2, rgb(206, 150, 92));
      break;
  }
}

void drawSaysMove(lgfx::LGFXBase* g, games::Move mv, int cx, int cy, int sz, uint16_t c) {
  const int h = sz / 2;
  switch (mv) {
    case games::Move::Left:
    case games::Move::Right: {
      const int d = mv == games::Move::Left ? -1 : 1;
      g->fillRoundRect(cx - h / 2 - (d > 0 ? h / 3 : 0), cy - h / 6, h + h / 3, h / 3, h / 8, c);
      g->fillTriangle(cx + d * h, cy, cx + d * h / 3, cy - h / 2, cx + d * h / 3, cy + h / 2, c);
      break;
    }
    case games::Move::Forward:
      g->fillRoundRect(cx - h / 6, cy - h / 3, h / 3, h + h / 3, h / 8, c);
      g->fillTriangle(cx, cy - h, cx - h / 2, cy - h / 3, cx + h / 2, cy - h / 3, c);
      break;
    case games::Move::Shake:
      for (int k = -1; k <= 1; ++k) {
        for (int x = -h; x < h; x += 2) {
          const int y = cy + k * h / 2 + (int)(sinf(x * 0.35f) * h / 6);
          g->fillRect(cx + x, y - 1, 2, 4, c);
        }
      }
      break;
    case games::Move::Twist:
      g->fillArc(cx, cy, h, h - h / 4, 200, 500, c);
      g->fillTriangle(cx + h - h / 8, cy - h / 2 + 2, cx + h + h / 4, cy - h / 8, cx + h / 2, cy - h / 8, c);
      break;
    default: break;
  }
}

const char* saysText(games::Move mv, bool it) {
  switch (mv) {
    case games::Move::Left: return it ? "Inclina a sinistra!" : "Tilt left!";
    case games::Move::Right: return it ? "Inclina a destra!" : "Tilt right!";
    case games::Move::Forward: return it ? "Inclina in avanti!" : "Tilt forward!";
    case games::Move::Shake: return it ? "Scuoti!" : "Shake!";
    case games::Move::Twist: return it ? "Ruota il polso!" : "Twist your wrist!";
    default: return "";
  }
}

// Painted background of each game (backdrop id) or -1 = dark glass page.
int bgFor(games::Kind k) {
  switch (k) {
    case games::Kind::Catch:
    case games::Kind::Runner:
    case games::Kind::Balance:
    case games::Kind::Frisbee: return (int)backdrop::Id::Meadow;
    case games::Kind::Fireflies: return (int)backdrop::Id::Night;
    case games::Kind::Sled: return (int)backdrop::Id::Snow;
    case games::Kind::Dig: return (int)backdrop::Id::Garden;
    case games::Kind::Maze: return (int)backdrop::Id::Wood;
    default: return -1;
  }
}

}  // namespace

// ==== Shared HUD =============================================================================

bool UiRenderer::gameBg(G* g, int id) {
  if (id >= 0 && sprite_ && backdrop::blit((backdrop::Id)id, (uint16_t*)sprite_->getBuffer(), w_, h_)) {
    if (id == (int)backdrop::Id::Night) av::setLight(av::lightFor(0, true, false));
    else if (id != (int)backdrop::Id::Wood) av::setLight(av::lightFor(15, false, false));
    return true;
  }
  kit::pageBg(g, cx_, cy_, w_ / 2);
  return false;
}

// Darkens a rounded rectangle of the canvas towards the glass tint: keep = how
// much of the picture stays (0..256). Translucent chips over the photos.
void UiRenderer::shade(int x, int y, int w, int h, int r, int keep) {
  if (!sprite_) return;
  uint16_t* buf = (uint16_t*)sprite_->getBuffer();
  const int tr = 30 * (256 - keep), tg = 24 * (256 - keep), tb = 40 * (256 - keep);
  for (int yy = max(0, y); yy < min(h_, y + h); ++yy) {
    int inset = 0;
    const int dy = yy < y + r ? y + r - yy : (yy >= y + h - r ? yy - (y + h - r - 1) : 0);
    if (dy > 0) inset = r - (int)sqrtf((float)max(0, r * r - dy * dy));
    uint16_t* p = buf + (size_t)yy * w_;
    for (int xx = max(0, x + inset); xx < min(w_, x + w - inset); ++xx) {
      const uint16_t c = (uint16_t)((p[xx] >> 8) | (p[xx] << 8));
      const int r8 = (c >> 8) & 0xF8, g8 = (c >> 3) & 0xFC, b8 = (c << 3) & 0xF8;
      const int nr = (r8 * keep + tr) >> 8, ng = (g8 * keep + tg) >> 8, nb = (b8 * keep + tb) >> 8;
      const uint16_t o = (uint16_t)(((nr & 0xF8) << 8) | ((ng & 0xFC) << 3) | (nb >> 3));
      p[xx] = (uint16_t)((o >> 8) | (o << 8));
    }
  }
}

// Translucent pill with an optional icon on the left. Returns its width.
int UiRenderer::hudChip(G* g, int cx, int cy, const char* text, uint16_t textColor, pa::Icon icon,
                        uint16_t iconColor, int h, const lgfx::IFont* font) {
  g->setFont(font ? font : kFontSmallBold);
  const int iw = icon == kNoIcon ? 0 : h * 2 / 3 + 6;
  const int w = txt::width(g, text) + iw + 28;
  const int x = cx - w / 2, y = cy - h / 2;
  if (sprite_) shade(x, y, w, h, h / 2, 90);
  else g->fillRoundRect(x, y, w, h, h / 2, kit::kGlass);
  g->drawRoundRect(x, y, w, h, h / 2, kChipEdge);
  const int ix = x + 14 + iw / 2 - 3;
  if (icon == kIconStopwatch) stopwatch(g, ix, cy, h / 2 + 2, iconColor);
  else if (icon == kIconBone) pa::drawBone(g, ix, cy, h * 2 / 3, iconColor);
  else if (icon != kNoIcon) pa::drawIcon(g, icon, ix, cy, h / 2 + 2, iconColor);
  txt::draw(g, text, x + 14 + iw, cy + 6, textColor);
  return w;
}

void UiRenderer::hudTimer(G* g, int cx, int cy, uint32_t ms) {
  const uint32_t s = (ms + 999) / 1000;
  char t[12];
  snprintf(t, sizeof(t), "%02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
  hudChip(g, cx, cy, t, s <= 5 && ms ? rgb(255, 120, 120) : kWhite, kIconStopwatch, kWhite, 36, kFontMed);
}

// Time / progress arc on the bezel, clockwise from the top, round ends.
void UiRenderer::bezel(G* g, float frac, uint16_t c) {
  frac = max(0.0f, min(1.0f, frac));
  if (frac <= 0) return;
  const int ro = 229, ri = 220, rm = (ro + ri) / 2, t = (ro - ri) / 2;
  const float a1 = -90 + 360.0f * frac;
  g->fillArc(cx_, cy_, ro, ri, -90, a1, c);
  g->fillCircle(cx_, cy_ - rm, t, c);
  const float rad = a1 * kPi / 180.0f;
  g->fillCircle(cx_ + (int)(cosf(rad) * rm), cy_ + (int)(sinf(rad) * rm), t, c);
}

void UiRenderer::hudHearts(G* g, int cx, int cy, int n, int total, int size) {
  const int step = size + 6, x0 = cx - (total - 1) * step / 2;
  for (int i = 0; i < total; ++i) {
    if (i < n) pa::drawHeart(g, x0 + i * step, cy, size, rgb(255, 92, 154));
    else pa::drawHeartOutline(g, x0 + i * step, cy, size, kWhite);
  }
}

// Word on an arc (centre of the circle below), like the mockups' "Bravo!".
void UiRenderer::arcText(G* g, const char* t, int cx, int topY, float R, uint16_t c, uint16_t sh) {
  const int n = min(20, (int)strlen(t));
  int wch[20], total = 0;
  for (int i = 0; i < n; ++i) {
    const char s[2] = {t[i], 0};
    wch[i] = txt::width(g, s) + (t[i] == ' ' ? 6 : 2);
    total += wch[i];
  }
  float x = -total / 2.0f;
  for (int i = 0; i < n; ++i) {
    const char s[2] = {t[i], 0};
    const float a = (x + wch[i] / 2.0f) / R;
    const int px = cx + (int)(sinf(a) * R) - wch[i] / 2;
    const int py = topY + (int)((1 - cosf(a)) * R);
    txt::draw(g, s, px + 2, py + 3, sh);
    txt::draw(g, s, px, py, c);
    x += wch[i];
  }
}

// ==== Intro and result ==========================================================================

void UiRenderer::drawGameIntro(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  if (gameBg(g, bgFor(v.kind))) dimFrame();
  // Icon in a glass disc
  kit::gradDisc(g, cx_, 104, 46, kit::kGlassHi, kit::kGlass);
  g->drawCircle(cx_, 104, 46, kChipEdge);
  drawGameIcon(g, (int)v.kind, cx_, 104, 50, false);
  g->setFont(kFontMed);
  shadowText(g, games::name(v.kind, it), cx_, 182, kYellow);
  char lv[12];
  snprintf(lv, sizeof(lv), "Lv.%u", games::unlockLevel(v.kind));
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, lv, cx_, 206, rgb(200, 170, 255));
  shade(cx_ - 170, 216, 340, 84, 18, 110);
  g->setFont(kFontSmall);
  txt::wrap(g, games::help(v.kind, it), cx_, cy_, 200, 240, 22, 3, kWhite, 9999, true, 310);
  pa::Pose pose;
  pose.tail = (int8_t)roundf(sinf(now / 70.0f) * 2);
  pa::drawSitting(g, cx_ - 48, 304, 3, pa::Eyes::Big, pa::Mouth::Tongue, m.accessory, false, pose);
  const int best = games::best(v.kind);
  char rec[40];
  if (best) {
    if (games::lowerIsBetter(v.kind)) snprintf(rec, sizeof(rec), "Record %d ms", best);
    else snprintf(rec, sizeof(rec), "Record %d", best);
  } else {
    snprintf(rec, sizeof(rec), "%s", it ? "Nessun record" : "No record yet");
  }
  hudChip(g, cx_, 418, rec, kYellow, pa::Icon::Trophy, kYellow, 32);
}

void UiRenderer::drawGameResult(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  kit::pageBg(g, cx_, cy_, w_ / 2);
  const uint32_t age = now - v.phaseStartMs;
  const int ry = 206;
  const float rot = now / 3000.0f;   // slow rays
  for (int i = 0; i < 14; ++i) {
    const float a0 = rot + i * kPi / 7, a1 = a0 + kPi / 18;
    g->fillTriangle(cx_, ry, cx_ + (int)(cosf(a0) * 250), ry + (int)(sinf(a0) * 250), cx_ + (int)(cosf(a1) * 250),
                    ry + (int)(sinf(a1) * 250), i % 2 ? rgb(30, 22, 26) : rgb(38, 28, 26));
  }
  av::glow(cx_, ry, 120, 255, 190, 90, v.score ? 110 : 50);
  if (v.score) {   // confetti streaks and stars
    static const uint16_t kSp[] = {kYellow, kPink, kGreen, kBlue, kOrange, kPurple};
    for (int i = 0; i < 14; ++i) {
      const float a = i * 0.449f + 0.2f;
      const int r0 = 150 + (i * 23) % 40;
      const float tw = 0.5f + 0.5f * sinf(now / 220.0f + i * 1.7f);
      const int x = cx_ + (int)(cosf(a * 2.2f + 3.6f) * r0), y = ry - 10 + (int)(sinf(a * 2.2f + 3.6f) * r0 * 0.8f);
      if (i % 3 == 0) pa::drawIcon(g, pa::Icon::Star, x, y, 10 + (int)(tw * 8), kSp[i % 6]);
      else g->fillRect(x - 2, y - 5, 4, 10, kSp[i % 6]);
    }
  }
  // Pepita, happy (or a bit sorry with no points)
  const float hop = v.score ? fabsf(sinf(age / 240.0f)) * 10 : 0;
  pa::Pose pose;
  pose.tail = (int8_t)roundf(sinf(now / 70.0f) * 2);
  pose.eventHat = eventHat_;
  pa::drawSitting(g, cx_ - 64, ry - 70 - (int)hop, 4, v.score ? pa::Eyes::Happy : pa::Eyes::Open,
                  v.score ? pa::Mouth::Tongue : pa::Mouth::Smile, m.accessory,
                  stageForLevel(levelForXp(s.xp)) == Stage::Champion, pose);
  // Arched title
  const char* title = v.score == 0 ? (it ? "Riprova!" : "Try again!")
                                   : (v.great || v.record ? (it ? "Bravo!" : "Great!") : (it ? "Ben fatto!" : "Well done!"));
  g->setFont(kFontHuge);
  const float pop = age < 350 ? age / 350.0f : 1.0f;
  arcText(g, title, cx_, 96 - (int)((1 - pop) * 24), 200.0f, kYellow, rgb(120, 60, 0));
  // Score line
  char line[40];
  switch (v.kind) {
    case games::Kind::Catch: snprintf(line, sizeof(line), it ? "%d palline!" : "%d balls!", v.score); break;
    case games::Kind::Reflex: snprintf(line, sizeof(line), "%d ms", v.score); break;
    case games::Kind::Orbit: snprintf(line, sizeof(line), it ? "%d/%d centri" : "%d/%d hits", v.score, games::kOrbitThrows); break;
    case games::Kind::Simon: snprintf(line, sizeof(line), it ? "%d di fila!" : "%d in a row!", v.score); break;
    case games::Kind::Balance: snprintf(line, sizeof(line), it ? "%d biscotti!" : "%d treats!", v.score); break;
    case games::Kind::Frisbee: snprintf(line, sizeof(line), "%d / %d", v.score, games::kFrisbeeThrows * 3); break;
    case games::Kind::Says: snprintf(line, sizeof(line), it ? "%d mosse giuste" : "%d right moves", v.score); break;
    case games::Kind::Fireflies: snprintf(line, sizeof(line), it ? "%d lucciole" : "%d fireflies", v.score); break;
    case games::Kind::Steady: snprintf(line, sizeof(line), "%d s", v.score); break;
    default: snprintf(line, sizeof(line), it ? "%d punti" : "%d points", v.score); break;
  }
  g->setFont(kFontMed);
  txt::drawCentered(g, line, cx_, 312, kWhite);
  if (v.record) {
    g->setFont(kFontSmallBold);
    txt::drawCentered(g, it ? "Nuovo record!" : "New record!", cx_, 338, kPink);
  }
  // +XP (gold pill) and kibble
  char xp[16];
  snprintf(xp, sizeof(xp), "+%d XP", v.xp);
  g->setFont(kFontMed);
  const int pw = txt::width(g, xp) + 66, ph = 42, py = 372;
  const int px = v.coins ? cx_ - 50 : cx_;
  g->fillRoundRect(px - pw / 2 - 3, py - ph / 2 - 3, pw + 6, ph + 6, ph / 2 + 3, kGoldLo);
  kit::gradRect(g, px - pw / 2, py - ph / 2, pw, ph, ph / 2, rgb(70, 44, 26), rgb(40, 24, 16));
  pa::drawIcon(g, pa::Icon::Star, px - pw / 2 + 24, py, 24, kGold);
  txt::draw(g, xp, px - pw / 2 + 42, py + 8, kWhite);
  if (v.coins) {
    char c[8];
    snprintf(c, sizeof(c), "+%d", v.coins);
    hudChip(g, cx_ + 92, py, c, kYellow, pa::Icon::Coin, kYellow, 36, kFontMed);
  }
  g->setFont(kFontTiny);
  txt::drawCentered(g, it ? "tocca per uscire" : "tap to exit", cx_, 420, kDim);
}

// ==== Icons of the carousel =====================================================================

void UiRenderer::drawGameIcon(G* g, int kind, int cx, int cy, int sz, bool locked) {
  const uint16_t dim = locked ? kFaint : 0;
  switch ((games::Kind)kind) {
    case games::Kind::Catch: pa::drawIcon(g, pa::Icon::Ball, cx, cy, sz, kYellow); break;
    case games::Kind::Reflex: pa::drawIcon(g, pa::Icon::Bolt, cx, cy, sz, dim ? dim : kYellow); break;
    case games::Kind::Orbit:
      g->fillArc(cx, cy, sz / 2, sz / 2 - 5, 0, 360, dim ? dim : rgb(90, 84, 110));
      g->fillArc(cx, cy, sz / 2, sz / 2 - 5, -60, 0, dim ? dim : kGreen);
      pa::drawBone(g, cx, cy, sz / 2, dim ? kDim : kBoneColor);
      g->fillTriangle(cx - sz / 2 + 2, cy + 6, cx - sz / 2 - 8, cy - 2, cx - sz / 2 - 8, cy + 14, kYellow);
      break;
    case games::Kind::Simon:
      for (int i = 0; i < 4; ++i) {
        const int x = cx + (i % 2 ? sz / 4 : -sz / 4), y = cy + (i / 2 ? sz / 4 : -sz / 4);
        g->fillCircle(x, y, sz / 5, dim ? dim : kSimonOn[i]);
      }
      break;
    case games::Kind::Dig:
      g->fillEllipse(cx, cy + sz / 5, sz / 2, sz / 4, dim ? dim : rgb(110, 72, 40));
      pa::drawBone(g, cx, cy - sz / 10, sz / 2, dim ? kDim : kBoneColor);
      break;
    case games::Kind::Runner: pa::drawTree(g, cx, cy + sz / 2, sz); break;
    case games::Kind::Rhythm:
      if (!dim) kit::gradDisc(g, cx, cy, sz / 2, rgb(255, 120, 200), rgb(170, 50, 150));
      pa::drawIcon(g, pa::Icon::Paw, cx, cy, sz * 2 / 3, dim ? dim : kWhite);
      break;
    case games::Kind::Maze: {
      const int h = sz / 2;
      const uint16_t c = dim ? dim : rgb(230, 190, 130);
      g->fillRoundRect(cx - h, cy - h, sz, sz, 6, dim ? kit::kGlass : rgb(150, 100, 56));
      g->drawRect(cx - h + 3, cy - h + 3, sz - 6, sz - 6, c);
      g->fillRect(cx - h + 3, cy - h / 3, h, 3, c);
      g->fillRect(cx, cy - h + 3, 3, h, c);
      g->fillRect(cx - h / 3, cy + h / 3, h + h / 3 - 3, 3, c);
      if (!dim) pa::drawTennisBall(g, cx - h / 2, cy - h / 2 - 2, sz / 9);
      pa::drawBone(g, cx + h / 2, cy + h * 2 / 3 - 4, sz / 3, dim ? kDim : kBoneColor);
      break;
    }
    case games::Kind::Balance:
      for (int i = 0; i < 3; ++i) {
        if (dim) g->fillRoundRect(cx - sz / 3, cy + sz / 4 - i * sz / 5 - 4, sz * 2 / 3, 8, 4, dim);
        else drawTreat(g, i, cx + (i - 1) * 3, cy + sz / 4 - i * sz / 5);
      }
      g->fillCircle(cx, cy + sz / 2 - 4, sz / 6, dim ? dim : rgb(205, 150, 95));
      break;
    case games::Kind::Sled: {
      const uint16_t c = dim ? dim : kRed;
      g->fillRoundRect(cx - sz / 2, cy - sz / 6, sz, sz / 3, sz / 8, c);
      g->fillRect(cx - sz / 2, cy + sz / 4, sz, 3, dim ? dim : kWhite);
      g->fillRect(cx - sz / 3, cy + sz / 6, 3, sz / 10, dim ? dim : kWhite);
      g->fillRect(cx + sz / 3, cy + sz / 6, 3, sz / 10, dim ? dim : kWhite);
      g->fillCircle(cx - sz / 2, cy + sz / 4 - 3, 4, dim ? dim : kWhite);
      break;
    }
    case games::Kind::Frisbee:
      g->fillEllipse(cx, cy, sz / 2, sz / 5, dim ? dim : rgb(236, 60, 90));
      g->fillEllipse(cx, cy - 2, sz / 3, sz / 9, dim ? dim : rgb(255, 140, 160));
      break;
    case games::Kind::Says:
      g->fillRoundRect(cx - sz / 2, cy - sz / 3, sz, sz * 2 / 3, sz / 5, dim ? dim : rgb(120, 80, 200));
      g->fillTriangle(cx - sz / 4, cy + sz / 3 - 1, cx - sz / 8, cy + sz / 3 - 1, cx - sz / 3, cy + sz / 2,
                      dim ? dim : rgb(120, 80, 200));
      drawSaysMove(g, games::Move::Left, cx, cy, sz / 2, dim ? kDim : kWhite);
      break;
    case games::Kind::Fireflies:
      for (int i = 0; i < 3; ++i) {
        const int x = cx + (i - 1) * sz / 3, y = cy + (i == 1 ? -sz / 5 : sz / 8);
        if (!dim) g->fillCircle(x, y, sz / 7, rgb(70, 90, 20));
        g->fillCircle(x, y, sz / 14 + 1, dim ? dim : kLime);
      }
      break;
    case games::Kind::Steady:
      g->fillArc(cx, cy, sz / 2, sz / 2 - 3, 0, 360, dim ? dim : kGreen);
      g->drawFastHLine(cx - sz / 2, cy, sz, dim ? dim : rgb(60, 140, 70));
      g->drawFastVLine(cx, cy - sz / 2, sz, dim ? dim : rgb(60, 140, 70));
      g->fillCircle(cx + sz / 10, cy - sz / 12, sz / 7, dim ? dim : rgb(150, 220, 255));
      if (!dim) g->fillCircle(cx + sz / 10 - 3, cy - sz / 12 - 3, 2, kWhite);
      break;
    default: break;
  }
  if (locked) pa::drawIcon(g, pa::Icon::Lock, cx + sz / 3, cy + sz / 3, sz / 2, kDim);
}

// ==== Touch games ===============================================================================

// ---- Catch: tennis balls fall on the meadow, drag Pepita -------------------------------------
void UiRenderer::drawGameCatch(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  gameBg(g, (int)backdrop::Id::Meadow);
  const uint32_t left = leftMs(games::kCatchMs, now - v.phaseStartMs);
  bezel(g, left / (float)games::kCatchMs, kYellow);
  const int ground = 382;
  for (const auto& b : v.balls) {   // shadows on the lawn grow as the balls come down
    if (!b.active) continue;
    const float k = max(0.0f, min(1.0f, b.y / 330.0f));
    av::shadow((int)b.x, ground - 4, 6 + (int)(k * 10), 3 + (int)(k * 2), (uint8_t)(40 + k * 80));
  }
  static float lastX = cx_;
  static bool facingLeft = false;
  if (v.dogX < lastX - 0.5f) facingLeft = true;
  else if (v.dogX > lastX + 0.5f) facingLeft = false;
  lastX = v.dogX;
  const int sc = 4, w = 36 * sc, h = 24 * sc;
  const bool hit = now - v.lastHitMs < 300 && v.lastHitMs;
  const int hop = hit ? (int)(sinf((now - v.lastHitMs) / 300.0f * kPi) * 14) : 0;
  av::shadow((int)v.dogX, ground, 58, 9, 120);
  pa::drawRun(g, (int)v.dogX - w / 2, ground - h + 4 - hop, sc, (int)(now / 90), facingLeft);
  for (const auto& b : v.balls) {
    if (b.active) pa::drawTennisBall(g, (int)b.x, (int)b.y, 15);
  }
  hudTimer(g, cx_, 56, left);
  char sc2[8];
  snprintf(sc2, sizeof(sc2), "%d", v.caught);
  g->setFont(kFontHuge);
  shadowText(g, sc2, cx_, 124, kYellow);
  if (hit) {
    g->setFont(kFontBig);
    shadowText(g, "+1", cx_ + 56, 112, rgb(120, 255, 120));
  }
  (void)m;
}

// ---- Reflex: wait for the ball, tap ---------------------------------------------------------
void UiRenderer::drawGameReflex(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  kit::pageBg(g, cx_, cy_, w_ / 2);
  char rd[24];
  snprintf(rd, sizeof(rd), "Round %d/%d", min(v.round + 1, games::kReflexRounds), games::kReflexRounds);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, rd, cx_, 70, kWhite);
  // Pepita peeks from the bottom, eyes on the ball
  pa::Pose pose;
  pose.lookY = -12;
  pa::drawSitting(g, cx_ - 80, 322, 5, v.ballShown ? pa::Eyes::Big : pa::Eyes::Open,
                  v.ballShown ? pa::Mouth::Open : pa::Mouth::Smile, m.accessory, false, pose);
  if (v.ballShown) {
    const int bx = cx_, by = 170;
    av::glow(bx, by, 110, 255, 220, 60, 150);
    for (int i = 0; i < 8; ++i) {   // bright rays
      const float a = i * kPi / 4 + kPi / 8;
      const int r0 = 56, r1 = 78;
      for (int t = -1; t <= 1; ++t)
        g->drawLine(bx + (int)(cosf(a) * r0) + t, by + (int)(sinf(a) * r0), bx + (int)(cosf(a) * r1) + t,
                    by + (int)(sinf(a) * r1), kYellow);
    }
    pa::drawTennisBall(g, bx, by, 42);
    g->setFont(kFontHuge);
    shadowText(g, it ? "ORA!" : "NOW!", cx_, 266, kYellow);
  } else {
    const char* t = v.falseStart ? (it ? "Troppo presto!" : "Too early!") : (it ? "Aspetta..." : "Wait...");
    g->setFont(kFontMed);
    const int w = txt::width(g, t) + 48;
    g->fillRoundRect(cx_ - w / 2, 104, w, 40, 20, kit::kGlass);
    g->drawRoundRect(cx_ - w / 2, 104, w, 40, 20, v.falseStart ? kRed : kChipEdge);
    txt::drawCentered(g, t, cx_, 132, v.falseStart ? rgb(255, 120, 120) : kWhite);
    // the ball hides behind a dim halo, pulsing
    const float p = 0.5f + 0.5f * sinf(now / 300.0f);
    g->drawCircle(cx_, 210, 30 + (int)(p * 6), kit::kGlassEdge);
  }
  if (v.lastMs) {
    char last[24];
    snprintf(last, sizeof(last), "%lu ms", (unsigned long)v.lastMs);
    hudChip(g, cx_, 410, last, kWhite, pa::Icon::Bolt, kYellow, 36, kFontMed);
  }
}

// ---- Orbit: the pointer spins round the dial, tap when it is on the green zone -------------
void UiRenderer::drawGameOrbit(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  kit::pageBg(g, cx_, cy_, w_ / 2);
  const int dx = cx_ + 52, dy = cy_ + 18, R = 98;
  // Dial: glass ring, green target zone, bone in the middle
  g->fillArc(dx, dy, R + 12, R - 12, 0, 360, rgb(70, 66, 84));
  g->fillArc(dx, dy, R + 12, R + 10, 0, 360, rgb(110, 104, 126));
  const float a0 = v.target - v.targetSize / 2 - 90, a1 = v.target + v.targetSize / 2 - 90;
  g->fillArc(dx, dy, R + 12, R - 12, a0, a1, rgb(70, 210, 90));
  g->fillArc(dx, dy, R + 12, R + 8, a0, a1, rgb(150, 255, 150));
  kit::gradDisc(g, dx, dy, R - 18, kit::kGlassHi, kit::kGlass);
  pa::drawBone(g, dx, dy, 64, kBoneColor);
  const bool fl = flashing(v, now);
  if (fl) {
    g->fillArc(dx, dy, R + 16, R + 13, 0, 360, v.flashGood ? kGreen : kRed);
    if (v.flashGood) av::glow(dx, dy, 70, 120, 255, 120, 90);
  }
  // Yellow pointer outside the ring
  int tx, ty, l1x, l1y, l2x, l2y;
  polar(dx, dy, v.aim, R + 4, tx, ty);
  polar(dx, dy, v.aim - 9, R + 30, l1x, l1y);
  polar(dx, dy, v.aim + 9, R + 30, l2x, l2y);
  g->fillTriangle(tx + 2, ty + 3, l1x + 2, l1y + 3, l2x + 2, l2y + 3, rgb(30, 20, 10));
  g->fillTriangle(tx, ty, l1x, l1y, l2x, l2y, kYellow);
  // Pepita on the left watches the dial
  pa::Pose pose;
  pose.lookX = 14;
  pose.lookY = -4;
  pose.tail = (int8_t)roundf(sinf(now / 80.0f) * 2);
  const bool happy = fl && v.flashGood;
  pa::drawSitting(g, cx_ - 214, cy_ - 38, 4, happy ? pa::Eyes::Happy : pa::Eyes::Big,
                  happy ? pa::Mouth::Tongue : pa::Mouth::Open, m.accessory, false, pose);
  // Ball in flight from her mouth to the ring
  if (v.thrownMs && now - v.thrownMs < 650) {
    const float p = (now - v.thrownMs) / 650.0f;
    int ex, ey;
    polar(dx, dy, v.thrownAngle, R, ex, ey);
    const int sx = cx_ - 130, sy = cy_ + 8;
    const int bx = sx + (int)((ex - sx) * p), by = sy + (int)((ey - sy) * p) - (int)(sinf(p * kPi) * 50);
    pa::drawTennisBall(g, bx, by, 12);
  }
  char t[24];
  snprintf(t, sizeof(t), it ? "Lanci %d/%d" : "Throws %d/%d", v.throws, games::kOrbitThrows);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, t, cx_, 70, kWhite);
  snprintf(t, sizeof(t), it ? "Centri %d/%d" : "Hits %d/%d", v.hits, v.throws);
  hudChip(g, cx_, 100, t, kWhite, pa::Icon::Star, kYellow, 32);
}

// ---- Simon: four glossy paws (2 x 2) -----------------------------------------------------------
void UiRenderer::drawGameSimon(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  kit::pageBg(g, cx_, cy_, w_ / 2);
  for (int i = 0; i < 4; ++i) {
    const int x = cx_ + (i % 2 ? 82 : -82), y = cy_ + (i / 2 ? 82 : -82);
    const bool lit = v.lit == i;
    const uint16_t c = kSimonOn[i];
    if (lit) {
      const uint8_t r8 = (c >> 8) & 0xF8, g8 = (c >> 3) & 0xFC, b8 = (c << 3) & 0xF8;
      av::glow(x, y, 104, r8, g8, b8, 170);
      kit::gradDisc(g, x, y, 68, kit::lighten(c, 0.45f), c);
      pa::drawIcon(g, pa::Icon::Paw, x, y, 62, kWhite);
    } else {
      kit::gradDisc(g, x, y, 62, kit::scale(c, 0.78f), kit::scale(c, 0.42f));
      g->drawCircle(x, y, 62, kit::scale(c, 0.9f));
      pa::drawIcon(g, pa::Icon::Paw, x, y, 50, kit::lighten(c, 0.55f));
    }
    // glossy highlight
    g->fillEllipse(x - 18, y - 36, 22, 8, kit::lighten(c, lit ? 0.75f : 0.25f));
  }
  kit::gradDisc(g, cx_, cy_, 40, kit::kGlassHi, kit::kGlass);
  g->drawCircle(cx_, cy_, 40, kChipEdge);
  char n[12];
  if (v.showing) snprintf(n, sizeof(n), "%d", v.seqLen);
  else snprintf(n, sizeof(n), "%d/%d", v.seqPos, v.seqLen);
  g->setFont(v.showing ? kFontBig : kFontMed);
  txt::drawCentered(g, n, cx_, cy_ + (v.showing ? 12 : 9), kWhite);
  const char* hint = v.showing ? (it ? "Guarda..." : "Watch...") : (it ? "Tocca a te!" : "Your turn!");
  hudChip(g, cx_, 40, hint, v.showing ? kWhite : rgb(140, 255, 150), kNoIcon, 0, 30);
  if (flashing(v, now, 500)) g->fillArc(cx_, cy_, 222, 216, 0, 360, v.flashGood ? kGreen : kRed);
}

// ---- Dig: find the buried bone in the lawn -----------------------------------------------------
void UiRenderer::drawGameDig(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  const int N = games::kDigN, C = games::kDigCell;
  const int x0 = cx_ - N * C / 2, y0 = cy_ - N * C / 2 + 10;
  const bool painted = gameBg(g, (int)backdrop::Id::Garden);
  for (int r = 0; r < N; ++r) {
    for (int c = 0; c < N; ++c) {
      const int cx = x0 + c * C + C / 2, cy = y0 + r * C + C / 2;
      const int d = v.dug[r][c];
      if (d < 0) {
        if (!painted) kit::gradRect(g, cx - C / 2 + 3, cy - C / 2 + 3, C - 6, C - 6, 9, rgb(120, 190, 70), rgb(60, 130, 44));
        continue;
      }
      // dug: soil with a dark hole
      kit::gradRect(g, cx - C / 2 + 3, cy - C / 2 + 3, C - 6, C - 6, 9, rgb(120, 82, 48), rgb(84, 54, 30));
      g->fillEllipse(cx, cy + 4, 20, 13, rgb(46, 28, 16));
      g->fillEllipse(cx, cy + 6, 17, 10, rgb(28, 16, 8));
      g->fillEllipse(cx - 12, cy - 10, 6, 3, rgb(150, 108, 66));
      g->fillEllipse(cx + 13, cy - 12, 4, 2, rgb(150, 108, 66));
      if (d == 0) {
        av::glow(cx, cy, 36, 255, 240, 180, 110);
        pa::drawBone(g, cx, cy + (int)(sinf(now / 150.0f) * 2), 36, kBoneColor);
      } else {
        // Hot (red) when close, cold (blue) when far.
        static const uint16_t heat[] = {kWhite, rgb(240, 70, 70), kOrange, kYellow, rgb(90, 170, 255),
                                        rgb(90, 170, 255), rgb(90, 170, 255), rgb(90, 170, 255), rgb(90, 170, 255)};
        const uint16_t hc = heat[min(d, 8)];
        g->fillCircle(cx, cy, 14, kit::scale(hc, 0.35f));
        g->drawCircle(cx, cy, 14, hc);
        char n[4];
        snprintf(n, sizeof(n), "%d", d);
        g->setFont(kFontSmallBold);
        txt::drawCentered(g, n, cx, cy + 6, kWhite);
      }
    }
  }
  char top[32];
  snprintf(top, sizeof(top), it ? "Osso %d/%d" : "Bone %d/%d", min(v.digRound + 1, games::kDigRounds), games::kDigRounds);
  hudChip(g, cx_, 62, top, kWhite, kIconBone, kBoneColor, 32);
  char sc[40];
  snprintf(sc, sizeof(sc), it ? "Punti %d   |   scavi %d" : "Score %d   |   digs %d", v.score, v.digsLeft);
  hudChip(g, cx_, 418, sc, kWhite, kNoIcon, 0, 32);
  if (v.digFound && flashing(v, now, 1200)) {
    g->setFont(kFontMed);
    kit::pillAuto(g, cx_, 96, it ? "Trovato!" : "Found it!", 120, 36, rgb(80, 200, 100), rgb(40, 140, 60));
  }
}

// ---- Runner: park run with jumps ------------------------------------------------------------
void UiRenderer::drawGameRunner(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  const int ground = games::kRunnerGround;
  gameBg(g, (int)backdrop::Id::Meadow);
  // The lawn scrolls: flowers and tufts at two depths.
  const int near = (int)v.scroll;
  for (int i = 0; i < 14; ++i) {
    const int gx = ((i * 41 - near) % 574 + 574) % 574 - 40;
    const int gy = ground + 8 + (i * 13) % 30;
    g->drawLine(gx, gy, gx + 3, gy - 9, rgb(70, 150, 50));
    g->drawLine(gx + 4, gy, gx + 6, gy - 11, rgb(90, 170, 60));
    g->drawLine(gx + 8, gy, gx + 7, gy - 8, rgb(70, 150, 50));
    if (i % 3 == 0) g->fillCircle(gx + 14, gy - 4, 2, i % 2 ? kWhite : rgb(255, 220, 90));
  }
  const int mid = (int)(v.scroll * 0.5f);
  for (int i = 0; i < 10; ++i) {   // far flowers slide slower (parallax)
    const int fx = ((i * 61 - mid) % 610 + 610) % 610 - 70;
    const int fy = ground - 60 + (i * 17) % 40;
    g->fillCircle(fx, fy, 1, i % 3 ? kWhite : rgb(255, 210, 90));
  }
  for (const games::Obstacle& o : v.obs) {
    if (!o.active) continue;
    const int x = (int)o.x;
    if (o.type == 0) {   // puddle with a reflection
      g->fillEllipse(x, ground + 3, 28, 8, rgb(40, 110, 200));
      g->fillEllipse(x, ground + 2, 24, 6, rgb(80, 160, 240));
      g->fillEllipse(x - 8, ground, 9, 2, rgb(200, 230, 255));
    } else if (o.type == 1) {   // wooden fence
      av::shadow(x, ground + 2, 24, 4, 90);
      g->fillRoundRect(x - 18, ground - 38, 7, 40, 2, rgb(120, 78, 44));
      g->fillRoundRect(x + 11, ground - 38, 7, 40, 2, rgb(120, 78, 44));
      g->fillRoundRect(x - 22, ground - 32, 44, 7, 3, rgb(196, 140, 84));
      g->fillRoundRect(x - 22, ground - 17, 44, 7, 3, rgb(196, 140, 84));
      g->drawFastHLine(x - 20, ground - 31, 40, rgb(226, 180, 120));
    } else if (!o.scored) {
      const int by = ground - 92 + (int)(sinf(now / 200.0f + o.x) * 4);
      av::glow(x, by, 30, 255, 240, 180, 90);
      pa::drawBone(g, x, by, 30, kBoneColor);
    }
  }
  // Pepita
  const int sc = 3, w = 36 * sc, h = 24 * sc;
  const int y = ground - h + 6 - (int)v.runnerY;
  av::shadow(games::kRunnerDogX, ground + 3, 40 - (int)v.runnerY / 6, 6, (uint8_t)max(30, 120 - (int)v.runnerY));
  if (v.crashed) {
    pa::drawRun(g, games::kRunnerDogX - w / 2, y + 10, sc, 0, false, true);
  } else {
    pa::drawRun(g, games::kRunnerDogX - w / 2, y, sc, v.runnerY > 2 ? 2 : (int)(now / 80));
  }
  const uint32_t left = leftMs(games::kRunnerMs, now - v.phaseStartMs);
  bezel(g, left / (float)games::kRunnerMs, kGreen);
  hudTimer(g, cx_, 56, left);
  char sc2[24];
  snprintf(sc2, sizeof(sc2), it ? "Punti %d" : "Score %d", v.passed + v.bones * 3);
  hudChip(g, cx_, 96, sc2, kWhite, kIconBone, kBoneColor, 30);
  hudChip(g, cx_, 414, it ? "Tocca per saltare" : "Tap to jump", kWhite, kNoIcon, 0, 32);
  if (v.crashed) {
    g->setFont(kFontBig);
    shadowText(g, it ? "Splash!" : "Oops!", cx_, 180, rgb(255, 110, 110));
  }
}

// ---- Rhythm: glowing paws fly to the ring ------------------------------------------------------
void UiRenderer::drawGameRhythm(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  kit::pageBg(g, cx_, cy_, w_ / 2);
  const int R = games::kRingR;
  const bool beat = flashing(v, now, 140) && v.flashGood;
  g->fillArc(cx_, cy_, R + 12, R - 12, 0, 360, beat ? rgb(110, 60, 150) : rgb(48, 34, 64));
  g->fillArc(cx_, cy_, R + 2, R - 2, 0, 360, beat ? rgb(255, 150, 230) : rgb(170, 90, 200));
  // Notes
  int lastState = 0;
  uint32_t lastRes = 0;
  for (const games::Note& n : v.notes) {
    if (!n.hitAtMs) continue;
    if (n.state != 0 && n.resolvedMs > lastRes) {
      lastRes = n.resolvedMs;
      lastState = n.state;
    }
    if (n.state == 0) {
      const float p = 1.0f - (float)((int32_t)(n.hitAtMs - now)) / 1400.0f;
      if (p < 0) continue;
      int x, y;
      polar(cx_, cy_, n.angle, 40 + p * (R - 40), x, y);
      const int r = 12 + (int)(p * 10);
      av::glow(x, y, r * 2 + 6, 255, 90, 200, (uint8_t)(90 + p * 110));
      kit::gradDisc(g, x, y, r, rgb(255, 140, 220), rgb(190, 60, 170));
      pa::drawIcon(g, pa::Icon::Paw, x, y, r + 6, kWhite);
    } else if (now - n.resolvedMs < 350 && n.state != 3) {
      int x, y;
      polar(cx_, cy_, n.angle, R, x, y);
      av::glow(x, y, 46, n.state == 1 ? 255 : 120, n.state == 1 ? 220 : 255, 80, 200);
    } else if (now - n.resolvedMs < 350) {
      int x, y;
      polar(cx_, cy_, n.angle, R, x, y);
      pa::drawIcon(g, pa::Icon::Cross, x, y, 18, kRed);
    }
  }
  // Pepita dances in the middle, bouncing on every note.
  const int hop = (int)(fabsf(sinf(now * kPi / max<uint32_t>(200, v.beatMs))) * 10);
  pa::Pose pose;
  pose.tail = (int8_t)roundf(sinf(now / 70.0f) * 2);
  pose.pawUp = (now / max<uint32_t>(200, v.beatMs)) % 2;
  pa::drawSitting(g, cx_ - 64, cy_ - 84 - hop, 4, pa::Eyes::Happy, pa::Mouth::Tongue, m.accessory, false, pose);
  // Combo on top
  char sc[24];
  snprintf(sc, sizeof(sc), "Combo x%d", v.combo);
  g->setFont(kFontMed);
  txt::drawCentered(g, sc, cx_, 80, v.combo >= 5 ? kYellow : kWhite);
  if (lastRes && now - lastRes < 600 && lastState != 3) {
    const char* t = lastState == 1 ? (it ? "Perfetto!" : "Perfect!") : (it ? "Bene!" : "Good!");
    g->setFont(kFontMed);
    const int w = txt::width(g, t) + 40;
    g->fillRoundRect(cx_ - w / 2, cy_ + 62, w, 38, 19, rgb(60, 44, 20));
    g->drawRoundRect(cx_ - w / 2, cy_ + 62, w, 38, 19, lastState == 1 ? kYellow : kGreen);
    txt::drawCentered(g, t, cx_, cy_ + 89, lastState == 1 ? kYellow : kGreen);
  }
  snprintf(sc, sizeof(sc), "%d/%d", min(v.notesSpawned, games::kRhythmNotes), games::kRhythmNotes);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, sc, cx_, cy_ + 126, kDim);
}

// ==== Motion games ===========================================================================

// ---- Maze: roll the ball on the wooden board to the bone ----------------------------------------
void UiRenderer::drawGameMaze(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  const int n = v.mazeN, C = v.mazeCell, x0 = v.mazeX0, y0 = v.mazeY0;
  if (!gameBg(g, (int)backdrop::Id::Wood)) {
    g->fillRoundRect(x0 - 10, y0 - 10, n * C + 20, n * C + 20, 12, rgb(120, 74, 40));
    g->fillRect(x0, y0, n * C, n * C, rgb(214, 164, 104));
  }
  // Holes
  for (int i = 0; i < v.holeCount; ++i) {
    const int hx = x0 + v.holes[i][1] * C + C / 2, hy = y0 + v.holes[i][0] * C + C / 2;
    g->fillCircle(hx, hy, C / 4 + 3, rgb(120, 80, 44));
    g->fillCircle(hx, hy, C / 4, rgb(30, 18, 10));
    g->fillCircle(hx + 2, hy + 2, C / 4 - 3, kBlack);
  }
  // Raised walls: shadow, body, highlight
  const uint16_t wall = rgb(236, 200, 144), wallHi = rgb(255, 232, 190), wallSh = rgb(120, 80, 44);
  auto hWall = [&](int x, int y, int len) {
    g->fillRect(x - 3 + 3, y - 3 + 4, len + 6, 6, wallSh);
    g->fillRoundRect(x - 3, y - 3, len + 6, 6, 2, wall);
    g->drawFastHLine(x - 2, y - 3, len + 4, wallHi);
  };
  auto vWall = [&](int x, int y, int len) {
    g->fillRect(x - 3 + 3, y - 3 + 4, 6, len + 6, wallSh);
    g->fillRoundRect(x - 3, y - 3, 6, len + 6, 2, wall);
    g->drawFastVLine(x - 3, y - 2, len + 4, wallHi);
  };
  for (int r = 0; r < n; ++r) {
    for (int c = 0; c < n; ++c) {
      const uint8_t w = v.maze[r][c];
      const int x = x0 + c * C, y = y0 + r * C;
      if (w & 1) hWall(x, y, C);
      if (w & 8) vWall(x, y, C);
      if (r == n - 1 && (w & 4)) hWall(x, y + C, C);
      if (c == n - 1 && (w & 2)) vWall(x + C, y, C);
    }
  }
  const int gx = x0 + v.goalC * C + C / 2, gy = y0 + v.goalR * C + C / 2;
  av::glow(gx, gy, C * 2 / 3, 255, 230, 150, 110);
  pa::drawBone(g, gx, gy + (int)(sinf(now / 180.0f) * 2), C * 3 / 5, kBoneColor);
  const int br = (int)(C * 0.22f);
  if (v.fellMs) {   // shrinking into the hole
    const float p = min(1.0f, (now - v.fellMs) / 500.0f);
    if (p < 1) pa::drawTennisBall(g, (int)v.px, (int)v.py, max(2, (int)(br * (1 - p))));
  } else {
    av::shadow((int)v.px + 3, (int)v.py + 4, br + 2, br, 150);
    pa::drawTennisBall(g, (int)v.px, (int)v.py, br);
  }
  const uint32_t left = leftMs(games::kMazeMs, now - v.phaseStartMs);
  bezel(g, left / (float)games::kMazeMs, kGreen);
  hudTimer(g, cx_, 50, left);
  char t[32];
  snprintf(t, sizeof(t), it ? "Livello %d/%d" : "Level %d/%d", min(v.mazeLevel + 1, games::kMazeLevels), games::kMazeLevels);
  hudChip(g, cx_, 418, t, kWhite, kNoIcon, 0, 30);
  if (v.levelDoneMs) {
    kit::pillAuto(g, cx_, cy_, it ? "Osso trovato!" : "Bone found!", 150, 40, rgb(80, 200, 100), rgb(40, 140, 60));
  } else if (v.fellMs) {
    kit::pillAuto(g, cx_, cy_, it ? "Buca! Si riparte" : "Hole! Start again", 150, 40, rgb(240, 90, 90), rgb(180, 40, 50));
  }
}

// ---- Balance: the tower of treats on Pepita's nose ---------------------------------------------
void UiRenderer::drawGameBalance(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  gameBg(g, (int)backdrop::Id::Meadow);
  const int dogX = (int)v.px;
  const int baseY = 266;
  // Wind streaks
  if (v.wind != 0 && !v.droppedMs) {
    const int dir = v.wind > 0 ? 1 : -1;
    for (int i = 0; i < 6; ++i) {
      const int y = 130 + i * 34;
      const int x = (int)((now / 3 + i * 97) % 520) - 30;
      const int xx = dir > 0 ? x : w_ - x;
      g->drawFastHLine(xx, y, 46, rgb(235, 245, 255));
      g->drawFastHLine(xx + 10 * dir, y + 3, 26, rgb(200, 220, 240));
    }
  }
  const bool worried = fabsf(v.angle) > 0.35f;
  av::shadow(dogX, 392, 66, 10, 120);
  pa::drawSitting(g, dogX - 64, baseY - 8, 4, worried ? pa::Eyes::Big : pa::Eyes::Open,
                  worried ? pa::Mouth::Open : pa::Mouth::Smile, m.accessory, false,
                  pa::Pose{0, false, false, worried});
  if (v.droppedMs) {   // the tower falls apart
    const float p = min(1.0f, (now - v.droppedMs) / 600.0f);
    const float dir = v.angle > 0 ? 1 : -1;
    for (int i = 0; i < v.stack; ++i) {
      const float sx = dogX + dir * (40 + i * 10) * p + (i % 2 ? 8 : -8) * p;
      const float sy = baseY - (i * 13) * (1 - p) + (392 - baseY) * p - (i % 3) * 8 * p;
      drawTreat(g, i, (int)sx, (int)sy);
    }
  } else {
    const float spacing = min(14.0f, 170.0f / max(1, v.stack));
    const float sa = sinf(v.angle), ca = cosf(v.angle);
    for (int i = 0; i < v.stack; ++i) {
      const float d = 8 + i * spacing;
      drawTreat(g, i, dogX + (int)(sa * d), baseY - (int)(ca * d));
    }
  }
  // Danger gauge on top: green in the middle, red at the ends, pointer = lean.
  const float lean = max(-1.0f, min(1.0f, v.angle / 0.62f));
  const int gr = 206;
  for (int k = 0; k < 12; ++k) {
    const float a0 = 222 + k * 8, a1 = a0 + 8;
    const float d = fabsf((a0 + 4) - 270) / 48.0f;
    const uint16_t c = d < 0.35f ? rgb(80, 210, 90) : (d < 0.7f ? rgb(255, 200, 60) : rgb(240, 80, 70));
    g->fillArc(cx_, cy_, gr + 8, gr - 2, a0, a1 - 0.6f, c);
  }
  const float pa_ = (270 + lean * 48) * kPi / 180.0f;
  const int px = cx_ + (int)(cosf(pa_) * (gr - 6)), py = cy_ + (int)(sinf(pa_) * (gr - 6));
  const int qx = cx_ + (int)(cosf(pa_ - 0.05f) * (gr - 26)), qy = cy_ + (int)(sinf(pa_ - 0.05f) * (gr - 26));
  const int rx = cx_ + (int)(cosf(pa_ + 0.05f) * (gr - 26)), ry = cy_ + (int)(sinf(pa_ + 0.05f) * (gr - 26));
  g->fillTriangle(px, py, qx, qy, rx, ry, kWhite);
  char sc[12];
  snprintf(sc, sizeof(sc), "x%d", v.stack);
  hudChip(g, cx_, 74, sc, kWhite, kIconBone, kBoneColor, 34, kFontMed);
  if (v.droppedMs) {
    g->setFont(kFontBig);
    shadowText(g, it ? "Crollata!" : "Crash!", cx_, 140, rgb(255, 110, 110));
  }
}

// ---- Sled: downhill on the snow, seen from above -------------------------------------------------
void UiRenderer::drawGameSled(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  if (!gameBg(g, (int)backdrop::Id::Snow)) g->fillRect(0, 0, w_, h_, rgb(220, 232, 246));
  const int sc = (int)v.sledScroll;
  for (int i = 0; i < 16; ++i) {    // snow ripples scrolling up
    const int y = ((i * 37 - sc) % 520 + 520) % 520 - 30;
    const int x = (i * 131) % 380 + 40;
    g->drawFastHLine(x, y, 30, rgb(196, 212, 236));
    g->drawFastHLine(x + 6, y + 2, 16, rgb(206, 220, 240));
  }
  // Tracks behind the sled (above it on screen).
  for (int y = 0; y < games::kSledY - 10; y += 6) {
    const float back = (games::kSledY - y) / 360.0f;
    const int x = (int)(v.px - v.vx * back);
    g->fillRect(x - 15, y, 4, 5, rgb(170, 190, 220));
    g->fillRect(x + 12, y, 4, 5, rgb(170, 190, 220));
  }
  for (const games::Thing& t : v.things) {
    if (!t.active || t.y < -40 || t.y > h_ + 40) continue;
    const int x = (int)t.x, y = (int)t.y;
    switch (t.type) {
      case 0:   // fir tree from above, with snow
        av::shadow(x + 8, y + 10, 30, 26, 110);
        g->fillCircle(x, y, 27, rgb(26, 80, 46));
        g->fillCircle(x - 2, y - 2, 20, rgb(40, 110, 60));
        g->fillCircle(x - 3, y - 3, 11, rgb(56, 138, 76));
        g->fillCircle(x - 11, y - 9, 5, kWhite);
        g->fillCircle(x + 10, y + 5, 4, kWhite);
        g->fillCircle(x + 2, y - 16, 3, kWhite);
        break;
      case 1:   // kibble with a glint
        av::glow(x, y, 20, 255, 210, 120, 80);
        g->fillCircle(x, y, 10, rgb(150, 95, 50));
        g->fillCircle(x - 3, y - 3, 4, rgb(205, 150, 92));
        break;
      case 2:
        av::glow(x, y, 34, 255, 220, 140, 110);
        pa::drawGift(g, x, y, 32);
        break;
      default:  // snowman
        av::shadow(x + 6, y + 8, 24, 20, 100);
        g->fillCircle(x, y, 22, kWhite);
        g->fillCircle(x, y - 2, 13, rgb(240, 244, 250));
        g->fillCircle(x, y - 2, 3, kOrange);
        g->fillRect(x - 14, y - 4, 28, 4, kRed);
        break;
    }
  }
  // Sled + Pepita (riding towards you).
  const bool stunned = (int32_t)(now - v.stunUntilMs) < 0;
  if (!stunned || (now / 100) % 2) {
    const int x = (int)v.px, y = games::kSledY;
    av::shadow(x + 4, y + 46, 46, 8, 110);
    kit::gradRect(g, x - 40, y + 6, 80, 34, 12, rgb(240, 70, 70), rgb(170, 30, 40));
    g->drawFastHLine(x - 30, y + 8, 60, rgb(255, 150, 150));
    g->fillRect(x - 32, y + 40, 4, 6, rgb(120, 120, 130));
    g->fillRect(x + 28, y + 40, 4, 6, rgb(120, 120, 130));
    g->fillRoundRect(x - 44, y + 44, 88, 5, 2, rgb(210, 210, 220));
    pa::drawSitting(g, x - 48, y - 60, 3, stunned ? pa::Eyes::Big : pa::Eyes::Happy,
                    stunned ? pa::Mouth::Open : pa::Mouth::Tongue, m.accessory, false,
                    pa::Pose{0, false, false, false, false, -0.25f + v.vx / 1400.0f, 0.25f + v.vx / 1400.0f});
  }
  if (now - v.lastHitMs < 450 && v.lastHitMs) {
    char p[6];
    snprintf(p, sizeof(p), "+%u", (unsigned)v.lastMs);
    g->setFont(kFontBig);
    shadowText(g, p, (int)v.px, games::kSledY - 70, v.lastMs > 1 ? kPink : rgb(40, 150, 70));
  }
  const uint32_t left = leftMs(games::kSledMs, now - v.phaseStartMs);
  bezel(g, left / (float)games::kSledMs, rgb(80, 170, 255));
  hudTimer(g, cx_, 50, left);
  // Lives + score in one glass pill at the bottom.
  char sc2[20];
  snprintf(sc2, sizeof(sc2), it ? "Punti %d" : "Score %d", v.score);
  g->setFont(kFontSmallBold);
  const int tw = txt::width(g, sc2), w = tw + 130, h = 38, x = cx_ - w / 2, y = 396;
  shade(x, y, w, h, h / 2, 80);
  g->drawRoundRect(x, y, w, h, h / 2, kChipEdge);
  hudHearts(g, x + 52, y + h / 2, v.lives, 3, 16);
  g->drawFastVLine(x + 98, y + 9, h - 18, kChipEdge);
  txt::draw(g, sc2, x + 110, y + h / 2 + 6, kWhite);
}

// ---- Frisbee: side view of the meadow ------------------------------------------------------------
void UiRenderer::drawGameFrisbee(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  const int ground = games::kFrisbeeGround, X0 = games::kFrisbeeX0, X1 = games::kFrisbeeX1;
  gameBg(g, (int)backdrop::Id::Meadow);
  auto xOf = [&](float metres) { return X0 + (int)((X1 - X0) * metres / games::kFrisbeeMaxM); };
  // Field: white line, metre ticks, target rings
  g->fillRect(X0 - 10, ground + 12, X1 - X0 + 20, 2, rgb(235, 245, 230));
  const int z0 = xOf(v.zoneMin), z1 = xOf(v.zoneMax), zc = (z0 + z1) / 2, zr = max(14, (z1 - z0) / 2);
  g->fillEllipse(zc, ground + 12, zr + 8, 10, rgb(40, 120, 40));
  g->fillEllipse(zc, ground + 12, zr + 4, 8, rgb(110, 220, 90));
  g->fillEllipse(zc, ground + 12, zr * 2 / 3, 6, rgb(240, 230, 80));
  g->fillEllipse(zc, ground + 12, zr / 3, 3, rgb(110, 220, 90));
  g->setFont(kFontSmallBold);
  for (int mtr = 10; mtr < (int)games::kFrisbeeMaxM; mtr += 10) {
    const int x = xOf(mtr);
    g->fillRect(x - 1, ground + 6, 3, 14, kWhite);
    char l[6];
    snprintf(l, sizeof(l), "%d", mtr);
    shadowText(g, l, x, ground + 44, kWhite);
  }
  g->setFont(kFontTiny);
  shadowText(g, "m", xOf(46), ground + 44, kWhite);
  // HUD
  char t[32];
  snprintf(t, sizeof(t), it ? "Lanci %d/%d" : "Throws %d/%d", min(v.discs + 1, games::kFrisbeeThrows),
           games::kFrisbeeThrows);
  g->setFont(kFontSmallBold);
  shadowText(g, t, cx_, 62, kWhite);
  snprintf(t, sizeof(t), it ? "Punti %d" : "Score %d", v.score);
  if (fabsf(v.windM) >= 0.5f) {
    hudChip(g, cx_ - 66, 94, t, kWhite, pa::Icon::Star, kYellow, 32);
    char w[24];
    snprintf(w, sizeof(w), "%+.0f m", v.windM);
    const int cw = hudChip(g, cx_ + 74, 94, w, kWhite, pa::Icon::Cloud, kWhite, 32);
    const int d = v.windM > 0 ? 1 : -1, ax = cx_ + 74 + d * (cw / 2 + 16);
    g->fillRect(ax - 10, 93, 20, 3, kWhite);
    g->fillTriangle(ax + d * 16, 94, ax + d * 6, 88, ax + d * 6, 100, kWhite);
  } else {
    hudChip(g, cx_, 94, t, kWhite, pa::Icon::Star, kYellow, 32);
  }
  const uint16_t discC = rgb(236, 60, 90), discHi = rgb(255, 150, 170);
  if (!v.discMs) {   // aiming
    av::shadow(X0 + 20, ground + 6, 40, 7, 110);
    pa::drawSitting(g, X0 - 28, ground - 92, 3, pa::Eyes::Big, pa::Mouth::Tongue, m.accessory, false,
                    pa::Pose{(int8_t)roundf(sinf(now / 60.0f) * 2)});
    g->fillEllipse(X0 + 40, ground - 40, 17, 6, discC);
    g->fillEllipse(X0 + 40, ground - 42, 10, 2, discHi);
    const char* hint = m.imu ? (it ? "Scatta il polso per lanciare!" : "Flick your wrist to throw!")
                             : (it ? "Tieni premuto e lascia" : "Hold and release");
    hudChip(g, cx_, 170, hint, kWhite, kNoIcon, 0, 32);
    if (v.charging) {
      kit::bar(g, cx_ - 110, 412, 220, 14, v.power, v.power > 0.85f ? kRed : kYellow);
    }
    return;
  }
  const uint32_t el = now - v.discMs;
  const float p = min(1.0f, el / (float)games::kFrisbeeFlightMs);
  const int lx = xOf(v.discDist);
  const float h = 60 + v.power * 110;
  auto discAt = [&](float q, int& x, int& y) {
    x = X0 + (int)((lx - X0) * q);
    y = ground - 40 - (int)(sinf(q * kPi) * h) + (int)(q * 22);
  };
  // dashed trail behind the disc
  for (int k = 1; k <= 12; ++k) {
    const float q = p - k * 0.035f;
    if (q <= 0) break;
    int x, y;
    discAt(q, x, y);
    if (k % 2) g->fillCircle(x, y, 2, kWhite);
  }
  int dx, dy;
  discAt(p, dx, dy);
  // Pepita runs to the landing point and jumps for a good one.
  const float rp = min(1.0f, el / (games::kFrisbeeFlightMs * 0.92f));
  const int rx = X0 + (int)((lx - X0) * rp);
  const bool caught = v.lastPoints >= 2;
  int jump = 0;
  if (caught && el > games::kFrisbeeFlightMs - 250 && el < games::kFrisbeeFlightMs + 500) {
    const float jp = (el - (games::kFrisbeeFlightMs - 250)) / 750.0f;
    jump = (int)(sinf(jp * kPi) * 40);
  }
  av::shadow(rx, ground + 6, 46 - jump / 3, 7, 110);
  if (el < games::kFrisbeeFlightMs || !caught) {
    pa::drawRun(g, rx - 54, ground - 66 - jump, 3, rp < 1 ? (int)(now / 80) : 0);
  } else {
    pa::drawRun(g, rx - 54, ground - 66 - jump, 3, 2);
  }
  if (el < games::kFrisbeeFlightMs) {
    g->fillEllipse(dx, dy, 16, 5, discC);
    g->fillEllipse(dx, dy - 2, 9, 2, discHi);
  } else if (!caught) {
    g->fillEllipse(lx, ground + 8, 16, 4, discC);
  } else {
    g->fillEllipse(rx + 40, ground - 50 - jump, 14, 5, discC);   // in her mouth
  }
  if (v.lastPoints >= 0) {
    static const char* const kIt[] = {"Fuori!", "Vicino! +1", "Presa! +2", "Al volo! +3"};
    static const char* const kEn[] = {"Out!", "Close! +1", "Caught! +2", "Perfect! +3"};
    const int lp = max(0, min(3, v.lastPoints));
    g->setFont(kFontBig);
    shadowText(g, it ? kIt[lp] : kEn[lp], cx_, 168, lp >= 2 ? kYellow : (lp ? kWhite : rgb(255, 110, 110)));
    char d[16];
    snprintf(d, sizeof(d), "%.0f m", v.discDist);
    g->setFont(kFontSmallBold);
    shadowText(g, d, cx_, 196, kWhite);
  }
}

// ---- Says: "Pepita says..." ----------------------------------------------------------------------
void UiRenderer::drawGameSays(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  kit::pageBg(g, cx_, cy_, w_ / 2);
  // Score + lives
  char sc[20];
  snprintf(sc, sizeof(sc), it ? "Punti %d" : "Score %d", v.score);
  g->setFont(kFontSmallBold);
  const int tw = txt::width(g, sc), cw = tw + 118, chx = cx_ - cw / 2;
  g->fillRoundRect(chx, 48, cw, 34, 17, kit::kGlass);
  g->drawRoundRect(chx, 48, cw, 34, 17, kChipEdge);
  txt::draw(g, sc, chx + 16, 71, kWhite);
  hudHearts(g, chx + tw + 60, 65, games::kSaysErrors - v.errors, games::kSaysErrors, 15);
  // Purple glass bubble
  const int bx = cx_ - 172, by = 100, bw = 344, bh = 126;
  const uint16_t edge = rgb(190, 150, 255);
  kit::gradRect(g, bx, by, bw, bh, 26, rgb(96, 64, 160), rgb(58, 38, 104));
  g->drawRoundRect(bx, by, bw, bh, 26, edge);
  g->drawRoundRect(bx + 1, by + 1, bw - 2, bh - 2, 25, kit::scale(edge, 0.6f));
  g->fillTriangle(cx_ - 22, by + bh - 1, cx_ + 10, by + bh - 1, cx_ - 10, by + bh + 22, rgb(58, 38, 104));
  g->drawLine(cx_ - 22, by + bh, cx_ - 10, by + bh + 22, edge);
  g->drawLine(cx_ + 10, by + bh, cx_ - 10, by + bh + 22, edge);
  pa::Eyes eyes = pa::Eyes::Open;
  pa::Mouth mouth = pa::Mouth::Smile;
  if (v.saysState == 0) {
    g->setFont(kFontMed);
    txt::drawCentered(g, it ? "Torna dritto..." : "Hold it level...", cx_, by + 72, kWhite);
  } else {
    // icon disc on the left, two lines of text on the right
    const int ix = bx + 56, iy = by + bh / 2;
    kit::gradDisc(g, ix, iy, 34, rgb(150, 110, 230), rgb(100, 70, 180));
    drawSaysMove(g, v.cmd, ix, iy, 48, kWhite);
    const int tx = bx + 104;
    if (v.saysState == 1) {
      g->setFont(kFontSmallBold);
      txt::draw(g, v.says ? (it ? "Pepita dice:" : "Pepita says:") : "...", tx, by + 52, rgb(220, 200, 255));
      eyes = pa::Eyes::Big;
      mouth = pa::Mouth::Open;
    } else {
      eyes = v.lastOk ? pa::Eyes::Happy : pa::Eyes::Sad;
      mouth = v.lastOk ? pa::Mouth::Tongue : pa::Mouth::Flat;
      const char* fb;
      if (v.lastOk) fb = it ? "Bravo!" : "Well done!";
      else if (!v.says) fb = it ? "Non l'ho detto!" : "I didn't say it!";
      else if (v.done == games::Move::None) fb = it ? "Troppo lento!" : "Too slow!";
      else fb = it ? "Mossa sbagliata!" : "Wrong move!";
      g->setFont(kFontSmallBold);
      txt::draw(g, fb, tx, by + 52, v.lastOk ? rgb(140, 255, 150) : rgb(255, 130, 130));
    }
    char line[40];
    g->setFont(kFontMed);
    kit::fit(g, saysText(v.cmd, it), line, sizeof(line), bw - 120);
    txt::draw(g, line, tx, by + 86, kWhite);
  }
  pa::drawSitting(g, cx_ - 64, 268, 4, eyes, mouth, m.accessory, false,
                  pa::Pose{(int8_t)(v.saysState == 2 && v.lastOk ? roundf(sinf(now / 60.0f) * 2) : 0)});
  if (v.saysState == 1) {   // time left to do the move
    const int32_t left = (int32_t)(v.cmdUntilMs - now);
    const uint32_t win = max<uint32_t>(1500, 3000 - v.saysRound * 75);
    const float f = max(0.0f, min(1.0f, left / (float)win));
    const int x = cx_ - 100, y = 396, w = 200, h = 26;
    g->fillRoundRect(x, y, w, h, h / 2, kit::kGlass);
    g->drawRoundRect(x, y, w, h, h / 2, kChipEdge);
    if (f > 0) kit::gradRect(g, x + 3, y + 3, max(h - 6, (int)((w - 6) * f)), h - 6, (h - 6) / 2,
                             f < 0.3f ? rgb(255, 110, 110) : rgb(170, 130, 255), f < 0.3f ? kRed : kPurple);
    char s[8];
    snprintf(s, sizeof(s), "%d s", (int)((max(0, (int)left) + 999) / 1000));
    g->setFont(kFontSmallBold);
    txt::drawCentered(g, s, cx_, y + h / 2 + 6, kWhite);
  }
}

// ---- Fireflies: night garden ---------------------------------------------------------------------
void UiRenderer::drawGameFireflies(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  if (!gameBg(g, (int)backdrop::Id::Night)) {
    for (int y = 0; y < h_; y += 12) g->fillRect(0, y, w_, 12, rgb(6, 10 + y / 40, 30 + y / 12));
  }
  for (int i = 0; i < 14; ++i) {   // twinkling stars on top of the painted ones
    const int x = (i * 151 + 37) % 400 + 33, y = (i * 97 + 11) % 200 + 40;
    if (((now / 300) + i) % 7 == 0) g->drawPixel(x, y, kWhite);
  }
  for (const games::Fly& f : v.flies) {
    if (!f.active) {
      if (f.caughtMs && now - f.caughtMs < 450) {
        const int r = 8 + (int)((now - f.caughtMs) / 12);
        g->drawCircle((int)f.x, (int)f.y, r, f.gold ? kYellow : kLime);
      }
      continue;
    }
    const bool lit = f.gold || (now + f.phase) % 2600 < 1700;
    const int x = (int)f.x, y = (int)f.y;
    if (lit) {
      const float pulse = 0.7f + 0.3f * sinf((now + f.phase) / 120.0f);
      if (f.gold) {
        av::glow(x, y, 34, 255, 200, 40, (uint8_t)(200 * pulse));
        g->fillCircle(x, y, 5, kYellow);
        g->fillCircle(x, y, 2, kWhite);
      } else {
        av::glow(x, y, 26, 170, 255, 60, (uint8_t)(190 * pulse));
        g->fillCircle(x, y, 4, rgb(220, 255, 140));
        g->fillCircle(x, y, 2, kWhite);
      }
    } else {
      g->fillCircle(x, y, 2, rgb(60, 70, 50));
    }
  }
  // The net: wooden handle, hoop, soft mesh
  const int nx = (int)v.px, ny = (int)v.py;
  for (int t = -2; t <= 2; ++t) g->drawLine(nx + 26 + t, ny + 24, nx + 80 + t, ny + 82, t == -2 ? rgb(200, 150, 90) : rgb(150, 100, 56));
  for (int k = -2; k <= 2; ++k) {
    const int o = k * 11, hl = (int)sqrtf(34.0f * 34 - o * o);
    g->drawFastHLine(nx - hl, ny + o, hl * 2, rgb(150, 150, 170));
    g->drawFastVLine(nx + o, ny - hl, hl * 2, rgb(150, 150, 170));
  }
  g->fillArc(nx, ny, 36, 32, 0, 360, rgb(220, 180, 110));
  g->fillArc(nx, ny, 36, 35, 200, 320, rgb(255, 230, 170));
  const uint32_t left = leftMs(games::kFliesMs, now - v.phaseStartMs);
  bezel(g, left / (float)games::kFliesMs, kLime);
  hudTimer(g, cx_, 50, left);
  char sc[20];
  snprintf(sc, sizeof(sc), it ? "Punti %d" : "Score %d", v.score);
  g->setFont(kFontSmallBold);
  shadowText(g, sc, cx_, 92, kWhite);
}

// ---- Steady hand: spirit level -------------------------------------------------------------------
void UiRenderer::drawGameSteady(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  kit::pageBg(g, cx_, cy_, w_ / 2);
  g->fillCircle(cx_, cy_, 196, rgb(8, 16, 12));
  g->drawCircle(cx_, cy_, 196, rgb(40, 70, 50));
  g->drawFastHLine(cx_ - 186, cy_, 372, rgb(40, 90, 56));
  g->drawFastVLine(cx_, cy_ - 186, 372, rgb(40, 90, 56));
  const float dx = v.px - cx_, dy = v.py - cy_;
  const float edge = (sqrtf(dx * dx + dy * dy) + 14) / max(1.0f, v.ringR);
  const bool out = v.outSinceMs != 0;
  const uint16_t rc = out ? ((now / 90) % 2 ? kRed : kOrange) : (edge > 0.8f ? kOrange : rgb(60, 230, 110));
  const int R = (int)v.ringR;
  g->fillArc(cx_, cy_, R + 6, R + 3, 0, 360, kit::scale(rc, 0.35f));
  g->fillArc(cx_, cy_, R + 3, R - 2, 0, 360, rc);
  g->fillArc(cx_, cy_, R - 2, R - 5, 0, 360, kit::scale(rc, 0.35f));
  g->drawCircle(cx_, cy_, max(4, R / 2), rgb(40, 90, 56));
  // Bubble: glossy, with a soft glow
  const int bx = (int)v.px, by = (int)v.py;
  av::glow(bx, by, 34, 80, 200, 255, 110);
  kit::gradDisc(g, bx, by, 15, rgb(200, 245, 255), rgb(70, 160, 220));
  g->fillEllipse(bx - 5, by - 6, 5, 3, kWhite);
  // Elapsed time: chip + orange progress on the bezel (towards the 60 s max)
  const uint32_t el = now - v.phaseStartMs;
  bezel(g, el / (float)games::kSteadyMaxMs, kOrange);
  hudTimer(g, cx_, 58, el);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, it ? "Mano ferma..." : "Steady...", cx_, 398, kWhite);
}
