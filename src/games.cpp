// -----------------------------------------------------------------------------
//  games.cpp
// -----------------------------------------------------------------------------
#include "games.h"

#include "audio_sfx.h"
#include "pet_state.h"

namespace games {
namespace {

View gV;
int gW = 466, gH = 466;
uint32_t gLastMs = 0;
uint32_t gNextSpawnMs = 0;
constexpr uint32_t kIntroMs = 1800;
constexpr float kDogY = 330;        // catch line
constexpr float kCatchHalfW = 46;

float frand() { return (float)esp_random() / (float)UINT32_MAX; }

void spawn(uint32_t now) {
  for (Ball& b : gV.balls) {
    if (b.active) continue;
    // Spawn inside the round screen: x within the chord at y = 70.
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

void finish(uint32_t now) {
  gV.phase = Phase::Result;
  gV.phaseStartMs = now;
  const PetState s = gPet.snapshot();
  if (gV.kind == Kind::Catch) {
    gV.score = gV.caught;
    gV.record = gV.caught > s.best_catch;
    if (gV.record) gPet.modify([](PetState& st) { st.best_catch = gV.caught; });
    gPet.addXp(4 + gV.caught);
  } else {
    gV.score = gV.bestMs;
    gV.record = gV.bestMs && (s.best_reflex_ms == 0 || gV.bestMs < s.best_reflex_ms);
    if (gV.record) gPet.modify([](PetState& st) { st.best_reflex_ms = gV.bestMs; });
    gPet.addXp(gV.bestMs && gV.bestMs < 350 ? 10 : 5);
  }
  gPet.modify([](PetState& st) {
    st.happiness = min(100, st.happiness + 10);
    st.energy = st.energy > 6 ? st.energy - 6 : 0;
  });
  sfx::play(gV.record || (gV.kind == Kind::Catch ? gV.caught >= 8 : gV.bestMs < 300)
                ? sfx::Id::GameWin
                : sfx::Id::Reply);
}

void nextReflexRound(uint32_t now) {
  gV.ballShown = false;
  gV.falseStart = false;
  gV.showAtMs = now + 1200 + (uint32_t)(frand() * 2500);
}

}  // namespace

void start(Kind k, uint32_t now, int w, int h) {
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

const char* name(Kind k) {
  switch (k) {
    case Kind::Catch: return "Acchiappa la pallina";
    case Kind::Reflex: return "Riflessi";
    default: return "";
  }
}

bool update(uint32_t now, const Input& in) {
  if (gV.kind == Kind::None) return false;
  const float dt = min(0.1f, (now - gLastMs) / 1000.0f);
  gLastMs = now;

  if (gV.phase == Phase::Intro) {
    if (now - gV.phaseStartMs > kIntroMs) {
      gV.phase = Phase::Running;
      gV.phaseStartMs = now;
      if (gV.kind == Kind::Catch) gNextSpawnMs = now + 300;
      else nextReflexRound(now);
    }
    return false;
  }
  if (gV.phase == Phase::Result) {
    if (now - gV.phaseStartMs > 1500 && (in.tapped || in.button)) quit();
    return false;
  }

  if (gV.kind == Kind::Catch) {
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
    if (now - gV.phaseStartMs >= kCatchMs) {
      finish(now);
      return true;
    }
    return false;
  }

  // Reflex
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
    if (++gV.round >= kReflexRounds) {
      finish(now);
      return true;
    }
    nextReflexRound(now);
  } else if (now - gV.showAtMs > 3000) {  // fell asleep: count as 999 ms
    gV.lastMs = 999;
    if (gV.bestMs == 0) gV.bestMs = 999;
    if (++gV.round >= kReflexRounds) {
      finish(now);
      return true;
    }
    nextReflexRound(now);
  }
  return false;
}

}  // namespace games
