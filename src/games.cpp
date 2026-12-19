// -----------------------------------------------------------------------------
//  games.cpp
// -----------------------------------------------------------------------------
#include "games.h"

#include <Preferences.h>
#include <math.h>

#include "audio_sfx.h"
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
constexpr float kCatchHalfW = 46;
constexpr float kGravity = 1500;    // runner, px/s^2
constexpr float kJumpV = 620;
const uint16_t kSimonTones[4] = {392, 523, 659, 784};

uint16_t gBest[(int)Kind::Count] = {0};
bool gBestLoaded = false;

float frand() { return (float)esp_random() / (float)UINT32_MAX; }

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
    char key[4] = {'b', (char)('0' + k), 0};
    gBest[k] = p.getUShort(key, 0);
  }
  p.end();
}

void saveBest(Kind k, uint16_t v) {
  gBest[(int)k] = v;
  Preferences p;
  if (!p.begin("games", false)) return;
  char key[4] = {'b', (char)('0' + (int)k), 0};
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
    default:
      break;
  }
  if (gV.kind >= Kind::Orbit) {
    loadBest();
    gV.record = gV.score > gBest[(int)gV.kind];
    if (gV.record) saveBest(gV.kind, gV.score);
  }
  gV.coins = coinsFor(gV.kind, gV.score);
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
  if (abs(dy) > abs(dx)) return dy < 0 ? 0 : 2;  // 0 up, 1 right, 2 down, 3 left
  return dx > 0 ? 1 : 3;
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
    default: return "";
  }
}

const char* tag(Kind k) {
  static const char* const kTags[] = {"", "catch", "reflex", "orbit", "simon", "dig", "runner", "rhythm"};
  return (int)k < (int)Kind::Count ? kTags[(int)k] : "";
}

uint8_t unlockLevel(Kind k) {
  static const uint8_t kLv[] = {0, 1, 1, 2, 3, 4, 6, 8};
  return (int)k < (int)Kind::Count ? kLv[(int)k] : 99;
}

bool lowerIsBetter(Kind k) { return k == Kind::Reflex; }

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
    default: break;
  }
  if (done) {
    finish(now);
    return true;
  }
  return false;
}

}  // namespace games
