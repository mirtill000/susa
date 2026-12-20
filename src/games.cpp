// -----------------------------------------------------------------------------
//  games.cpp
// -----------------------------------------------------------------------------
#include "games.h"

#include <Preferences.h>
#include <math.h>

#include "audio_sfx.h"
#include "motion.h"
#include "pet_state.h"
#include "progress.h"

namespace games {
namespace {

View gV;
int gW = 466, gH = 466;
uint32_t gLastMs = 0;
uint32_t gNextSpawnMs = 0;
constexpr uint32_t kIntroMs = 2200;
constexpr float kDogY = 330;        // catch line
constexpr float kCatchHalfW = 54;   // v3.5: bigger Pepita on the meadow
constexpr float kGravity = 1500;    // runner, px/s^2
constexpr float kJumpV = 620;
const uint16_t kSimonTones[4] = {392, 523, 659, 784};

uint16_t gBest[(int)Kind::Count] = {0};
bool gBestLoaded = false;

float frand() { return (float)esp_random() / (float)UINT32_MAX; }
constexpr float kPiF = 3.14159265f;

float angleDiff(float a, float b) {
  float d = fmodf(a - b + 540.0f, 360.0f) - 180.0f;
  return fabsf(d);
}

void loadBest() {
  if (gBestLoaded) return;
  gBestLoaded = true;
  Preferences p;
  if (!p.begin("games", true)) return;
  for (int k = (int)Kind::Orbit; k < (int)Kind::Count; ++k) {
    char key[6];
    snprintf(key, sizeof(key), "b%d", k);   // b3..b9 as before, then b10...
    gBest[k] = p.getUShort(key, 0);
  }
  p.end();
}

void saveBest(Kind k, uint16_t v) {
  gBest[(int)k] = v;
  Preferences p;
  if (!p.begin("games", false)) return;
  char key[6];
  snprintf(key, sizeof(key), "b%d", (int)k);
  p.putUShort(key, v);
  p.end();
}

int coinsFor(Kind k, int score) {
  int c = 0;
  switch (k) {
    case Kind::Catch: c = score / 2; break;
    case Kind::Reflex: c = score == 0 ? 0 : score < 250 ? 6 : score < 350 ? 4 : score < 500 ? 2 : 1; break;
    case Kind::Orbit: c = score / 2 + (score == kOrbitThrows ? 3 : 0); break;
    case Kind::Simon: c = max(0, score - 2); break;
    case Kind::Dig: c = score / 3; break;
    case Kind::Runner: c = score / 4; break;
    case Kind::Rhythm: c = score / 5; break;
    case Kind::Maze: c = score / 6; break;
    case Kind::Balance: c = score / 2; break;
    case Kind::Sled: c = score / 4; break;
    case Kind::Frisbee: c = score * 2 / 3; break;
    case Kind::Says: c = score / 2; break;
    case Kind::Fireflies: c = score / 2; break;
    case Kind::Steady: c = score / 5; break;
    default: break;
  }
  return constrain(c, 0, 12);
}

// ---- Catch ---------------------------------------------------------------------------
void spawn(uint32_t now) {
  for (Ball& b : gV.balls) {
    if (b.active) continue;
    b.x = gW / 2 + (frand() * 2 - 1) * 140;
    b.y = 80;
    const float t = (now - gV.phaseStartMs) / (float)kCatchMs;  // speeds up
    b.vy = 130 + 160 * t + frand() * 50;
    b.active = true;
    break;
  }
  const float t = (now - gV.phaseStartMs) / (float)kCatchMs;
  gNextSpawnMs = now + (uint32_t)(900 - 450 * t + frand() * 300);
}

// ---- Reflex --------------------------------------------------------------------------
void nextReflexRound(uint32_t now) {
  gV.ballShown = false;
  gV.falseStart = false;
  gV.showAtMs = now + 1200 + (uint32_t)(frand() * 2500);
}

// ---- Simon ---------------------------------------------------------------------------
void simonPlayback(uint32_t now) {
  gV.showing = true;
  gV.seqPos = 0;
  gV.lit = -1;
  gV.nextStepMs = now + 700;
}

void simonGrow(uint32_t now) {
  if (gV.seqLen < kSimonMax) gV.seq[gV.seqLen++] = (uint8_t)(esp_random() % 4);
  simonPlayback(now);
}

// ---- Dig -----------------------------------------------------------------------------
void digNewRound() {
  memset(gV.dug, -1, sizeof(gV.dug));
  gV.boneX = esp_random() % kDigN;
  gV.boneY = esp_random() % kDigN;
  gV.digsLeft = kDigTries;
  gV.digFound = false;
  gV.digNextMs = 0;
}

// ---- Runner --------------------------------------------------------------------------
void runnerSpawn(Obstacle& o, float minX) {
  o.active = true;
  o.scored = false;
  const float r = frand();
  o.type = r < 0.45f ? 0 : (r < 0.8f ? 1 : 2);
  o.x = minX + 170 + frand() * 160;
}

// ---- Rhythm --------------------------------------------------------------------------
void rhythmSpawn(uint32_t now) {
  for (Note& n : gV.notes) {
    if (n.state == 0 && n.hitAtMs) continue;   // still flying
    if (n.state != 0 && now - n.resolvedMs < 350) continue;  // still showing feedback
    n.angle = (float)((esp_random() % 8) * 45);
    n.hitAtMs = now + 1400;                    // travel time centre -> ring
    n.state = 0;
    gV.notesSpawned++;
    return;
  }
}

void finish(uint32_t now) {
  gV.phase = Phase::Result;
  gV.phaseStartMs = now;
  const PetState s = gPet.snapshot();
  uint32_t xp = 5;
  bool great = false;
  switch (gV.kind) {
    case Kind::Catch:
      gV.score = gV.caught;
      gV.record = gV.caught > s.best_catch;
      if (gV.record) gPet.modify([](PetState& st) { st.best_catch = gV.caught; });
      xp = 4 + gV.caught;
      great = gV.caught >= 8;
      break;
    case Kind::Reflex:
      gV.score = gV.bestMs;
      gV.record = gV.bestMs && (s.best_reflex_ms == 0 || gV.bestMs < s.best_reflex_ms);
      if (gV.record) gPet.modify([](PetState& st) { st.best_reflex_ms = gV.bestMs; });
      xp = gV.bestMs && gV.bestMs < 350 ? 10 : 5;
      great = gV.bestMs < 300;
      break;
    case Kind::Orbit:
      gV.score = gV.hits;
      xp = 4 + gV.hits;
      great = gV.hits >= 7;
      break;
    case Kind::Simon:
      gV.score = max(0, gV.seqLen - 1);   // sequences completed
      xp = 4 + gV.score;
      great = gV.score >= 7;
      break;
    case Kind::Dig:
      xp = 4 + gV.score / 2;
      great = gV.score >= 12;
      break;
    case Kind::Runner:
      gV.score = gV.passed + gV.bones * 3;
      xp = 4 + gV.score / 3;
      great = gV.score >= 30;
      break;
    case Kind::Rhythm:
      gV.score = gV.perfect * 3 + gV.good + gV.bestCombo;
      xp = 4 + gV.score / 6;
      great = gV.miss <= 3;
      break;
    case Kind::Maze:      // score set by updateMaze: 10 per bone + seconds left
      xp = 4 + gV.score / 6;
      great = gV.mazeLevel >= kMazeLevels;
      break;
    case Kind::Balance:
      gV.score = gV.stack;
      xp = 4 + gV.stack / 2;
      great = gV.stack >= 12;
      break;
    case Kind::Sled:
      xp = 4 + gV.score / 4;
      great = gV.score >= 30;
      break;
    case Kind::Frisbee:
      xp = 4 + gV.score;
      great = gV.score >= 10;
      break;
    case Kind::Says:
      xp = 4 + gV.score / 2;
      great = gV.score >= 12;
      break;
    case Kind::Fireflies:
      xp = 4 + gV.score / 3;
      great = gV.score >= 20;
      break;
    case Kind::Steady:    // seconds, set by updateSteady
      xp = 4 + gV.score / 5;
      great = gV.score >= 40;
      break;
    default:
      break;
  }
  if (gV.kind >= Kind::Orbit) {
    loadBest();
    gV.record = gV.score > gBest[(int)gV.kind];
    if (gV.record) saveBest(gV.kind, gV.score);
  }
  gV.coins = coinsFor(gV.kind, gV.score);
  gV.xp = (int)xp;
  gV.great = great;
  gPet.addXp(xp);
  if (gV.coins) progress::addCoins(gV.coins);
  progress::trackScore(tag(gV.kind), gV.score);
  gPet.modify([](PetState& st) {
    st.happiness = min(100, st.happiness + 10);
    st.energy = st.energy > 6 ? st.energy - 6 : 0;
    st.last_interaction_ms = millis();
  });
  sfx::play(gV.record || great ? sfx::Id::GameWin : sfx::Id::Reply);
}

void feedback(uint32_t now, bool good) {
  gV.flashMs = now;
  gV.flashGood = good;
  sfx::play(good ? sfx::Id::GameHit : sfx::Id::GameMiss);
}

// ---- Per-game update -----------------------------------------------------------------
bool updateCatch(uint32_t now, float dt, const Input& in) {
  if (in.touching) {
    const float target = constrain((float)in.x, gW / 2 - 150.0f, gW / 2 + 150.0f);
    gV.dogX += (target - gV.dogX) * min(1.0f, dt * 14);
  }
  if ((int32_t)(now - gNextSpawnMs) >= 0) spawn(now);
  for (Ball& b : gV.balls) {
    if (!b.active) continue;
    const float prevY = b.y;
    b.y += b.vy * dt;
    if (prevY < kDogY && b.y >= kDogY && fabsf(b.x - gV.dogX) < kCatchHalfW) {
      b.active = false;
      gV.caught++;
      gV.lastHitMs = now;
      sfx::play(sfx::Id::GameHit);
    } else if (b.y > kDogY + 60) {
      b.active = false;
      gV.missed++;
      sfx::play(sfx::Id::GameMiss);
    }
  }
  return now - gV.phaseStartMs >= kCatchMs;
}

bool updateReflex(uint32_t now, const Input& in) {
  const bool hit = in.tapped || in.button;
  if (!gV.ballShown) {
    if (hit) {  // too early
      gV.falseStart = true;
      sfx::play(sfx::Id::GameMiss);
      gV.showAtMs = now + 1500 + (uint32_t)(frand() * 2000);
    } else if ((int32_t)(now - gV.showAtMs) >= 0) {
      gV.ballShown = true;
      gV.falseStart = false;
    }
    return false;
  }
  if (hit) {
    gV.lastMs = now - gV.showAtMs;
    if (gV.bestMs == 0 || gV.lastMs < gV.bestMs) gV.bestMs = gV.lastMs;
    sfx::play(sfx::Id::GameHit);
    if (++gV.round >= kReflexRounds) return true;
    nextReflexRound(now);
  } else if (now - gV.showAtMs > 3000) {  // fell asleep: count as 999 ms
    gV.lastMs = 999;
    if (gV.bestMs == 0) gV.bestMs = 999;
    if (++gV.round >= kReflexRounds) return true;
    nextReflexRound(now);
  }
  return false;
}

bool updateOrbit(uint32_t now, float dt, const Input& in) {
  if (gV.thrownMs && now - gV.thrownMs < 650) return false;  // ball in flight
  if (gV.thrownMs) {
    gV.thrownMs = 0;
    if (gV.throws >= kOrbitThrows) return true;
  }
  gV.aim = fmodf(gV.aim + gV.aimSpeed * dt + 360.0f, 360.0f);
  if (in.tapped || in.button) {
    gV.throws++;
    gV.thrownAngle = gV.aim;
    gV.thrownMs = now;
    const bool hit = angleDiff(gV.aim, gV.target) <= gV.targetSize / 2;
    if (hit) gV.hits++;
    feedback(now, hit);
    // Next: new target away from the current aim, faster, a bit smaller.
    gV.target = fmodf(gV.aim + 90 + frand() * 180, 360.0f);
    gV.aimSpeed = (120 + gV.throws * 22) * (esp_random() & 1 ? 1 : -1);
    gV.targetSize = max(20.0f, 34.0f - gV.throws * 1.4f);
  }
  return false;
}

int simonPawAt(int x, int y) {
  const int dx = x - gW / 2, dy = y - gH / 2;
  if (dx * dx + dy * dy < 40 * 40) return -1;  // dead centre
  // v3.5: 2 x 2 layout. 0 top-left, 1 top-right, 2 bottom-left, 3 bottom-right
  return (dy > 0 ? 2 : 0) + (dx > 0 ? 1 : 0);
}

bool updateSimon(uint32_t now, const Input& in) {
  if (gV.lit >= 0 && (int32_t)(now - gV.litUntilMs) >= 0) gV.lit = -1;
  if (gV.showing) {
    if ((int32_t)(now - gV.nextStepMs) < 0) return false;
    if (gV.seqPos >= gV.seqLen) {
      gV.showing = false;
      gV.seqPos = 0;
      return false;
    }
    const uint32_t step = max<uint32_t>(260, 560 - gV.seqLen * 18);
    gV.lit = gV.seq[gV.seqPos++];
    gV.litUntilMs = now + step * 7 / 10;
    gV.nextStepMs = now + step;
    sfx::tone(kSimonTones[gV.lit], step * 6 / 10);
    return false;
  }
  if (!in.tapped) return false;
  const int p = simonPawAt(in.x, in.y);
  if (p < 0) return false;
  gV.lit = p;
  gV.litUntilMs = now + 220;
  if (p != gV.seq[gV.seqPos]) {
    sfx::play(sfx::Id::GameMiss);
    gV.flashMs = now;
    gV.flashGood = false;
    return true;
  }
  sfx::tone(kSimonTones[p], 180);
  if (++gV.seqPos >= gV.seqLen) {
    gV.flashMs = now;
    gV.flashGood = true;
    if (gV.seqLen >= kSimonMax) {
      gV.seqLen++;  // perfect run
      return true;
    }
    simonGrow(now + 500);
  }
  return false;
}

bool updateDig(uint32_t now, const Input& in) {
  if (gV.digNextMs) {
    if ((int32_t)(now - gV.digNextMs) < 0) return false;
    if (++gV.digRound >= kDigRounds) return true;
    digNewRound();
    return false;
  }
  if (!in.tapped) return false;
  const int x0 = gW / 2 - kDigN * kDigCell / 2, y0 = gH / 2 - kDigN * kDigCell / 2 + 10;
  const int cx = (in.x - x0) / kDigCell, cy = (in.y - y0) / kDigCell;
  if (in.x < x0 || in.y < y0 || cx >= kDigN || cy >= kDigN || gV.dug[cy][cx] >= 0) return false;
  const int d = abs(cx - gV.boneX) + abs(cy - gV.boneY);
  gV.dug[cy][cx] = (int8_t)d;
  gV.digsLeft--;
  if (d == 0) {
    gV.digFound = true;
    gV.score += gV.digsLeft + 1;  // 6 points if found at the first dig
    feedback(now, true);
    gV.digNextMs = now + 1300;
  } else if (gV.digsLeft <= 0) {
    gV.dug[gV.boneY][gV.boneX] = 0;  // show where it was
    feedback(now, false);
    gV.digNextMs = now + 1600;
  } else {
    sfx::play(sfx::Id::Click);
  }
  return false;
}

bool updateRunner(uint32_t now, float dt, const Input& in) {
  if (gV.crashed) return now - gV.flashMs > 900;
  const float t = (now - gV.phaseStartMs) / (float)kRunnerMs;
  gV.speed = 170 + 190 * t;
  gV.scroll += gV.speed * dt;
  if ((in.tapped || in.button) && gV.runnerY <= 0.5f) {
    gV.runnerVy = kJumpV;
    sfx::play(sfx::Id::Click);
  }
  gV.runnerVy -= kGravity * dt;
  gV.runnerY = max(0.0f, gV.runnerY + gV.runnerVy * dt);
  if (gV.runnerY <= 0) gV.runnerVy = 0;

  float farthest = gW;
  for (const Obstacle& o : gV.obs) if (o.active) farthest = max(farthest, o.x);
  for (Obstacle& o : gV.obs) {
    if (!o.active) {
      runnerSpawn(o, farthest);
      farthest = o.x;
      continue;
    }
    o.x -= gV.speed * dt;
    const float dx = fabsf(o.x - kRunnerDogX);
    if (o.type == 2) {  // bone in the air: needs a jump
      if (!o.scored && dx < 26 && gV.runnerY > 40) {
        o.scored = true;
        gV.bones++;
        sfx::play(sfx::Id::Coin);
      }
    } else if (!o.scored && dx < (o.type == 0 ? 22 : 18)) {
      const float need = o.type == 0 ? 10 : 34;  // puddle low, fence higher
      if (gV.runnerY < need) {
        gV.crashed = true;
        feedback(now, false);
        return false;
      }
    }
    if (!o.scored && o.type != 2 && o.x < kRunnerDogX - 30) {
      o.scored = true;
      gV.passed++;
    }
    if (o.x < 40) o.active = false;
  }
  return now - gV.phaseStartMs >= kRunnerMs;
}

bool updateRhythm(uint32_t now, const Input& in) {
  if (gV.notesSpawned < kRhythmNotes && (int32_t)(now - gV.nextNoteMs) >= 0) {
    rhythmSpawn(now);
    const float t = gV.notesSpawned / (float)kRhythmNotes;
    gV.beatMs = (uint32_t)(640 - 240 * t);
    gV.nextNoteMs = now + gV.beatMs * ((esp_random() % 4) == 0 ? 2 : 1);
    sfx::tone(1047, 25);
  }
  // Misses: notes that passed the ring unhit.
  for (Note& n : gV.notes) {
    if (n.hitAtMs && n.state == 0 && (int32_t)(now - n.hitAtMs) > 220) {
      n.state = 3;
      n.resolvedMs = now;
      gV.miss++;
      gV.combo = 0;
    }
  }
  if (in.tapped || in.button) {
    // The flying note closest to the ring.
    Note* best = nullptr;
    int32_t bestErr = 1000;
    for (Note& n : gV.notes) {
      if (!n.hitAtMs || n.state != 0) continue;
      const int32_t err = abs((int32_t)(now - n.hitAtMs));
      if (err < bestErr) {
        bestErr = err;
        best = &n;
      }
    }
    if (best && bestErr <= 200) {
      best->state = bestErr <= 80 ? 1 : 2;
      best->resolvedMs = now;
      if (best->state == 1) gV.perfect++;
      else gV.good++;
      gV.bestCombo = max(gV.bestCombo, ++gV.combo);
      gV.flashMs = now;
      gV.flashGood = true;
      sfx::tone(best->state == 1 ? 1568 : 1319, 70);
    } else {
      gV.combo = 0;
      gV.flashMs = now;
      gV.flashGood = false;
    }
  }
  if (gV.notesSpawned >= kRhythmNotes) {
    bool flying = false;
    for (const Note& n : gV.notes) flying |= n.hitAtMs && n.state == 0;
    if (!flying) return true;
  }
  return false;
}


// ==== Motion games ======================================================================
float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Tilt from the IMU, or from the finger without one (offset from the centre).
float gTouchTx = 0, gTouchTy = 0;
void tiltOf(const Input& in, float& tx, float& ty) {
  if (in.imu) {
    tx = in.tx;
    ty = in.ty;
    return;
  }
  if (in.touching) {
    gTouchTx = clampf((in.x - gW / 2) / 200.0f, -1, 1);
    gTouchTy = clampf((in.y - gH / 2) / 200.0f, -1, 1);
  } else {
    gTouchTx *= 0.8f;
    gTouchTy *= 0.8f;
  }
  tx = gTouchTx;
  ty = gTouchTy;
}

// ---- Maze ------------------------------------------------------------------------------
constexpr uint8_t kN = 1, kE = 2, kS = 4, kWw = 8;

void mazeBuild(int level) {
  static const int kSize[kMazeLevels] = {5, 6, 7};
  const int n = kSize[min(level, kMazeLevels - 1)];
  gV.mazeN = n;
  gV.mazeCell = (n == 5) ? 56 : (n == 6 ? 46 : 40);
  gV.mazeX0 = gW / 2 - n * gV.mazeCell / 2;
  gV.mazeY0 = gH / 2 - n * gV.mazeCell / 2 + 8;
  for (int r = 0; r < kMazeMax; ++r)
    for (int c = 0; c < kMazeMax; ++c) gV.maze[r][c] = kN | kE | kS | kWw;
  // Iterative depth-first carving from the top-left cell.
  bool seen[kMazeMax][kMazeMax] = {};
  int8_t stack[kMazeMax * kMazeMax][2];
  int sp = 0;
  stack[sp][0] = 0; stack[sp][1] = 0; sp++;
  seen[0][0] = true;
  static const int dr[4] = {-1, 0, 1, 0}, dc[4] = {0, 1, 0, -1};
  static const uint8_t wall[4] = {kN, kE, kS, kWw}, opp[4] = {kS, kWw, kN, kE};
  while (sp) {
    const int r = stack[sp - 1][0], c = stack[sp - 1][1];
    int opts[4], no = 0;
    for (int d = 0; d < 4; ++d) {
      const int nr = r + dr[d], nc = c + dc[d];
      if (nr >= 0 && nr < n && nc >= 0 && nc < n && !seen[nr][nc]) opts[no++] = d;
    }
    if (!no) { sp--; continue; }
    const int d = opts[esp_random() % no];
    const int nr = r + dr[d], nc = c + dc[d];
    gV.maze[r][c] &= ~wall[d];
    gV.maze[nr][nc] &= ~opp[d];
    seen[nr][nc] = true;
    stack[sp][0] = nr; stack[sp][1] = nc; sp++;
  }
  // Goal = the cell farthest from the start (breadth-first distances).
  int8_t dist[kMazeMax][kMazeMax];
  int8_t par[kMazeMax][kMazeMax];
  memset(dist, -1, sizeof(dist));
  int8_t q[kMazeMax * kMazeMax][2];
  int qh = 0, qt = 0;
  q[qt][0] = 0; q[qt][1] = 0; qt++;
  dist[0][0] = 0;
  par[0][0] = -1;
  int far = 0, fr = 0, fc = 0;
  while (qh < qt) {
    const int r = q[qh][0], c = q[qh][1];
    qh++;
    if (dist[r][c] > far) { far = dist[r][c]; fr = r; fc = c; }
    for (int d = 0; d < 4; ++d) {
      if (gV.maze[r][c] & wall[d]) continue;
      const int nr = r + dr[d], nc = c + dc[d];
      if (dist[nr][nc] >= 0) continue;
      dist[nr][nc] = dist[r][c] + 1;
      par[nr][nc] = (int8_t)(r * kMazeMax + c);
      q[qt][0] = nr; q[qt][1] = nc; qt++;
    }
  }
  gV.goalR = fr;
  gV.goalC = fc;
  // Holes (levels 2-3) on dead ends off the solution path.
  bool onPath[kMazeMax][kMazeMax] = {};
  for (int r = fr, c = fc;;) {
    onPath[r][c] = true;
    if (par[r][c] < 0) break;
    const int p = par[r][c];
    r = p / kMazeMax;
    c = p % kMazeMax;
  }
  gV.holeCount = 0;
  const int want = level == 0 ? 0 : (level == 1 ? 2 : 4);
  for (int tries = 0; tries < 60 && gV.holeCount < want; ++tries) {
    const int r = esp_random() % n, c = esp_random() % n;
    if (onPath[r][c] || (r + c) < 2) continue;
    bool dup = false;
    for (int i = 0; i < gV.holeCount; ++i) dup |= gV.holes[i][0] == r && gV.holes[i][1] == c;
    if (dup) continue;
    gV.holes[gV.holeCount][0] = (int8_t)r;
    gV.holes[gV.holeCount][1] = (int8_t)c;
    gV.holeCount++;
  }
  gV.px = gV.mazeX0 + gV.mazeCell * 0.5f;
  gV.py = gV.mazeY0 + gV.mazeCell * 0.5f;
  gV.vx = gV.vy = 0;
}

// Moves the ball along one axis, stopping at the walls of the cells it overlaps.
void mazeMoveAxis(bool xAxis, float d) {
  const float C = gV.mazeCell, r = C * 0.22f, wt = 2.5f;
  const int n = gV.mazeN;
  float& p = xAxis ? gV.px : gV.py;
  float& v = xAxis ? gV.vx : gV.vy;
  const float other = xAxis ? gV.py : gV.px;
  const float o0 = xAxis ? gV.mazeY0 : gV.mazeX0;
  const float p0 = xAxis ? gV.mazeX0 : gV.mazeY0;
  float np = p + d;
  const int cell = constrain((int)floorf((p - p0) / C), 0, n - 1);
  const int oLo = constrain((int)floorf((other - r + 1 - o0) / C), 0, n - 1);
  const int oHi = constrain((int)floorf((other + r - 1 - o0) / C), 0, n - 1);
  for (int o = oLo; o <= oHi; ++o) {
    const int row = xAxis ? o : cell, col = xAxis ? cell : o;
    const uint8_t w = gV.maze[row][col];
    if (d > 0 && (w & (xAxis ? kE : kS))) {
      const float b = p0 + (cell + 1) * C - wt - r;
      if (np > b) { np = b; v = -v * 0.25f; }
    } else if (d < 0 && (w & (xAxis ? kWw : kN))) {
      const float b = p0 + cell * C + wt + r;
      if (np < b) { np = b; v = -v * 0.25f; }
    }
  }
  p = np;
}

bool updateMaze(uint32_t now, float dt, const Input& in) {
  const uint32_t el = now - gV.phaseStartMs;
  gV.score = gV.mazeLevel * 10;
  if (el >= kMazeMs) return true;
  if (gV.levelDoneMs) {
    if (now - gV.levelDoneMs < 1100) return false;
    gV.levelDoneMs = 0;
    if (gV.mazeLevel >= kMazeLevels) {   // all three: the seconds left are a bonus
      gV.score += (int)((kMazeMs - (gV.lastMs - gV.phaseStartMs)) / 1000);
      return true;
    }
    mazeBuild(gV.mazeLevel);
    return false;
  }
  if (gV.fellMs) {
    if (now - gV.fellMs < 700) return false;
    gV.fellMs = 0;
    gV.px = gV.mazeX0 + gV.mazeCell * 0.5f;
    gV.py = gV.mazeY0 + gV.mazeCell * 0.5f;
    gV.vx = gV.vy = 0;
  }
  float tx, ty;
  tiltOf(in, tx, ty);
  const float acc = 1150;
  for (int sub = 0; sub < 2; ++sub) {
    const float h = dt / 2;
    gV.vx += tx * acc * h;
    gV.vy += ty * acc * h;
    const float damp = max(0.0f, 1.0f - 1.6f * h);
    gV.vx *= damp;
    gV.vy *= damp;
    const float sp = sqrtf(gV.vx * gV.vx + gV.vy * gV.vy);
    if (sp > 380) { gV.vx *= 380 / sp; gV.vy *= 380 / sp; }
    mazeMoveAxis(true, gV.vx * h);
    mazeMoveAxis(false, gV.vy * h);
  }
  const float C = gV.mazeCell;
  for (int i = 0; i < gV.holeCount; ++i) {
    const float hx = gV.mazeX0 + (gV.holes[i][1] + 0.5f) * C, hy = gV.mazeY0 + (gV.holes[i][0] + 0.5f) * C;
    if ((gV.px - hx) * (gV.px - hx) + (gV.py - hy) * (gV.py - hy) < C * C * 0.06f) {
      gV.fellMs = now;
      gV.px = hx;
      gV.py = hy;
      feedback(now, false);
      return false;
    }
  }
  const float gx = gV.mazeX0 + (gV.goalC + 0.5f) * C, gy = gV.mazeY0 + (gV.goalR + 0.5f) * C;
  if ((gV.px - gx) * (gV.px - gx) + (gV.py - gy) * (gV.py - gy) < C * C * 0.1f) {
    gV.mazeLevel++;
    gV.levelDoneMs = now;
    gV.lastMs = now;     // time of the last bone
    feedback(now, true);
  }
  return false;
}

// ---- Balance ---------------------------------------------------------------------------
bool updateBalance(uint32_t now, float dt, const Input& in) {
  if (gV.droppedMs) return now - gV.droppedMs > 1400;
  float tx, ty;
  tiltOf(in, tx, ty);
  (void)ty;
  if ((int32_t)(now - gV.nextTreatMs) >= 0) {
    gV.stack++;
    gV.nextTreatMs = now + 2600;
    sfx::play(sfx::Id::Coin);
    gV.angVel += (frand() - 0.5f) * 0.25f;    // the new treat wobbles the tower
    if (gV.stack >= kBalanceMax) return true;
  }
  if ((int32_t)(now - gV.windUntilMs) >= 0) {
    gV.wind = gV.wind != 0 ? 0 : (frand() - 0.5f) * (0.6f + gV.stack * 0.06f);
    gV.windUntilMs = now + (gV.wind != 0 ? 600 : 1800 + (uint32_t)(frand() * 2500));
  }
  // Inverted pendulum: gravity tips it over, moving the base (tilt) catches it.
  const float A = 2.2f + gV.stack * 0.16f;
  gV.px += (gW / 2 + tx * 90 - gV.px) * min(1.0f, dt * 6);
  const float acc = A * sinf(gV.angle) - 7.5f * tx + gV.wind;
  gV.angVel += acc * dt;
  gV.angVel *= max(0.0f, 1.0f - 0.6f * dt);
  gV.angle += gV.angVel * dt;
  if (fabsf(gV.angle) > 0.62f) {
    gV.droppedMs = now;
    feedback(now, false);
  }
  return false;
}

// ---- Sled ------------------------------------------------------------------------------
void sledSpawn(Thing& t, float y) {
  t.active = true;
  const float r = frand();
  t.type = r < 0.36f ? 0 : (r < 0.86f ? 1 : (r < 0.93f ? 2 : 3));
  t.x = gW / 2 + (frand() * 2 - 1) * 160;
  t.y = y;
}

// Seen from above: Pepita rides down towards you, the slope scrolls up.
bool updateSled(uint32_t now, float dt, const Input& in) {
  if (now - gV.phaseStartMs >= kSledMs || gV.lives <= 0) return true;
  float tx, ty;
  tiltOf(in, tx, ty);
  (void)ty;
  const float t = (now - gV.phaseStartMs) / (float)kSledMs;
  const float speed = 190 + 170 * t;
  const bool stunned = (int32_t)(now - gV.stunUntilMs) < 0;
  const float want = stunned ? 0 : tx * 420;
  gV.vx += (want - gV.vx) * min(1.0f, dt * 7);
  gV.px = clampf(gV.px + gV.vx * dt, gW / 2 - 175.0f, gW / 2 + 175.0f);
  gV.sledScroll += speed * dt;
  float bottom = 0;
  for (const Thing& th : gV.things) if (th.active) bottom = max(bottom, th.y);
  for (Thing& th : gV.things) {
    if (!th.active) {
      sledSpawn(th, max(bottom, (float)gH) + 70 + frand() * 70);
      bottom = th.y;
      continue;
    }
    th.y -= speed * dt;
    const float dx = fabsf(th.x - gV.px), dy = fabsf(th.y - kSledY);
    const float rr = (th.type == 0 || th.type == 3) ? 30 : 28;
    if (dx < rr && dy < 26) {
      th.active = false;
      if (th.type == 0 || th.type == 3) {
        if (!stunned) {
          gV.lives--;
          gV.stunUntilMs = now + 900;
          feedback(now, false);
        }
      } else {
        gV.score += th.type == 2 ? 5 : 1;
        sfx::play(th.type == 2 ? sfx::Id::GameWin : sfx::Id::Coin);
        gV.flashMs = now;
        gV.flashGood = true;
        gV.lastHitMs = now;
        gV.lastMs = th.type == 2 ? 5 : 1;   // "+n" popup
      }
    } else if (th.y < -50) {
      th.active = false;
    }
  }
  return false;
}

// ---- Frisbee ---------------------------------------------------------------------------
void frisbeeZone() {
  const float w = max(5.0f, 10.0f - gV.discs * 1.0f);
  const float c = 15 + frand() * 28;
  gV.zoneMin = c - w / 2;
  gV.zoneMax = c + w / 2;
  gV.windM = (frand() - 0.5f) * 6;    // metres added to the throw
}

void frisbeeThrow(uint32_t now, float strength) {
  gV.power = clampf(strength, 0.02f, 1);
  gV.discDist = clampf(gV.power * 48 + gV.windM, 2, kFrisbeeMaxM - 1);
  gV.discMs = now;
  gV.charging = false;
  sfx::play(sfx::Id::Play);
}

bool updateFrisbee(uint32_t now, const Input& in) {
  if (gV.discMs) {
    if (now - gV.discMs < kFrisbeeFlightMs) return false;
    if (gV.lastPoints < 0) {   // landed: score it
      const float c = (gV.zoneMin + gV.zoneMax) / 2, half = (gV.zoneMax - gV.zoneMin) / 2;
      const float off = fabsf(gV.discDist - c);
      gV.lastPoints = off <= half * 0.35f ? 3 : (off <= half ? 2 : (off <= half + 4 ? 1 : 0));
      gV.score += gV.lastPoints;
      feedback(now, gV.lastPoints >= 2);
    }
    if (now - gV.discMs < kFrisbeeFlightMs + 1300) return false;
    gV.discMs = 0;
    gV.lastPoints = -1;
    if (++gV.discs >= kFrisbeeThrows) return true;
    frisbeeZone();
    return false;
  }
  // Aim: flick the wrist, or hold the finger and let go when the bar is right
  // (buttons: first click starts the bar, the second one throws).
  if (in.imu && (in.gestures & motion::kFlick)) {
    frisbeeThrow(now, in.flick);
    return false;
  }
  if (gV.charging) {
    const float ph = fmodf((now - gV.holdSinceMs) / 1400.0f, 2.0f);
    gV.power = ph < 1 ? ph : 2 - ph;    // ping-pong power bar
  }
  if (in.button) {
    if (!gV.charging) {
      gV.charging = true;
      gV.btnCharge = true;
      gV.holdSinceMs = now;
    } else {
      frisbeeThrow(now, gV.power);
    }
  } else if (in.touching && !gV.charging) {
    gV.charging = true;
    gV.btnCharge = false;
    gV.holdSinceMs = now;
  } else if (!in.touching && gV.charging && !gV.btnCharge) {
    frisbeeThrow(now, gV.power);
  }
  return false;
}

// ---- Says ("Pepita says") ----------------------------------------------------------------
Move detectMove(uint32_t now, const Input& in) {
  if (in.gestures & motion::kShake) return Move::Shake;
  if (in.gestures & motion::kTwist) return Move::Twist;
  // Tilts count once held for a moment (a twist or a shake passes through them).
  Move m = Move::None;
  if (in.tx < -0.42f) m = Move::Left;
  else if (in.tx > 0.42f) m = Move::Right;
  else if (in.ty < -0.42f) m = Move::Forward;
  if (m != gV.heldMove) {
    gV.heldMove = m;
    gV.holdSinceMs = now;
    return Move::None;
  }
  if (m != Move::None && now - gV.holdSinceMs > 260 && in.motionLevel < 0.55f) return m;
  return Move::None;
}

void saysNext(uint32_t now) {
  gV.saysRound++;
  gV.cmd = (Move)(esp_random() % (int)Move::Count);
  gV.says = gV.saysRound <= 2 || frand() > 0.25f;
  const uint32_t win = max<uint32_t>(1500, 3000 - gV.saysRound * 75);
  gV.cmdUntilMs = now + win;
  gV.saysState = 1;
  gV.done = Move::None;
  gV.heldMove = Move::None;
  sfx::tone(gV.says ? 880 : 440, 90);
}

bool updateSays(uint32_t now, const Input& in) {
  const bool neutral = fabsf(in.tx) < 0.25f && fabsf(in.ty) < 0.25f && in.motionLevel < 0.35f;
  if (gV.saysState == 2) {           // feedback on screen
    if (now - gV.flashMs < 900) return false;
    if (gV.errors >= kSaysErrors || gV.saysRound >= kSaysRounds) return true;
    gV.saysState = 0;
    gV.holdSinceMs = now;
    gV.cmdUntilMs = now;              // waiting-to-level since
    return false;
  }
  if (gV.saysState == 0) {           // wait until the watch is level again
    if (!neutral) gV.holdSinceMs = now;
    if (now - gV.holdSinceMs > 450) {
      saysNext(now);
    } else if (now - gV.cmdUntilMs > 6000) {   // never levelled: counts as a mistake
      gV.errors++;
      gV.lastOk = false;
      gV.done = Move::None;
      gV.saysState = 2;
      feedback(now, false);
    }
    return false;
  }
  const Move m = detectMove(now, in);
  bool resolved = false, ok = false;
  if (m != Move::None) {
    gV.done = m;
    resolved = true;
    ok = gV.says && m == gV.cmd;
  } else if ((int32_t)(now - gV.cmdUntilMs) >= 0) {
    resolved = true;
    ok = !gV.says;                   // standing still was right when she did not say it
  }
  if (!resolved) return false;
  gV.lastOk = ok;
  if (ok) gV.score++;
  else gV.errors++;
  gV.saysState = 2;
  feedback(now, ok);
  return false;
}

// ---- Fireflies ---------------------------------------------------------------------------
void flySpawn(Fly& f, bool gold) {
  const float a = frand() * 2 * kPiF, r = 40 + frand() * 140;
  f.x = gW / 2 + cosf(a) * r;
  f.y = gH / 2 + sinf(a) * r;
  f.vx = (frand() - 0.5f) * 60;
  f.vy = (frand() - 0.5f) * 60;
  f.phase = (uint16_t)(esp_random() % 2600);
  f.gold = gold;
  f.active = true;
  f.caughtMs = 0;
  f.hold = 0;
}

bool updateFireflies(uint32_t now, float dt, const Input& in) {
  if (now - gV.phaseStartMs >= kFliesMs) return true;
  float tx, ty;
  tiltOf(in, tx, ty);
  // The net follows the tilt (absolute: level = centre), at a hand's speed.
  float wx = gW / 2 + tx * 250, wy = gH / 2 + ty * 250;
  const float dx0 = wx - gW / 2, dy0 = wy - gH / 2, d0 = sqrtf(dx0 * dx0 + dy0 * dy0);
  if (d0 > 195) { wx = gW / 2 + dx0 * 195 / d0; wy = gH / 2 + dy0 * 195 / d0; }
  float mx = (wx - gV.px) * min(1.0f, dt * 9), my = (wy - gV.py) * min(1.0f, dt * 9);
  const float mv = sqrtf(mx * mx + my * my), cap = 380 * dt;
  if (mv > cap) { mx *= cap / mv; my *= cap / mv; }
  gV.px += mx;
  gV.py += my;
  for (Fly& f : gV.flies) {
    if (!f.active) {
      if (f.caughtMs && now - f.caughtMs > 1500) flySpawn(f, frand() < 0.12f);
      continue;
    }
    const float sp = f.gold ? 150 : 80;
    f.vx += (frand() - 0.5f) * 260 * dt;
    f.vy += (frand() - 0.5f) * 260 * dt;
    float cx = f.x - gV.px, cy = f.y - gV.py;
    const float dn = sqrtf(cx * cx + cy * cy);
    if (dn < 95 && dn > 1) {           // they flutter away from the net
      const float push = (f.gold ? 420 : 240) * dt;
      f.vx += cx / dn * push;
      f.vy += cy / dn * push;
    }
    const float v = sqrtf(f.vx * f.vx + f.vy * f.vy);
    const float vmax = dn < 95 ? sp * 1.6f : sp;
    if (v > vmax) { f.vx *= vmax / v; f.vy *= vmax / v; }
    f.x += f.vx * dt;
    f.y += f.vy * dt;
    const float ddx = f.x - gW / 2, ddy = f.y - gH / 2, dd = sqrtf(ddx * ddx + ddy * ddy);
    if (dd > 195) {          // bounce off the edge of the sky
      f.vx -= ddx / dd * 40;
      f.vy -= ddy / dd * 40;
      f.x = gW / 2 + ddx * 195 / dd;
      f.y = gH / 2 + ddy * 195 / dd;
    }
    const bool lit = f.gold || (now + f.phase) % 2600 < 1700;
    cx = f.x - gV.px;
    cy = f.y - gV.py;
    // Caught when it stays a moment inside the net while glowing.
    if (lit && cx * cx + cy * cy < 32 * 32) f.hold += dt;
    else f.hold = max(0.0f, f.hold - dt * 2);
    if (f.hold > 0.22f) {
      f.active = false;
      f.caughtMs = now;
      f.hold = 0;
      gV.score += f.gold ? 3 : 1;
      gV.lastHitMs = now;
      sfx::tone(f.gold ? 1568 : 1175, 70);
      gV.flashMs = now;
      gV.flashGood = true;
    }
  }
  return false;
}

// ---- Steady hand -------------------------------------------------------------------------
bool updateSteady(uint32_t now, float dt, const Input& in) {
  const uint32_t el = now - gV.phaseStartMs;
  gV.score = (int)(min<uint32_t>(kSteadyMaxMs, el) / 1000);
  if (el >= kSteadyMaxMs) return true;
  float tx, ty;
  tiltOf(in, tx, ty);
  const float t = min(1.0f, el / 45000.0f);
  gV.ringR = 130 - 100 * t;
  // A slow wandering drift the hand has to correct (grows with time).
  const float dmax = 0.05f + 0.25f * t;
  gV.vx += (frand() - 0.5f) * 0.9f * dt;
  gV.vy += (frand() - 0.5f) * 0.9f * dt;
  gV.vx = clampf(gV.vx, -0.12f, 0.12f);
  gV.vy = clampf(gV.vy, -0.12f, 0.12f);
  gV.driftX = clampf(gV.driftX + gV.vx * dt, -dmax, dmax);
  gV.driftY = clampf(gV.driftY + gV.vy * dt, -dmax, dmax);
  const float K = in.imu ? 260 : 200;
  const float bx = gW / 2 + (tx + gV.driftX) * K, by = gH / 2 + (ty + gV.driftY) * K;
  const float k = min(1.0f, dt * 14);
  gV.px += (bx - gV.px) * k;
  gV.py += (by - gV.py) * k;
  const float dx = gV.px - gW / 2, dy = gV.py - gH / 2;
  if (sqrtf(dx * dx + dy * dy) + 14 > gV.ringR) {
    if (!gV.outSinceMs) {
      gV.outSinceMs = now;
      sfx::play(sfx::Id::GameMiss);
    }
    if (now - gV.outSinceMs > 450) return true;
  } else {
    gV.outSinceMs = 0;
  }
  return false;
}

}  // namespace

void start(Kind k, uint32_t now, int w, int h) {
  loadBest();
  gV = View();
  gW = w;
  gH = h;
  gV.kind = k;
  gV.phase = Phase::Intro;
  gV.phaseStartMs = now;
  gV.dogX = w / 2;
  gLastMs = now;
}

bool active() { return gV.kind != Kind::None; }
void quit() { gV.kind = Kind::None; }
const View& view() { return gV; }

const char* name(Kind k, bool it) {
  switch (k) {
    case Kind::Catch: return it ? "Acchiappa la pallina" : "Catch the ball";
    case Kind::Reflex: return it ? "Riflessi" : "Reflexes";
    case Kind::Orbit: return it ? "Lancio rotante" : "Spin & throw";
    case Kind::Simon: return it ? "Zampe in memoria" : "Paw memory";
    case Kind::Dig: return it ? "Scava l'osso" : "Dig the bone";
    case Kind::Runner: return it ? "Corsa nel parco" : "Park run";
    case Kind::Rhythm: return it ? "Ritmo a quattro zampe" : "Paw rhythm";
    case Kind::Maze: return it ? "Labirinto dell'osso" : "Bone maze";
    case Kind::Balance: return it ? "Pepita equilibrista" : "Balancing act";
    case Kind::Sled: return it ? "Slitta sulla neve" : "Snow sled";
    case Kind::Frisbee: return it ? "Lancia il frisbee" : "Frisbee throw";
    case Kind::Says: return it ? "Pepita dice" : "Pepita says";
    case Kind::Fireflies: return it ? "Caccia alle lucciole" : "Firefly hunt";
    case Kind::Steady: return it ? "Mano ferma" : "Steady hand";
    default: return "";
  }
}

const char* help(Kind k, bool it) {
  switch (k) {
    case Kind::Catch:
      return it ? "Trascina il dito per spostare il cane e prendi le palline!"
                : "Drag your finger to move and catch the balls!";
    case Kind::Reflex:
      return it ? "Quando appare la pallina, tocca subito lo schermo!"
                : "When the ball appears, tap as fast as you can!";
    case Kind::Orbit:
      return it ? "La mira gira: tocca quando punta all'osso!"
                : "The aim spins: tap when it points at the bone!";
    case Kind::Simon:
      return it ? "Guarda le zampe che si accendono e ripeti la sequenza!"
                : "Watch the paws light up, then repeat the sequence!";
    case Kind::Dig:
      return it ? "Scava: il numero dice quanto sei lontano dall'osso."
                : "Dig: the number tells how far the bone is.";
    case Kind::Runner:
      return it ? "Tocca per saltare pozzanghere e staccionate. Prendi gli ossi!"
                : "Tap to jump puddles and fences. Grab the bones!";
    case Kind::Rhythm:
      return it ? "Tocca quando le zampe arrivano sul cerchio!"
                : "Tap when the paws reach the ring!";
    case Kind::Maze:
      return it ? "Inclina l'orologio e porta la pallina all'osso. Occhio alle buche!"
                : "Tilt the watch to roll the ball to the bone. Mind the holes!";
    case Kind::Balance:
      return it ? "Inclina per tenere in equilibrio la torre di biscotti sul naso!"
                : "Tilt to keep the tower of treats balanced on her nose!";
    case Kind::Sled:
      return it ? "Inclina a destra e sinistra: evita gli alberi, prendi crocchette e regali!"
                : "Tilt left and right: dodge the trees, grab kibble and gifts!";
    case Kind::Frisbee:
      return it ? "Scatta il polso per lanciare (o tieni premuto e lascia). Centra la zona!"
                : "Flick your wrist to throw (or hold and release). Hit the zone!";
    case Kind::Says:
      return it ? "Fai la mossa solo se leggi \"Pepita dice\"! Altrimenti resta fermo."
                : "Do the move only if it says \"Pepita says\"! Otherwise keep still.";
    case Kind::Fireflies:
      return it ? "Inclina per muovere il retino e prendi le lucciole accese!"
                : "Tilt to move the net and catch the glowing fireflies!";
    case Kind::Steady:
      return it ? "Tieni la bolla dentro il cerchio che si stringe. Mano ferma!"
                : "Keep the bubble inside the shrinking ring. Steady!";
    default: return "";
  }
}

const char* tag(Kind k) {
  static const char* const kTags[] = {"", "catch", "reflex", "orbit", "simon", "dig", "runner", "rhythm",
                                      "maze", "balance", "sled", "frisbee", "says", "firefly", "steady"};
  return (int)k < (int)Kind::Count ? kTags[(int)k] : "";
}

uint8_t unlockLevel(Kind k) {
  static const uint8_t kLv[] = {0, 1, 1, 2, 3, 4, 6, 8, 2, 3, 4, 2, 5, 1, 1};
  return (int)k < (int)Kind::Count ? kLv[(int)k] : 99;
}

bool lowerIsBetter(Kind k) { return k == Kind::Reflex; }
bool needsMotion(Kind k) { return k == Kind::Says; }
bool tiltGame(Kind k) { return k >= Kind::Maze && k != Kind::Frisbee; }

int best(Kind k) {
  loadBest();
  const PetState s = gPet.snapshot();
  if (k == Kind::Catch) return s.best_catch;
  if (k == Kind::Reflex) return s.best_reflex_ms;
  return (int)k < (int)Kind::Count ? gBest[(int)k] : 0;
}

bool update(uint32_t now, const Input& in) {
  if (gV.kind == Kind::None) return false;
  const float dt = min(0.1f, (now - gLastMs) / 1000.0f);
  gLastMs = now;

  if (gV.phase == Phase::Intro) {
    if (now - gV.phaseStartMs > kIntroMs || (now - gV.phaseStartMs > 600 && (in.tapped || in.button))) {
      gV.phase = Phase::Running;
      gV.phaseStartMs = now;
      switch (gV.kind) {
        case Kind::Catch: gNextSpawnMs = now + 300; break;
        case Kind::Reflex: nextReflexRound(now); break;
        case Kind::Orbit: gV.target = 90 + frand() * 180; break;
        case Kind::Simon: simonGrow(now); break;
        case Kind::Dig: digNewRound(); break;
        case Kind::Runner:
          for (int i = 0; i < kRunnerObstacles; ++i) {
            runnerSpawn(gV.obs[i], i ? gV.obs[i - 1].x : gW);
            if (i == 0) gV.obs[0].type = 0;
          }
          break;
        case Kind::Rhythm: gV.nextNoteMs = now + 500; break;
        case Kind::Maze: mazeBuild(0); break;
        case Kind::Balance:
          gV.px = gW / 2;
          gV.nextTreatMs = now + 1500;
          gV.windUntilMs = now + 3000;
          gV.stack = 1;
          break;
        case Kind::Sled:
          gV.px = gW / 2;
          gV.lives = 3;
          for (int i = 0; i < kSledThings; ++i) sledSpawn(gV.things[i], gH + 60.0f + i * 95);
          break;
        case Kind::Frisbee: gV.lastPoints = -1; frisbeeZone(); break;
        case Kind::Says: gV.holdSinceMs = gV.cmdUntilMs = now; break;
        case Kind::Fireflies:
          gV.px = gW / 2;
          gV.py = gH / 2;
          for (int i = 0; i < kFlies; ++i) flySpawn(gV.flies[i], i == 0);
          break;
        case Kind::Steady:
          gV.px = gW / 2;
          gV.py = gH / 2;
          break;
        default: break;
      }
    }
    return false;
  }
  if (gV.phase == Phase::Result) {
    if (now - gV.phaseStartMs > 1500 && (in.tapped || in.button)) quit();
    return false;
  }

  bool done = false;
  switch (gV.kind) {
    case Kind::Catch: done = updateCatch(now, dt, in); break;
    case Kind::Reflex: done = updateReflex(now, in); break;
    case Kind::Orbit: done = updateOrbit(now, dt, in); break;
    case Kind::Simon: done = updateSimon(now, in); break;
    case Kind::Dig: done = updateDig(now, in); break;
    case Kind::Runner: done = updateRunner(now, dt, in); break;
    case Kind::Rhythm: done = updateRhythm(now, in); break;
    case Kind::Maze: done = updateMaze(now, dt, in); break;
    case Kind::Balance: done = updateBalance(now, dt, in); break;
    case Kind::Sled: done = updateSled(now, dt, in); break;
    case Kind::Frisbee: done = updateFrisbee(now, in); break;
    case Kind::Says: done = updateSays(now, in); break;
    case Kind::Fireflies: done = updateFireflies(now, dt, in); break;
    case Kind::Steady: done = updateSteady(now, dt, in); break;
    default: break;
  }
  if (done) {
    finish(now);
    return true;
  }
  return false;
}

}  // namespace games
