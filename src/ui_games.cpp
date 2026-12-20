// -----------------------------------------------------------------------------
//  ui_games.cpp - drawing of the arcade games added in v3 (logic in games.cpp):
//  Orbit, Simon (paw memory), Dig, Runner (park run) and Rhythm; v3.3 motion
//  games: Maze, Balance, Sled, Frisbee, Says, Fireflies, Steady.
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

void timerRing(lgfx::LGFXBase* g, int cx, int cy, uint32_t total, uint32_t elapsed, uint16_t c) {
  const uint32_t left = total - min<uint32_t>(total, elapsed);
  g->fillArc(cx, cy, 228, 220, -90, -90 + 360.0f * left / total, c);
}

void scoreTop(lgfx::LGFXBase* g, int cx, int y, int score) {
  char sc[12];
  snprintf(sc, sizeof(sc), "%d", score);
  g->setFont(kFontBig);
  txt::drawCentered(g, sc, cx, y, kWhite);
}

// Biscuit, bone or kibble of the Balance tower.
void drawTreat(lgfx::LGFXBase* g, int i, int x, int y) {
  switch (i % 3) {
    case 0:
      g->fillRoundRect(x - 17, y - 6, 34, 12, 5, rgb(205, 150, 80));
      g->fillCircle(x - 8, y, 1, rgb(140, 90, 40));
      g->fillCircle(x + 8, y, 1, rgb(140, 90, 40));
      break;
    case 1: pa::drawBone(g, x, y, 34, kBoneColor); break;
    default:
      g->fillEllipse(x, y, 15, 7, rgb(150, 95, 50));
      g->fillEllipse(x - 4, y - 2, 6, 2, rgb(190, 135, 80));
      break;
  }
}

void drawSaysMove(lgfx::LGFXBase* g, games::Move mv, int cx, int cy, int sz, uint16_t c) {
  const int h = sz / 2;
  switch (mv) {
    case games::Move::Left:
    case games::Move::Right: {
      const int d = mv == games::Move::Left ? -1 : 1;
      g->fillRect(cx - h / 2 - (d > 0 ? h / 3 : 0), cy - h / 6, h + h / 3, h / 3, c);
      g->fillTriangle(cx + d * h, cy, cx + d * h / 3, cy - h / 2, cx + d * h / 3, cy + h / 2, c);
      break;
    }
    case games::Move::Forward:
      g->fillRect(cx - h / 6, cy - h / 3, h / 3, h + h / 3, c);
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
    case games::Move::Left: return it ? "Inclina a sinistra" : "Tilt left";
    case games::Move::Right: return it ? "Inclina a destra" : "Tilt right";
    case games::Move::Forward: return it ? "Inclina in avanti" : "Tilt forward";
    case games::Move::Shake: return it ? "Scuoti!" : "Shake!";
    case games::Move::Twist: return it ? "Ruota il polso" : "Twist your wrist";
    default: return "";
  }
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
    case games::Kind::Maze: {
      const int h = sz / 2;
      const uint16_t c = dim ? dim : rgb(230, 200, 150);
      g->drawRect(cx - h, cy - h, sz, sz, c);
      g->drawRect(cx - h + 1, cy - h + 1, sz - 2, sz - 2, c);
      g->fillRect(cx - h, cy - h / 3, h, 3, c);
      g->fillRect(cx, cy - h, 3, h, c);
      g->fillRect(cx - h / 3, cy + h / 3, h + h / 3, 3, c);
      if (!dim) pa::drawTennisBall(g, cx - h / 2, cy - h / 2 - 2, sz / 9);
      pa::drawBone(g, cx + h / 2, cy + h * 2 / 3 - 2, sz / 3, dim ? kDim : kBoneColor);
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
      g->fillEllipse(cx, cy, sz / 2, sz / 5, dim ? dim : kOrange);
      g->fillEllipse(cx, cy - 2, sz / 3, sz / 9, dim ? dim : rgb(255, 200, 90));
      g->drawLine(cx - sz / 2, cy + sz / 3, cx - sz / 5, cy + sz / 4, dim ? dim : kDim);
      g->drawLine(cx - sz / 2, cy + sz / 4 + 6, cx - sz / 4, cy + sz / 5 + 4, dim ? dim : kDim);
      break;
    case games::Kind::Says:
      g->fillRoundRect(cx - sz / 2, cy - sz / 3, sz, sz * 2 / 3, sz / 5, dim ? dim : kBubble);
      g->fillTriangle(cx - sz / 4, cy + sz / 3 - 1, cx - sz / 8, cy + sz / 3 - 1, cx - sz / 3, cy + sz / 2, dim ? dim : kBubble);
      drawSaysMove(g, games::Move::Right, cx, cy, sz / 2, dim ? kDim : kPurple);
      break;
    case games::Kind::Fireflies:
      for (int i = 0; i < 3; ++i) {
        const int x = cx + (i - 1) * sz / 3, y = cy + (i == 1 ? -sz / 5 : sz / 8);
        if (!dim) g->fillCircle(x, y, sz / 7, rgb(70, 90, 20));
        g->fillCircle(x, y, sz / 14 + 1, dim ? dim : rgb(230, 255, 120));
      }
      break;
    case games::Kind::Steady:
      g->drawCircle(cx, cy, sz / 2, dim ? dim : kGreen);
      g->drawCircle(cx, cy, sz / 2 - 1, dim ? dim : kGreen);
      g->drawCircle(cx, cy, sz / 4, dim ? dim : kDim);
      g->fillCircle(cx + sz / 10, cy - sz / 12, sz / 7, dim ? dim : rgb(150, 220, 255));
      if (!dim) g->fillCircle(cx + sz / 10 - 3, cy - sz / 12 - 3, 2, kWhite);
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


// ==== Motion games ===========================================================================

// ---- Maze: roll the ball to the bone ------------------------------------------------------------
void UiRenderer::drawGameMaze(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const int n = v.mazeN, C = v.mazeCell, x0 = v.mazeX0, y0 = v.mazeY0;
  timerRing(g, cx_, cy_, games::kMazeMs, now - v.phaseStartMs, kGreen);
  g->fillRoundRect(x0 - 8, y0 - 8, n * C + 16, n * C + 16, 12, rgb(70, 48, 30));
  g->fillRect(x0, y0, n * C, n * C, rgb(112, 80, 50));
  const uint16_t wall = rgb(235, 210, 160);
  for (int r = 0; r < n; ++r) {
    for (int c = 0; c < n; ++c) {
      const uint8_t w = v.maze[r][c];
      const int x = x0 + c * C, y = y0 + r * C;
      if (w & 1) g->fillRect(x - 2, y - 2, C + 4, 4, wall);
      if (w & 8) g->fillRect(x - 2, y - 2, 4, C + 4, wall);
      if (r == n - 1 && (w & 4)) g->fillRect(x - 2, y + C - 2, C + 4, 4, wall);
      if (c == n - 1 && (w & 2)) g->fillRect(x + C - 2, y - 2, 4, C + 4, wall);
    }
  }
  for (int i = 0; i < v.holeCount; ++i) {
    const int hx = x0 + v.holes[i][1] * C + C / 2, hy = y0 + v.holes[i][0] * C + C / 2;
    g->fillCircle(hx, hy, C / 4 + 2, rgb(60, 40, 24));
    g->fillCircle(hx, hy, C / 4 - 1, kBlack);
  }
  const int gx = x0 + v.goalC * C + C / 2, gy = y0 + v.goalR * C + C / 2;
  pa::drawBone(g, gx, gy + (int)(sinf(now / 180.0f) * 2), C * 3 / 5, kBoneColor);
  const int br = (int)(C * 0.22f);
  if (v.fellMs) {   // shrinking into the hole
    const float p = min(1.0f, (now - v.fellMs) / 500.0f);
    if (p < 1) pa::drawTennisBall(g, (int)v.px, (int)v.py, max(2, (int)(br * (1 - p))));
  } else {
    g->fillCircle((int)v.px + 2, (int)v.py + 3, br, rgb(60, 40, 24));
    pa::drawTennisBall(g, (int)v.px, (int)v.py, br);
  }
  char t[32];
  snprintf(t, sizeof(t), m.italian ? "Labirinto %d/%d" : "Maze %d/%d", min(v.mazeLevel + 1, games::kMazeLevels),
           games::kMazeLevels);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, t, cx_, y0 - 18, kWhite);
  const uint32_t left = (games::kMazeMs - min<uint32_t>(games::kMazeMs, now - v.phaseStartMs)) / 1000;
  snprintf(t, sizeof(t), "%u s", (unsigned)left);
  txt::drawCentered(g, t, cx_, y0 + n * C + 30, left < 15 ? kRed : kDim);
  if (v.levelDoneMs) {
    g->setFont(kFontMed);
    txt::drawCentered(g, m.italian ? "Osso trovato!" : "Bone found!", cx_, cy_ + 8, kGreen);
  } else if (v.fellMs) {
    g->setFont(kFontMed);
    txt::drawCentered(g, m.italian ? "Buca! Si riparte" : "Hole! Start again", cx_, cy_ + 8, kRed);
  }
}

// ---- Balance: the tower of treats on Pepita's nose ---------------------------------------------
void UiRenderer::drawGameBalance(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  for (int y = 0; y < 390; y += 10) g->fillRect(0, y, w_, 10, rgb(20 + y / 12, 30 + y / 10, 70 + y / 8));
  g->fillRect(0, 390, w_, 76, rgb(60, 120, 55));
  const int dogX = (int)v.px;
  const int baseY = 296;
  if (v.droppedMs) {   // the tower falls apart
    const float p = min(1.0f, (now - v.droppedMs) / 600.0f);
    const float dir = v.angle > 0 ? 1 : -1;
    for (int i = 0; i < v.stack; ++i) {
      const float sx = dogX + dir * (30 + i * 9) * p + (i % 2 ? 8 : -8) * p;
      const float sy = baseY - (i * 12) * (1 - p) + (392 - baseY) * p - (i % 3) * 8 * p;
      drawTreat(g, i, (int)sx, (int)sy);
    }
  } else {
    const float spacing = min(13.0f, 250.0f / max(1, v.stack));
    const float sa = sinf(v.angle), ca = cosf(v.angle);
    for (int i = 0; i < v.stack; ++i) {
      const float d = 8 + i * spacing;
      drawTreat(g, i, dogX + (int)(sa * d), baseY - (int)(ca * d));
    }
  }
  const bool worried = fabsf(v.angle) > 0.35f;
  pa::drawSitting(g, dogX - 48, baseY - 6, 3, worried ? pa::Eyes::Big : pa::Eyes::Open,
                  worried ? pa::Mouth::Open : pa::Mouth::Smile, m.accessory, false);
  // Wind streaks
  if (v.wind != 0 && !v.droppedMs) {
    const int dir = v.wind > 0 ? 1 : -1;
    for (int i = 0; i < 5; ++i) {
      const int y = 90 + i * 40;
      const int x = (int)((now / 3 + i * 97) % 520) - 30;
      const int xx = dir > 0 ? x : w_ - x;
      g->drawFastHLine(xx, y, 40, rgb(170, 190, 230));
    }
  }
  // Danger meter: how far the tower leans.
  const float lean = max(-1.0f, min(1.0f, v.angle / 0.62f));
  g->fillArc(cx_, cy_, 226, 216, 240, 300, kFaint);
  const uint16_t mc = fabsf(lean) > 0.6f ? kRed : (fabsf(lean) > 0.35f ? kOrange : kGreen);
  const float a = 270 + lean * 30;
  g->fillArc(cx_, cy_, 228, 214, a - 3, a + 3, mc);
  scoreTop(g, cx_, 70, v.stack);
  if (v.droppedMs) {
    g->setFont(kFontMed);
    txt::drawCentered(g, m.italian ? "Crollata!" : "Crash!", cx_, 150, kRed);
  }
}

// ---- Sled: downhill, seen from above ------------------------------------------------------------
void UiRenderer::drawGameSled(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  g->fillRect(0, 0, w_, h_, rgb(196, 212, 232));
  const int sc = (int)v.sledScroll;
  for (int i = 0; i < 14; ++i) {    // snow ripples scrolling up
    const int y = ((i * 37 - sc) % 520 + 520) % 520 - 30;
    const int x = (i * 131) % 380 + 40;
    g->drawFastHLine(x, y, 26, rgb(176, 194, 218));
    g->drawFastHLine(x + 6, y + 2, 14, rgb(176, 194, 218));
  }
  // Tracks behind the sled (above it on screen).
  for (int y = 0; y < games::kSledY - 20; y += 6) {
    const float back = (games::kSledY - y) / 360.0f;
    const int x = (int)(v.px - v.vx * back);
    g->fillRect(x - 13, y, 3, 4, rgb(165, 180, 205));
    g->fillRect(x + 11, y, 3, 4, rgb(165, 180, 205));
  }
  for (const games::Thing& t : v.things) {
    if (!t.active || t.y < -40 || t.y > h_ + 40) continue;
    const int x = (int)t.x, y = (int)t.y;
    switch (t.type) {
      case 0:   // fir tree from above, with snow
        g->fillCircle(x + 4, y + 6, 26, rgb(160, 176, 200));
        g->fillCircle(x, y, 26, rgb(30, 90, 50));
        g->fillCircle(x, y, 17, rgb(45, 120, 65));
        g->fillCircle(x, y, 8, rgb(60, 145, 80));
        g->fillCircle(x - 9, y - 8, 4, kWhite);
        g->fillCircle(x + 10, y + 4, 3, kWhite);
        break;
      case 1:
        g->fillCircle(x, y, 10, rgb(150, 95, 50));
        g->fillCircle(x - 3, y - 3, 4, rgb(195, 140, 85));
        break;
      case 2: pa::drawGift(g, x, y, 30); break;
      default:  // snowman
        g->fillCircle(x + 3, y + 5, 22, rgb(160, 176, 200));
        g->fillCircle(x, y, 22, kWhite);
        g->fillCircle(x, y - 2, 13, rgb(240, 244, 250));
        g->fillCircle(x, y - 2, 3, kOrange);
        break;
    }
  }
  // Sled + Pepita (front view, riding towards you).
  const bool stunned = (int32_t)(now - v.stunUntilMs) < 0;
  if (!stunned || (now / 100) % 2) {
    const int x = (int)v.px, y = games::kSledY;
    g->fillRoundRect(x - 34, y + 4, 68, 30, 10, kRed);
    g->fillRect(x - 30, y + 34, 4, 6, rgb(90, 90, 100));
    g->fillRect(x + 26, y + 34, 4, 6, rgb(90, 90, 100));
    g->fillRoundRect(x - 38, y + 38, 76, 5, 2, rgb(200, 200, 210));
    pa::drawSitting(g, x - 32, y - 40, 2, stunned ? pa::Eyes::Big : pa::Eyes::Happy,
                    stunned ? pa::Mouth::Open : pa::Mouth::Tongue, m.accessory, false,
                    pa::Pose{0, false, false, false, false, -0.25f + v.vx / 1400.0f, 0.25f + v.vx / 1400.0f});
  }
  if (now - v.lastHitMs < 450 && v.lastHitMs) {
    char p[6];
    snprintf(p, sizeof(p), "+%u", (unsigned)v.lastMs);
    g->setFont(kFontMed);
    txt::drawCentered(g, p, (int)v.px, games::kSledY - 56, v.lastMs > 1 ? kPink : rgb(30, 120, 60));
  }
  timerRing(g, cx_, cy_, games::kSledMs, now - v.phaseStartMs, kBlue);
  // Score + lives at the bottom.
  g->fillRoundRect(cx_ - 80, 380, 160, 44, 22, rgb(40, 50, 80));
  char sc2[12];
  snprintf(sc2, sizeof(sc2), "%d", v.score);
  g->setFont(kFontMed);
  txt::drawCentered(g, sc2, cx_ - 34, 410, kWhite);
  for (int i = 0; i < 3; ++i) {
    if (i < v.lives) pa::drawHeart(g, cx_ + 8 + i * 22, 402, 16, kPink);
    else pa::drawHeartOutline(g, cx_ + 8 + i * 22, 402, 16, kDim);
  }
}

// ---- Frisbee: side view of the meadow ------------------------------------------------------------
void UiRenderer::drawGameFrisbee(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const int ground = games::kFrisbeeGround, X0 = games::kFrisbeeX0, X1 = games::kFrisbeeX1;
  for (int y = 0; y < ground; y += 8) g->fillRect(0, y, w_, 8, rgb(40 + y / 10, 90 + y / 8, 160 + y / 10));
  g->fillRect(0, ground, w_, h_ - ground, rgb(70, 140, 60));
  auto xOf = [&](float metres) { return X0 + (int)((X1 - X0) * metres / games::kFrisbeeMaxM); };
  // Target zone
  const int z0 = xOf(v.zoneMin), z1 = xOf(v.zoneMax);
  g->fillRect(z0, ground, z1 - z0, 26, rgb(110, 190, 90));
  g->fillRect((z0 + z1) / 2 - 2, ground, 5, 26, kYellow);
  g->setFont(kFontSmall);
  for (int mtr = 10; mtr < (int)games::kFrisbeeMaxM; mtr += 10) {
    const int x = xOf(mtr);
    g->fillRect(x - 1, ground - 6, 3, 10, kWhite);
    char l[4];
    snprintf(l, sizeof(l), "%d", mtr);
    txt::drawCentered(g, l, x, ground + 46, rgb(200, 230, 190));
  }
  // Wind
  if (fabsf(v.windM) >= 0.5f) {
    char w[24];
    snprintf(w, sizeof(w), m.italian ? "vento %+.0f m" : "wind %+.0f m", v.windM);
    txt::drawCentered(g, w, cx_, 130, kWhite);
    const int d = v.windM > 0 ? 1 : -1;
    g->fillRect(cx_ - 20, 146, 40, 3, kWhite);
    g->fillTriangle(cx_ + d * 28, 147, cx_ + d * 18, 141, cx_ + d * 18, 153, kWhite);
  }
  char t[32];
  snprintf(t, sizeof(t), m.italian ? "Lancio %d/%d" : "Throw %d/%d", min(v.discs + 1, games::kFrisbeeThrows),
           games::kFrisbeeThrows);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, t, cx_, 100, kWhite);
  scoreTop(g, cx_, 70, v.score);

  if (!v.discMs) {   // aiming
    pa::drawSitting(g, X0 - 24, ground - 60, 2, pa::Eyes::Big, pa::Mouth::Tongue, m.accessory, false,
                    pa::Pose{(int8_t)roundf(sinf(now / 60.0f) * 2)});
    g->fillEllipse(X0 + 34, ground - 40, 16, 6, kOrange);
    g->setFont(kFontSmall);
    const char* hint = m.imu ? (m.italian ? "scatta il polso per lanciare!" : "flick your wrist to throw!")
                             : (m.italian ? "tieni premuto e lascia" : "hold and release");
    txt::drawCentered(g, hint, cx_, 200, kWhite);
    if (v.charging) {
      g->fillRoundRect(cx_ - 110, 380, 220, 18, 9, kFaint);
      g->fillRoundRect(cx_ - 110, 380, (int)(220 * v.power), 18, 9, v.power > 0.85f ? kRed : kYellow);
    }
    return;
  }
  const uint32_t el = now - v.discMs;
  const float p = min(1.0f, el / (float)games::kFrisbeeFlightMs);
  const int lx = xOf(v.discDist);
  const float h = 60 + v.power * 110;
  const int dx = X0 + (int)((lx - X0) * p), dy = ground - 40 - (int)(sinf(p * kPi) * h) + (int)(p * 22);
  // Pepita runs to the landing point and jumps for a good one.
  const float rp = min(1.0f, el / (games::kFrisbeeFlightMs * 0.92f));
  const int rx = X0 + (int)((lx - X0) * rp);
  const bool caught = v.lastPoints >= 2;
  int jump = 0;
  if (caught && el > games::kFrisbeeFlightMs - 250 && el < games::kFrisbeeFlightMs + 500) {
    const float jp = (el - (games::kFrisbeeFlightMs - 250)) / 750.0f;
    jump = (int)(sinf(jp * kPi) * 40);
  }
  if (el < games::kFrisbeeFlightMs || !caught) {
    pa::drawRun(g, rx - 54, ground - 66 - jump, 3, rp < 1 ? (int)(now / 80) : 0);
  } else {
    pa::drawRun(g, rx - 54, ground - 66 - jump, 3, 2);
  }
  if (el < games::kFrisbeeFlightMs) {
    g->fillEllipse(dx, dy, 15, 5, kOrange);
    g->fillEllipse(dx, dy - 2, 9, 2, rgb(255, 210, 120));
  } else if (!caught) {
    g->fillEllipse(lx, ground + 6, 15, 4, kOrange);
  } else {
    g->fillEllipse(rx + 40, ground - 50 - jump, 13, 5, kOrange);   // in her mouth
  }
  if (v.lastPoints >= 0) {
    static const char* const kIt[] = {"Fuori!", "Vicino! +1", "Presa! +2", "Al volo! +3"};
    static const char* const kEn[] = {"Out!", "Close! +1", "Caught! +2", "Perfect! +3"};
    const int lp = max(0, min(3, v.lastPoints));
    g->setFont(kFontMed);
    txt::drawCentered(g, m.italian ? kIt[lp] : kEn[lp], cx_, 190, lp >= 2 ? kYellow : (lp ? kWhite : kRed));
    char d[16];
    snprintf(d, sizeof(d), "%.0f m", v.discDist);
    g->setFont(kFontSmall);
    txt::drawCentered(g, d, cx_, 216, kWhite);
  }
}

// ---- Says: "Pepita says..." ----------------------------------------------------------------------
void UiRenderer::drawGameSays(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  scoreTop(g, cx_, 64, v.score);
  for (int i = 0; i < games::kSaysErrors; ++i) {
    const int x = cx_ - 30 + i * 30;
    if (i < v.errors) pa::drawIcon(g, pa::Icon::Cross, x, 92, 18, kRed);
    else pa::drawHeart(g, x, 92, 16, kPink);
  }
  const int bx = cx_ - 170, by = 118, bw = 340, bh = 150;
  g->fillRoundRect(bx, by, bw, bh, 26, kBubble);
  g->fillTriangle(cx_ - 20, by + bh - 1, cx_ + 14, by + bh - 1, cx_ - 4, by + bh + 22, kBubble);
  pa::Eyes eyes = pa::Eyes::Open;
  pa::Mouth mouth = pa::Mouth::Smile;
  if (v.saysState == 0) {
    g->setFont(kFontMed);
    txt::drawCentered(g, it ? "Torna dritto..." : "Hold it level...", cx_, by + 84, kBubbleText);
  } else {
    if (v.says && v.saysState == 1) {
      g->setFont(kFontSmallBold);
      txt::drawCentered(g, it ? "Pepita dice:" : "Pepita says:", cx_, by + 30, kPurple);
    }
    drawSaysMove(g, v.cmd, cx_, by + 72, 56, v.says ? kPurple : rgb(120, 110, 150));
    g->setFont(kFontMed);
    txt::drawCentered(g, saysText(v.cmd, it), cx_, by + 130, kBubbleText);
    if (v.saysState == 1) {
      const int32_t left = (int32_t)(v.cmdUntilMs - now);
      const uint32_t win = max<uint32_t>(1500, 3000 - v.saysRound * 75);
      const float f = max(0.0f, min(1.0f, left / (float)win));
      g->fillRect(bx + 30, by + bh - 10, (int)((bw - 60) * f), 4, f < 0.3f ? kRed : kPurple);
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
      g->setFont(kFontSmallBold);   // feedback in place of "Pepita says:"
      txt::drawCentered(g, fb, cx_, by + 30, v.lastOk ? kGreen : kRed);
    }
  }
  pa::drawSitting(g, cx_ - 48, 300, 3, eyes, mouth, m.accessory, false,
                  pa::Pose{(int8_t)(v.saysState == 2 && v.lastOk ? roundf(sinf(now / 60.0f) * 2) : 0)});
}

// ---- Fireflies: night meadow ---------------------------------------------------------------------
void UiRenderer::drawGameFireflies(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  for (int y = 0; y < h_; y += 12) g->fillRect(0, y, w_, 12, rgb(6, 10 + y / 40, 30 + y / 12));
  for (int i = 0; i < 26; ++i) {   // fixed stars, twinkling
    const int x = (i * 151 + 37) % 400 + 33, y = (i * 97 + 11) % 260 + 40;
    const bool tw = ((now / 300) + i) % 7 == 0;
    g->drawPixel(x, y, tw ? kWhite : rgb(120, 120, 160));
  }
  for (int i = 0; i < 7; ++i) {    // hedge silhouette
    g->fillCircle(i * 80 + 10, 450, 60 + (i % 3) * 12, rgb(8, 28, 16));
  }
  for (const games::Fly& f : v.flies) {
    if (!f.active) {
      if (f.caughtMs && now - f.caughtMs < 450) {
        const int r = 8 + (int)((now - f.caughtMs) / 12);
        g->drawCircle((int)f.x, (int)f.y, r, f.gold ? kYellow : rgb(200, 255, 120));
      }
      continue;
    }
    const bool lit = f.gold || (now + f.phase) % 2600 < 1700;
    const int x = (int)f.x, y = (int)f.y;
    if (lit) {
      const float pulse = 0.7f + 0.3f * sinf((now + f.phase) / 120.0f);
      if (f.gold) {
        g->fillCircle(x, y, (int)(14 * pulse), rgb(120, 90, 10));
        g->fillCircle(x, y, 6, kYellow);
        g->fillCircle(x, y, 3, kWhite);
      } else {
        g->fillCircle(x, y, (int)(11 * pulse), rgb(40, 70, 20));
        g->fillCircle(x, y, 5, rgb(200, 255, 110));
        g->fillCircle(x, y, 2, kWhite);
      }
    } else {
      g->fillCircle(x, y, 2, rgb(50, 60, 40));
    }
  }
  // The net
  const int nx = (int)v.px, ny = (int)v.py;
  g->drawLine(nx + 24, ny + 24, nx + 70, ny + 70, rgb(170, 120, 70));
  g->drawLine(nx + 25, ny + 24, nx + 71, ny + 70, rgb(170, 120, 70));
  g->drawCircle(nx, ny, 34, kWhite);
  g->drawCircle(nx, ny, 33, kWhite);
  for (int k = -2; k <= 2; ++k) {
    const int o = k * 12, hl = (int)sqrtf(34.0f * 34 - o * o);
    g->drawFastHLine(nx - hl, ny + o, hl * 2, rgb(110, 110, 140));
    g->drawFastVLine(nx + o, ny - hl, hl * 2, rgb(110, 110, 140));
  }
  timerRing(g, cx_, cy_, games::kFliesMs, now - v.phaseStartMs, rgb(200, 255, 110));
  scoreTop(g, cx_, 70, v.score);
  (void)m;
}

// ---- Steady hand: spirit level -------------------------------------------------------------------
void UiRenderer::drawGameSteady(G* g, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  g->fillCircle(cx_, cy_, 200, rgb(28, 52, 34));
  g->drawCircle(cx_, cy_, 200, rgb(70, 110, 70));
  g->drawFastHLine(cx_ - 190, cy_, 380, rgb(50, 80, 55));
  g->drawFastVLine(cx_, cy_ - 190, 380, rgb(50, 80, 55));
  const float dx = v.px - cx_, dy = v.py - cy_;
  const float edge = (sqrtf(dx * dx + dy * dy) + 14) / max(1.0f, v.ringR);
  const bool out = v.outSinceMs != 0;
  const uint16_t rc = out ? ((now / 90) % 2 ? kRed : kOrange) : (edge > 0.8f ? kOrange : kGreen);
  const int R = (int)v.ringR;
  g->fillArc(cx_, cy_, R + 4, R - 1, 0, 360, rc);
  g->drawCircle(cx_, cy_, max(4, R / 2), rgb(60, 95, 64));
  const int bx = (int)v.px, by = (int)v.py;
  g->fillCircle(bx, by, 14, rgb(150, 220, 255));
  g->fillCircle(bx - 4, by - 5, 4, kWhite);
  g->drawCircle(bx, by, 14, rgb(90, 160, 210));
  char t[16];
  snprintf(t, sizeof(t), "%u s", (unsigned)((now - v.phaseStartMs) / 1000));
  g->setFont(kFontBig);
  txt::drawCentered(g, t, cx_, 80, kWhite);
  g->setFont(kFontSmall);
  txt::drawCentered(g, m.italian ? "mano ferma..." : "steady...", cx_, 408, kDim);
}
