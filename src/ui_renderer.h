// -----------------------------------------------------------------------------
//  ui_renderer.h - round-AMOLED renderer: procedural animated face, bezel stat
//  arcs, reply text wrapped to the circle, thinking spinner, optional MJPEG
//  clips per mood. Owned and called exclusively by the UI task (core 1).
// -----------------------------------------------------------------------------
#pragma once

#include <M5Unified.h>

#include "mjpeg_player.h"
#include "pet_state.h"

class UiRenderer {
 public:
  bool begin();

  // Draws one complete frame and pushes it to the panel.
  void render(const PetState& s, uint32_t nowMs);

  // Short overlay animation (food, heart, ball, ...) for local feedback.
  void notifyEvent(PetEvent ev, uint32_t nowMs);

  // Touch helpers: polar zones of the round screen.
  enum class Zone : uint8_t { Center, Left, Right, Top, Bottom };
  Zone zoneAt(int x, int y) const;

  bool usingSprite() const { return sprite_ != nullptr; }

  // Rendering mode. On the StopWatch M5GFX already keeps a PSRAM framebuffer
  // in front of the CO5300 (flushed at endWrite), so "direct" drawing is
  // flicker-free and is the default there; "sprite" adds our own back buffer.
  bool setSpriteMode(bool on);

  // Full-screen colour bars + rings for a few seconds (display self-test).
  void showTestPattern(uint32_t nowMs) { testUntilMs_ = nowMs + 4000; }

  uint32_t frames() const { return frames_; }
  uint32_t lastFrameUs() const { return lastFrameUs_; }
  int width() const { return w_; }
  int height() const { return h_; }

 private:
  struct Anim {
    uint32_t nextBlinkMs = 0;
    uint32_t blinkStartMs = 0;
    uint32_t nextGlanceMs = 0;
    float lookX = 0, lookY = 0;          // current (smoothed) gaze, -1..1
    float targetX = 0, targetY = 0;
    uint32_t replySeq = 0;
    uint32_t replyShownMs = 0;
    PetEvent fxEvent = PetEvent::Count;  // Count = none
    uint32_t fxStartMs = 0;
    uint32_t lastFrameMs = 0;
  };

  void drawFace(lgfx::LGFXBase* g, const PetState& s, uint32_t now, int cx, int cy);
  void drawEye(lgfx::LGFXBase* g, int ex, int ey, int w, int h, int pupilR, float open,
               uint32_t now);
  void drawMouth(lgfx::LGFXBase* g, Mood mood, int cx, int my, uint32_t now);
  void drawMoodAccent(lgfx::LGFXBase* g, Mood mood, int cx, int cy, uint32_t now);
  void drawHud(lgfx::LGFXBase* g, const PetState& s, uint32_t now);
  void drawSpinner(lgfx::LGFXBase* g, uint32_t now);
  void drawReply(lgfx::LGFXBase* g, const PetState& s, uint32_t now);
  void drawStatus(lgfx::LGFXBase* g, const PetState& s, uint32_t now);
  void drawEventFx(lgfx::LGFXBase* g, uint32_t now);
  void drawHeart(lgfx::LGFXBase* g, int x, int y, int size, uint16_t color);
  void drawStatArc(lgfx::LGFXBase* g, float a0, float a1, uint8_t value, uint16_t color,
                   bool warn, uint32_t now);
  bool drawClipIfAny(lgfx::LGFXBase* g, Mood mood, uint32_t now);
  void updateAnim(const PetState& s, uint32_t now);
  void wrapText(lgfx::LGFXBase* g, const char* text, int topY, int lineH, int maxLines,
                uint16_t color);

  M5Canvas* sprite_ = nullptr;      // full-screen back buffer in PSRAM
  M5Canvas* clipSprite_ = nullptr;  // last decoded MJPEG frame
  MjpegPlayer player_;
  bool hasClip_[(int)Mood::Count] = {false};
  int clipMood_ = -1;
  uint32_t nextClipFrameMs_ = 0;

  void drawTestPattern(lgfx::LGFXBase* g, uint32_t now);

  uint32_t testUntilMs_ = 0;
  uint32_t frames_ = 0;
  uint32_t lastFrameUs_ = 0;
  int w_ = 466, h_ = 466, cx_ = 233, cy_ = 233;
  Anim a_;
};
