#include "sprite_anim.h"

#include <string.h>

#include "ui_aa.h"

namespace anim {
namespace {
uint32_t gClock = 0;
const char* const kNames[] = {"idle", "happy", "curious", "eat", "sleep", "run", "jump", "bark"};
static_assert(sizeof(kNames) / sizeof(kNames[0]) == (int)Pet::Count, "one animation per state");
}  // namespace

const char* name(Pet p) { return p < Pet::Count ? kNames[(int)p] : "idle"; }

bool available(Pet p) {
  rnd::AnimInfo i;
  return rnd::animInfo(name(p), i);
}

void setClock(uint32_t nowMs) { gClock = nowMs; }
uint32_t clock() { return gClock; }

int loopFrame(const char* a, uint32_t nowMs) {
  rnd::AnimInfo i;
  if (!rnd::animInfo(a, i)) return 0;
  return (int)((uint64_t)nowMs * (i.fps ? i.fps : 1) / 1000 % i.frames);
}

bool drawLoop(const char* a, int cx, int bottom, float scale, bool flip, uint8_t alpha) {
  rnd::AnimInfo i;
  if (!rnd::animInfo(a, i)) return false;
  return rnd::drawFrame(a, loopFrame(a, gClock), cx, bottom, scale, alpha, flip);
}

bool SpriteAnimator::play(const char* a, uint32_t nowMs, bool restart) {
  if (!a) return false;
  if (valid_ && !restart && strncmp(name_, a, sizeof(name_)) == 0) return true;
  rnd::AnimInfo i;
  if (!rnd::animInfo(a, i)) return false;
  strncpy(name_, a, sizeof(name_) - 1);
  frames_ = i.frames;
  fps_ = i.fps ? i.fps : 1;
  loop_ = i.loop;
  frame_ = 0;
  shown_ = -1;
  done_ = false;
  t0_ = nowMs;
  valid_ = true;
  rnd::prefetch(name_);   // decode its frames now, not in the middle of the loop
  return true;
}

void SpriteAnimator::update(uint32_t nowMs) {
  if (!valid_) return;
  const uint32_t n = (uint32_t)((uint64_t)(nowMs - t0_) * fps_ / 1000);
  if (loop_) {
    frame_ = (int)(n % frames_);
  } else {
    frame_ = n >= (uint32_t)frames_ ? frames_ - 1 : (int)n;
    done_ = n >= (uint32_t)frames_;
  }
}

bool SpriteAnimator::draw(int cx, int bottom, float scale, bool flip, uint8_t alpha) {
  return valid_ && rnd::drawFrame(name_, frame_, cx, bottom, scale, alpha, flip);
}

}  // namespace anim
