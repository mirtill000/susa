// -----------------------------------------------------------------------------
//  ui_games.cpp - drawing of the arcade games added in v3 (logic in games.cpp):
//  Orbit, Simon (paw memory), Dig, Runner (park run) and Rhythm.
// -----------------------------------------------------------------------------
#include <math.h>

#include "games.h"
#include "pet_art.h"
#include "ui_renderer.h"
#include "ui_style.h"
#include "ui_text.h"

using namespace uistyle;

namespace {

constexpr uint16_t kSimonOn[4] = {rgb(255, 80, 90), rgb(70, 150, 255), rgb(70, 220, 110),
                                  rgb(255, 210, 60)};
constexpr uint16_t kSimonOff[4] = {rgb(90, 30, 36), rgb(26, 52, 96), rgb(26, 80, 42),
                                   rgb(90, 74, 22)};
constexpr uint16_t kDirt = rgb(120, 78, 44);
constexpr uint16_t kDirtDark = rgb(70, 44, 24);
constexpr uint16_t kBoneColor = rgb(245, 235, 215);

void polar(int cx, int cy, float deg, float r, int& x, int& y) {
  const float a = deg * kPi / 180.0f;
  x = cx + (int)(sinf(a) * r);
  y = cy - (int)(cosf(a) * r);
}

bool flashing(const games::View& v, uint32_t now, uint32_t ms = 350) {
  return v.flashMs && now - v.flashMs < ms;
}

}  // namespace

void UiRenderer::drawGameIcon(G* g, int kind, int cx, int cy, int sz, bool locked) {
  const uint16_t dim = locked ? kFaint : 0;
  switch ((games::Kind)kind) {
    case games::Kind::Catch: pa::drawIcon(g, pa::Icon::Ball, cx, cy, sz, kYellow); break;
    case games::Kind::Reflex: pa::drawIcon(g, pa::Icon::Bolt, cx, cy, sz, dim ? dim : kPurple); break;
    case games::Kind::Orbit:
      g->drawCircle(cx, cy, sz / 2, dim ? dim : kDim);
      g->drawCircle(cx, cy, sz / 2 - 1, dim ? dim : kDim);
      pa::drawBone(g, cx + sz / 3, cy - sz / 3, sz / 3, dim ? dim : kBoneColor);
      g->fillTriangle(cx, cy, cx + sz / 5, cy - sz / 8, cx + sz / 8, cy - sz / 5, kYellow);
      break;
    case games::Kind::Simon:
      for (int i = 0; i < 4; ++i) {
        int x, y;
        polar(cx, cy, i * 90.0f, sz / 3.0f, x, y);
        g->fillCircle(x, y, sz / 6, dim ? dim : kSimonOn[i]);
      }
      break;
    case games::Kind::Dig:
      g->fillEllipse(cx, cy + sz / 5, sz / 2, sz / 4, dim ? dim : kDirt);
      pa::drawBone(g, cx, cy - sz / 10, sz / 2, dim ? kDim : kBoneColor);
      break;
    case games::Kind::Runner: pa::drawTree(g, cx, cy + sz / 2, sz); break;
    case games::Kind::Rhythm:
      pa::drawIcon(g, pa::Icon::Paw, cx - sz / 6, cy + sz / 8, sz * 2 / 3, dim ? dim : kPink);
      g->fillCircle(cx + sz / 3, cy + sz / 6, sz / 9, dim ? dim : kYellow);
      g->fillRect(cx + sz / 3 + sz / 10, cy - sz / 3, 3, sz / 2, dim ? dim : kYellow);
      break;
    default: break;
  }
  if (locked) pa::drawIcon(g, pa::Icon::Lock, cx + sz / 3, cy + sz / 3, sz / 2, kDim);
}

// ---- Orbit: the aim spins round Pepita, tap when it points at the bone ----------------
void UiRenderer::drawGameOrbit(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const int R = games::kRingR;
  g->fillArc(cx_, cy_, R + 6, R - 6, 0, 360, kFaint);
  // Target zone on the ring (fillArc angles: 0 = 3 o'clock, clockwise).
  const float a0 = v.target - v.targetSize / 2 - 90, a1 = v.target + v.targetSize / 2 - 90;
  g->fillArc(cx_, cy_, R + 6, R - 6, a0, a1, rgb(40, 120, 60));
  int bx, by;
  polar(cx_, cy_, v.target, R, bx, by);
  pa::drawBone(g, bx, by, 30, kBoneColor);
  if (flashing(v, now)) g->drawCircle(cx_, cy_, R + 10, v.flashGood ? kGreen : kRed);

  // Pepita in the middle, the aim around her.
  pa::drawSitting(g, cx_ - 48, cy_ - 48, 3, pa::Eyes::Big, pa::Mouth::Tongue, m.accessory, false);
  int x0, y0, x1, y1;
  polar(cx_, cy_, v.aim, 70, x0, y0);
  polar(cx_, cy_, v.aim, 138, x1, y1);
  for (int t = -1; t <= 1; ++t) g->drawLine(x0 + t, y0, x1 + t, y1, kYellow);
  int hx1, hy1, hx2, hy2, tipx, tipy;
  polar(cx_, cy_, v.aim - 5, 130, hx1, hy1);
  polar(cx_, cy_, v.aim + 5, 130, hx2, hy2);
  polar(cx_, cy_, v.aim, 152, tipx, tipy);
  g->fillTriangle(hx1, hy1, hx2, hy2, tipx, tipy, kYellow);

  if (v.thrownMs && now - v.thrownMs < 650) {
    const float p = (now - v.thrownMs) / 650.0f;
    int tx, ty;
    polar(cx_, cy_, v.thrownAngle, 60 + p * (R - 60), tx, ty);
    pa::drawTennisBall(g, tx, ty, 11);
  }
  char sc[24];
  snprintf(sc, sizeof(sc), "%d / %d", v.hits, v.throws);
  g->setFont(kFontMed);
  txt::drawCentered(g, sc, cx_, cy_ + 120, kWhite);
  g->setFont(kFontSmall);
  snprintf(sc, sizeof(sc), m.italian ? "lanci %d/%d" : "throws %d/%d", v.throws, games::kOrbitThrows);
  txt::drawCentered(g, sc, cx_, cy_ - 112, kDim);
}

// ---- Simon: four coloured paws ----------------------------------------------------------
void UiRenderer::drawGameSimon(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  for (int i = 0; i < 4; ++i) {
    int x, y;
    polar(cx_, cy_, i * 90.0f, 118, x, y);
    const bool lit = v.lit == i;
    g->fillCircle(x, y, lit ? 66 : 60, lit ? kSimonOn[i] : kSimonOff[i]);
    pa::drawIcon(g, pa::Icon::Paw, x, y, lit ? 62 : 52, lit ? kWhite : kSimonOn[i]);
  }
  g->fillCircle(cx_, cy_, 44, kCard);
  char n[8];
  snprintf(n, sizeof(n), "%d", max(0, v.seqLen - (v.showing ? 0 : 0)));
  g->setFont(kFontBig);
  txt::drawCentered(g, n, cx_, cy_ + 6, kWhite);
  g->setFont(kFontSmall);
  const char* hint = v.showing ? (m.italian ? "guarda" : "watch") : (m.italian ? "tocca a te" : "your turn");
  txt::drawCentered(g, hint, cx_, cy_ + 26, v.showing ? kDim : kGreen);
  if (flashing(v, now, 500)) {
    g->drawCircle(cx_, cy_, 200, v.flashGood ? kGreen : kRed);
    g->drawCircle(cx_, cy_, 201, v.flashGood ? kGreen : kRed);
  }
}

// ---- Dig: find the buried bone --------------------------------------------------------------
void UiRenderer::drawGameDig(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const int N = games::kDigN, C = games::kDigCell;
  const int x0 = cx_ - N * C / 2, y0 = cy_ - N * C / 2 + 10;
  char top[40];
  snprintf(top, sizeof(top), m.italian ? "Osso %d/%d   scavi %d" : "Bone %d/%d   digs %d",
           min(v.digRound + 1, games::kDigRounds), games::kDigRounds, v.digsLeft);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, top, cx_, y0 - 14, kWhite);
  g->fillRoundRect(x0 - 6, y0 - 6, N * C + 12, N * C + 12, 14, rgb(40, 70, 30));
  for (int r = 0; r < N; ++r) {
    for (int c = 0; c < N; ++c) {
      const int cx = x0 + c * C + C / 2, cy = y0 + r * C + C / 2;
      const int d = v.dug[r][c];
      if (d < 0) {  // grass with a little mound
        g->fillRoundRect(cx - C / 2 + 2, cy - C / 2 + 2, C - 4, C - 4, 8, rgb(60, 120, 50));
        g->fillEllipse(cx, cy + 8, 16, 8, kDirt);
        g->fillEllipse(cx - 3, cy + 5, 9, 5, rgb(150, 100, 60));
      } else if (d == 0) {
        g->fillRoundRect(cx - C / 2 + 2, cy - C / 2 + 2, C - 4, C - 4, 8, kDirtDark);
        pa::drawBone(g, cx, cy + (int)(sinf(now / 150.0f) * 2), 30, kBoneColor);
      } else {
        g->fillRoundRect(cx - C / 2 + 2, cy - C / 2 + 2, C - 4, C - 4, 8, kDirtDark);
        g->fillEllipse(cx, cy, 18, 12, rgb(30, 18, 10));
        // Hot (red) when close, cold (blue) when far.
        static const uint16_t heat[] = {kWhite, kRed, kOrange, kYellow, kBlue, kBlue, kBlue, kBlue, kBlue};
        char n[4];
        snprintf(n, sizeof(n), "%d", d);
        g->setFont(kFontMed);
        txt::drawCentered(g, n, cx, cy + 9, heat[min(d, 8)]);
      }
    }
  }
  char sc[24];
  snprintf(sc, sizeof(sc), m.italian ? "Punti: %d" : "Score: %d", v.score);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, sc, cx_, y0 + N * C + 30, kYellow);
  if (v.digFound && flashing(v, now, 1200)) {
    g->setFont(kFontMed);
    txt::drawCentered(g, m.italian ? "Trovato!" : "Found it!", cx_, y0 - 40, kGreen);
  }
}

// ---- Runner: park run with jumps ------------------------------------------------------------
void UiRenderer::drawGameRunner(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const int ground = games::kRunnerGround;
  // Sky band and far trees (parallax).
  for (int y = 90; y < ground; y += 6) {
    const int k = (y - 90) * 40 / (ground - 90);
    g->fillRect(0, y, w_, 6, rgb(10, 25 + k / 2, 60 + k));
  }
  const int far = (int)(v.scroll * 0.35f);
  for (int i = 0; i < 4; ++i) {
    const int tx = ((i * 150 - far) % 600 + 600) % 600 - 60;
    pa::drawTree(g, tx, ground, 90 + (i % 2) * 30);
  }
  g->fillRect(0, ground, w_, 60, rgb(50, 110, 45));
  const int near = (int)v.scroll;
  for (int i = 0; i < 12; ++i) {  // grass tufts scrolling
    const int gx = ((i * 45 - near) % 540 + 540) % 540 - 30;
    g->drawLine(gx, ground + 14, gx + 4, ground + 6, rgb(90, 170, 70));
    g->drawLine(gx + 6, ground + 14, gx + 8, ground + 4, rgb(90, 170, 70));
  }
  // Obstacles and bones.
  for (const games::Obstacle& o : v.obs) {
    if (!o.active) continue;
    const int x = (int)o.x;
    if (o.type == 0) {
      g->fillEllipse(x, ground + 2, 24, 7, rgb(60, 130, 220));
      g->fillEllipse(x - 6, ground, 8, 2, rgb(150, 200, 255));
    } else if (o.type == 1) {
      g->fillRect(x - 16, ground - 36, 6, 36, rgb(170, 120, 70));
      g->fillRect(x + 10, ground - 36, 6, 36, rgb(170, 120, 70));
      g->fillRect(x - 18, ground - 30, 36, 5, rgb(200, 150, 90));
      g->fillRect(x - 18, ground - 16, 36, 5, rgb(200, 150, 90));
    } else if (!o.scored) {
      pa::drawBone(g, x, ground - 92 + (int)(sinf(now / 200.0f + o.x) * 4), 26, kBoneColor);
    }
  }
  // Pepita
  const int sc = 3, w = 36 * sc, h = 24 * sc;
  const int y = ground - h + 6 - (int)v.runnerY;
  if (v.runnerY > 2) g->fillEllipse(games::kRunnerDogX, ground + 2, 26 - (int)v.runnerY / 8, 4, rgb(30, 70, 30));
  if (v.crashed) {
    pa::drawRun(g, games::kRunnerDogX - w / 2, y + 10, sc, 0, false, true);
  } else {
    pa::drawRun(g, games::kRunnerDogX - w / 2, y, sc, v.runnerY > 2 ? 2 : (int)(now / 80));
  }
  const uint32_t left = games::kRunnerMs - min<uint32_t>(games::kRunnerMs, now - v.phaseStartMs);
  g->fillArc(cx_, cy_, 228, 220, -90, -90 + 360.0f * left / games::kRunnerMs, kGreen);
  char sc2[24];
  snprintf(sc2, sizeof(sc2), "%d", v.passed + v.bones * 3);
  g->setFont(kFontBig);
  txt::drawCentered(g, sc2, cx_, 72, kWhite);
  g->setFont(kFontSmall);
  txt::drawCentered(g, m.italian ? "tocca per saltare" : "tap to jump", cx_, ground + 50, kWhite);
  if (v.crashed) {
    g->setFont(kFontMed);
    txt::drawCentered(g, m.italian ? "Splash!" : "Oops!", cx_, 180, kRed);
  }
}

// ---- Rhythm: paw notes fly to the ring ----------------------------------------------------
void UiRenderer::drawGameRhythm(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const int R = games::kRingR;
  const bool beat = flashing(v, now, 120) && v.flashGood;
  g->fillArc(cx_, cy_, R + 10, R - 10, 0, 360, beat ? kPurple : kPurpleDark);
  g->drawCircle(cx_, cy_, R, kPurple);
  for (const games::Note& n : v.notes) {
    if (!n.hitAtMs) continue;
    if (n.state == 0) {
      const float p = 1.0f - (float)((int32_t)(n.hitAtMs - now)) / 1400.0f;
      if (p < 0) continue;
      int x, y;
      polar(cx_, cy_, n.angle, 40 + p * (R - 40), x, y);
      pa::drawIcon(g, pa::Icon::Paw, x, y, 22 + (int)(p * 14), kPink);
    } else if (now - n.resolvedMs < 350) {
      int x, y;
      polar(cx_, cy_, n.angle, R, x, y);
      g->setFont(kFontSmallBold);
      const char* t = n.state == 1 ? (m.italian ? "Perfetto" : "Perfect")
                                   : (n.state == 2 ? (m.italian ? "Bene" : "Good") : "x");
      txt::drawCentered(g, t, x, y + 5, n.state == 1 ? kYellow : (n.state == 2 ? kGreen : kRed));
    }
  }
  // Pepita dances in the middle, bouncing on every note.
  const int hop = (int)(fabsf(sinf(now * kPi / max<uint32_t>(200, v.beatMs))) * 8);
  pa::drawSitting(g, cx_ - 48, cy_ - 56 - hop, 3, pa::Eyes::Happy, pa::Mouth::Tongue, m.accessory,
                  false, pa::Pose{(int8_t)roundf(sinf(now / 70.0f) * 2)});
  char sc[24];
  snprintf(sc, sizeof(sc), "combo %d", v.combo);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, sc, cx_, cy_ + 72, v.combo >= 5 ? kYellow : kWhite);
  snprintf(sc, sizeof(sc), "%d/%d", min(v.notesSpawned, games::kRhythmNotes), games::kRhythmNotes);
  g->setFont(kFontSmall);
  txt::drawCentered(g, sc, cx_, cy_ + 96, kDim);
}
