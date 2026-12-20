// SpriteAnimator — frame animations of the asset pack (v3.10).
//
// The frames live in assets/renders.bin (see tools/asset_pipeline): each
// animation has a name, a frame count, a cell size, a frame rate and a
// loop / one-shot flag, all decided by assets_manifest.json. The engine knows
// nothing about a specific animation: a new one is added by the pipeline only.
//
//   anim::SpriteAnimator a;
//   a.play("idle", now);            // switch at any time (same name: keeps going)
//   a.update(now);
//   a.draw(cx, groundY, 0.96f);     // cell bottom centre on (cx, groundY)
//
// Frames are decoded on demand into a PSRAM cache (rnd::), never all at once.
#pragma once

#include <stdint.h>

namespace anim {

// Frames cut x3 from the asset-pack boards vs the mockup renders (rnd "normale"
// is 238 px tall, the board_a idle frames ~247): drawn at this scale they match.
constexpr float kToRender = 0.96f;

// Pepita's states and the animation each one plays (ids of the manifest).
enum class Pet : uint8_t { Idle, Happy, Curious, Eating, Sleeping, Running, Jumping, Barking, Count };
const char* name(Pet p);   // "idle", "happy", "curious", "eat", "sleep", "run", "jump", "bark"
bool available(Pet p);     // false while its frames are not in the pack (the caller uses its fallback)

// Shared clock, set by the renderer once per frame: drawing code without a
// time argument (pet_art) uses it for looping animations.
void setClock(uint32_t nowMs);
uint32_t clock();
// Stateless loop: the frame `anim` shows at clock() (0 if unknown).
int loopFrame(const char* anim, uint32_t nowMs);
// Draws the looping `anim` at the shared clock. False if it is not in the pack.
bool drawLoop(const char* anim, int cx, int bottom, float scale, bool flip = false, uint8_t alpha = 255);

class SpriteAnimator {
 public:
  // Starts `anim`; the same one again keeps its phase unless `restart`.
  // False (and nothing changes) if the pack has no such animation.
  bool play(const char* anim, uint32_t nowMs, bool restart = false);
  bool play(Pet p, uint32_t nowMs, bool restart = false) { return play(name(p), nowMs, restart); }
  void stop() { valid_ = false; }
  void setFps(uint8_t fps) { fps_ = fps ? fps : 1; }   // overrides the manifest's rate
  void setLoop(bool loop) { loop_ = loop; }
  void update(uint32_t nowMs);
  bool draw(int cx, int bottom, float scale, bool flip = false, uint8_t alpha = 255);

  bool valid() const { return valid_; }
  bool done() const { return done_; }          // one-shot reached its last frame
  int frame() const { return frame_; }
  int frames() const { return frames_; }
  const char* current() const { return valid_ ? name_ : nullptr; }
  // True once per frame change (the caller can skip redrawing otherwise).
  bool changed() {
    const bool c = frame_ != shown_;
    shown_ = frame_;
    return c;
  }

 private:
  char name_[12] = {};
  bool valid_ = false, loop_ = true, done_ = false;
  uint8_t fps_ = 1;
  int frames_ = 0, frame_ = 0, shown_ = -1;
  uint32_t t0_ = 0;
};

}  // namespace anim
