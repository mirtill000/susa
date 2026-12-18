// -----------------------------------------------------------------------------
//  ui_renderer.cpp
//
//  Layout (466x466 round panel, centre C, everything inside UI_SAFE_RADIUS):
//
//                 Day N                 <- status, r ~ 150 above C
//        ( happiness arc, top )
//   food arc (  o      o  )  energy arc <- eyes at C.y - 30
//   (left)   (     \_/    )   (right)   <- mouth at C.y + 45
//            reply text, wrapped to     <- C.y + 82 .. C.y + 150
//            the circle chord per line
//                   *  net dot          <- bottom gap of the arcs
//
//  Pure black (#000000) background: AMOLED pixels are off -> power saving and
//  the physical bezel edge disappears.
// -----------------------------------------------------------------------------
#include "ui_renderer.h"

#include <LittleFS.h>
#include <math.h>

#include "config.h"

namespace {

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t kBlack = 0x0000;
constexpr uint16_t kWhite = 0xFFFF;
constexpr uint16_t kTrack = rgb(28, 28, 32);       // unfilled arc track
constexpr uint16_t kDim = rgb(110, 110, 120);
constexpr uint16_t kFood = rgb(255, 150, 40);
constexpr uint16_t kHappy = rgb(255, 80, 150);
constexpr uint16_t kEnergy = rgb(60, 200, 255);
constexpr uint16_t kWarn = rgb(255, 40, 40);
constexpr uint16_t kCheek = rgb(150, 40, 80);
constexpr uint16_t kTongue = rgb(255, 110, 130);
constexpr uint16_t kMouthIn = rgb(90, 10, 20);
constexpr uint16_t kAccentYellow = rgb(255, 220, 60);
constexpr uint16_t kOnline = rgb(40, 220, 90);
constexpr uint16_t kAmber = rgb(255, 170, 0);

constexpr float kPi = 3.14159265f;

// Bezel arc layout (degrees, LovyanGFX: 0 = 3 o'clock, clockwise).
constexpr float kFoodA0 = 140, kFoodA1 = 220;     // left
constexpr float kHappyA0 = 230, kHappyA1 = 310;   // top
constexpr float kEnergyA0 = 320, kEnergyA1 = 400; // right (wraps past 360)

constexpr uint32_t kBlinkMs = 140;
constexpr uint32_t kReplyFreshMs = 12000;
constexpr uint32_t kTypeCharsPerSec = 45;
constexpr uint32_t kFxMs = 1200;

float frand() { return (float)esp_random() / (float)UINT32_MAX; }

}  // namespace

bool UiRenderer::begin() {
  w_ = M5.Display.width();
  h_ = M5.Display.height();
  cx_ = w_ / 2;
  cy_ = h_ / 2;

  // Panels that M5GFX already framebuffers (StopWatch CO5300) don't need a
  // second full-screen buffer of ours.
  const bool panelHasFb = M5.getBoard() == m5::board_t::board_M5StopWatch;
  Serial.printf("[ui] display %dx%d, board %d, M5GFX framebuffer: %s\n", w_, h_,
                (int)M5.getBoard(), panelHasFb ? "yes" : "no");
  setSpriteMode(!panelHasFb);

  // Probe optional MJPEG clips: /clips/<mood>.mjpeg
  bool anyClip = false;
  for (int m = 0; m < (int)Mood::Count; ++m) {
    String path = String(CLIP_DIR) + "/" + moodToString((Mood)m) + ".mjpeg";
    hasClip_[m] = LittleFS.exists(path);
    if (hasClip_[m]) {
      anyClip = true;
      Serial.printf("[ui] clip found: %s\n", path.c_str());
    }
  }
  if (anyClip && player_.begin()) {
    clipSprite_ = new M5Canvas(&M5.Display);
    clipSprite_->setColorDepth(16);
    clipSprite_->setPsram(true);
    if (!clipSprite_->createSprite(CLIP_MAX_SIZE, CLIP_MAX_SIZE)) {
      delete clipSprite_;
      clipSprite_ = nullptr;
    } else {
      clipSprite_->fillSprite(kBlack);
    }
  }
  if (anyClip && !clipSprite_) {
    Serial.println(F("[ui] clips present but not enough PSRAM -> vector face only"));
    for (bool& h : hasClip_) h = false;
  }

  const uint32_t now = millis();
  a_.nextBlinkMs = now + 1500;
  a_.nextGlanceMs = now + 2000;
  a_.lastFrameMs = now;
  return true;
}

UiRenderer::Zone UiRenderer::zoneAt(int x, int y) const {
  const int dx = x - cx_, dy = y - cy_;
  if (dx * dx + dy * dy < 110 * 110) return Zone::Center;
  if (abs(dx) > abs(dy)) return dx < 0 ? Zone::Left : Zone::Right;
  return dy < 0 ? Zone::Top : Zone::Bottom;
}

void UiRenderer::notifyEvent(PetEvent ev, uint32_t now) {
  a_.fxEvent = ev;
  a_.fxStartMs = now;
  a_.targetX = 0;
  a_.targetY = -0.6f;  // look up at the overlay
  a_.nextGlanceMs = now + 1500;
}

// ---- Animation state ---------------------------------------------------------------
void UiRenderer::updateAnim(const PetState& s, uint32_t now) {
  const float dt = min(0.1f, (now - a_.lastFrameMs) / 1000.0f);
  a_.lastFrameMs = now;

  if ((int32_t)(now - a_.nextBlinkMs) >= 0) {
    a_.blinkStartMs = now;
    // Sleepy pets blink slowly and more often.
    const float base = s.mood == Mood::Sleepy ? 1.5f : 2.5f;
    a_.nextBlinkMs = now + (uint32_t)((base + frand() * 3.5f) * 1000);
  }

  if (s.thinking) {
    a_.targetX = 0.55f * sinf(now / 600.0f);  // eyes wander while "thinking"
    a_.targetY = -0.7f;
  } else if ((int32_t)(now - a_.nextGlanceMs) >= 0) {
    const bool curious = s.mood == Mood::Curious || s.mood == Mood::Alert;
    a_.targetX = (frand() * 2 - 1) * (curious ? 1.0f : 0.6f);
    a_.targetY = (frand() * 2 - 1) * 0.5f;
    if (s.mood == Mood::Hungry) a_.targetY = 0.6f;  // stares at the "bowl"
    a_.nextGlanceMs = now + 900 + (uint32_t)(frand() * (curious ? 1500 : 3000));
  }
  const float k = min(1.0f, dt * 9.0f);  // critically-damped-ish smoothing
  a_.lookX += (a_.targetX - a_.lookX) * k;
  a_.lookY += (a_.targetY - a_.lookY) * k;

  if (s.reply_seq != a_.replySeq) {
    a_.replySeq = s.reply_seq;
    a_.replyShownMs = now;
  }
}

// ---- Frame ----------------------------------------------------------------------------
bool UiRenderer::setSpriteMode(bool on) {
  if (on && !sprite_) {
    // Full-screen 16-bit back buffer (~434 KB) must live in PSRAM.
    if (psramFound() && ESP.getFreePsram() > (size_t)w_ * h_ * 2 + 64 * 1024) {
      sprite_ = new M5Canvas(&M5.Display);
      sprite_->setColorDepth(16);
      sprite_->setPsram(true);
      if (!sprite_->createSprite(w_, h_)) {
        delete sprite_;
        sprite_ = nullptr;
      }
    }
    if (!sprite_) Serial.println(F("[ui] sprite mode unavailable (PSRAM) -> direct drawing"));
  } else if (!on && sprite_) {
    sprite_->deleteSprite();
    delete sprite_;
    sprite_ = nullptr;
  }
  Serial.printf("[ui] render mode: %s, %u KB PSRAM free\n", sprite_ ? "sprite" : "direct",
                (unsigned)(ESP.getFreePsram() / 1024));
  return (sprite_ != nullptr) == on;
}

void UiRenderer::render(const PetState& s, uint32_t now) {
  const uint32_t t0 = micros();
  updateAnim(s, now);

  lgfx::LGFXBase* g = sprite_ ? static_cast<lgfx::LGFXBase*>(sprite_)
                              : static_cast<lgfx::LGFXBase*>(&M5.Display);
  // Direct mode: everything between startWrite/endWrite lands in M5GFX's
  // framebuffer and is flushed once at endWrite (no flicker).
  if (!sprite_) M5.Display.startWrite();
  g->fillScreen(kBlack);

  if ((int32_t)(testUntilMs_ - now) > 0) {
    drawTestPattern(g, now);
  } else {
    if (s.thinking || !drawClipIfAny(g, s.mood, now)) {
      drawFace(g, s, now, cx_, cy_);
    }
    drawEventFx(g, now);
    drawHud(g, s, now);
    if (s.thinking) drawSpinner(g, now);
    drawStatus(g, s, now);
    drawReply(g, s, now);
  }

  if (sprite_) {
    sprite_->pushSprite(0, 0);
  } else {
    M5.Display.endWrite();
  }
  lastFrameUs_ = micros() - t0;
  if (frames_++ == 0) Serial.printf("[ui] first frame drawn in %lu us\n", (unsigned long)lastFrameUs_);
}

void UiRenderer::drawTestPattern(lgfx::LGFXBase* g, uint32_t now) {
  // 8 vertical colour bars + white rings at the safe radius and the panel edge.
  static constexpr uint16_t bars[] = {kWhite, rgb(255, 255, 0), rgb(0, 255, 255), rgb(0, 255, 0),
                                      rgb(255, 0, 255), rgb(255, 0, 0), rgb(0, 0, 255), kDim};
  const int bw = (w_ + 7) / 8;
  for (int i = 0; i < 8; ++i) g->fillRect(i * bw, 0, bw, h_, bars[i]);
  g->fillCircle(cx_, cy_, 90, kBlack);
  g->drawCircle(cx_, cy_, UI_SAFE_RADIUS, kWhite);
  g->drawCircle(cx_, cy_, min(w_, h_) / 2 - 1, kWarn);
  g->setFont(&fonts::FreeSansBold12pt7b);
  g->setTextSize(1);
  g->setTextDatum(lgfx::textdatum_t::middle_center);
  g->setTextColor(kWhite);
  char buf[24];
  snprintf(buf, sizeof(buf), "%dx%d", w_, h_);
  g->drawString("TEST", cx_, cy_ - 15);
  g->drawString(buf, cx_, cy_ + 15);
  (void)now;
}

bool UiRenderer::drawClipIfAny(lgfx::LGFXBase* g, Mood mood, uint32_t now) {
  const int m = (int)mood;
  if (!clipSprite_ || !hasClip_[m]) {
    if (player_.isOpen()) player_.close();
    clipMood_ = -1;
    return false;
  }
  if (clipMood_ != m) {
    String path = String(CLIP_DIR) + "/" + moodToString(mood) + ".mjpeg";
    if (!player_.open(path.c_str())) {
      hasClip_[m] = false;
      return false;
    }
    clipMood_ = m;
    nextClipFrameMs_ = now;
    clipSprite_->fillSprite(kBlack);
  }
  if ((int32_t)(now - nextClipFrameMs_) >= 0) {
    nextClipFrameMs_ += 1000 / CLIP_FPS;
    if ((int32_t)(now - nextClipFrameMs_) > 500) nextClipFrameMs_ = now;  // resync after stalls
    if (!player_.drawNextFrame(clipSprite_, CLIP_MAX_SIZE / 2, CLIP_MAX_SIZE / 2)) {
      hasClip_[m] = false;  // broken clip -> vector face from now on
      clipMood_ = -1;
      return false;
    }
  }
  // Lift the clip a little so the reply text below stays readable.
  const int lift = player_.frameHeight() > 260 ? 0 : 25;
  (void)g;
  const int x = cx_ - CLIP_MAX_SIZE / 2, y = cy_ - CLIP_MAX_SIZE / 2 - lift;
  if (sprite_) clipSprite_->pushSprite(sprite_, x, y);
  else clipSprite_->pushSprite(&M5.Display, x, y);
  return true;
}

// ---- Procedural face ------------------------------------------------------------------
void UiRenderer::drawFace(lgfx::LGFXBase* g, const PetState& s, uint32_t now, int cx, int cy) {
  const Mood mood = s.mood;

  // Breathing / bouncing
  float bob;
  if (mood == Mood::Happy) bob = fabsf(sinf(now / 220.0f)) * -9.0f;
  else if (mood == Mood::Sleepy) bob = sinf(now / 1400.0f) * 3.0f;
  else bob = sinf(now / 900.0f) * 4.0f;
  cy += (int)bob;

  // Blink: 0 = closed, 1 = open
  float open = 1.0f;
  const uint32_t sinceBlink = now - a_.blinkStartMs;
  if (sinceBlink < kBlinkMs) open = fabsf((float)sinceBlink / (kBlinkMs / 2.0f) - 1.0f);

  const int eyeY = cy - 30;
  const int dx = 72;

  // Cheeks first so eyes/mouth draw on top.
  if (mood == Mood::Happy || a_.fxEvent == PetEvent::Pet) {
    g->fillEllipse(cx - 100, cy + 30, 18, 10, kCheek);
    g->fillEllipse(cx + 100, cy + 30, 18, 10, kCheek);
  }

  switch (mood) {
    case Mood::Happy:
      if (!s.thinking) {
        // ^ ^ eyes
        g->fillArc(cx - dx, eyeY + 14, 24, 34, 200, 340, kWhite);
        g->fillArc(cx + dx, eyeY + 14, 24, 34, 200, 340, kWhite);
        break;
      }
      // fallthrough: thinking happy pet keeps open eyes
    case Mood::Idle:
      drawEye(g, cx - dx, eyeY, 56, 76, 14, open, now);
      drawEye(g, cx + dx, eyeY, 56, 76, 14, open, now);
      break;
    case Mood::Curious:
      drawEye(g, cx - dx, eyeY + 4, 52, 66, 13, open, now);
      drawEye(g, cx + dx, eyeY - 4, 64, 86, 15, open, now);  // one big eye
      break;
    case Mood::Hungry:
      drawEye(g, cx - dx, eyeY, 56, 70, 15, open, now);
      drawEye(g, cx + dx, eyeY, 56, 70, 15, open, now);
      // sad brows
      g->fillTriangle(cx - dx - 30, eyeY - 52, cx - dx + 28, eyeY - 44, cx - dx + 28, eyeY - 38, kWhite);
      g->fillTriangle(cx + dx + 30, eyeY - 52, cx + dx - 28, eyeY - 44, cx + dx - 28, eyeY - 38, kWhite);
      break;
    case Mood::Sleepy: {
      // heavy lids: short eyes, slow blink
      const float lid = 0.28f + 0.08f * sinf(now / 1300.0f);
      drawEye(g, cx - dx, eyeY + 10, 56, 76, 12, open * lid, now);
      drawEye(g, cx + dx, eyeY + 10, 56, 76, 12, open * lid, now);
      break;
    }
    case Mood::Alert:
    default:
      drawEye(g, cx - dx, eyeY - 4, 64, 88, 8, open, now);  // wide eyes, tiny pupils
      drawEye(g, cx + dx, eyeY - 4, 64, 88, 8, open, now);
      break;
  }

  drawMouth(g, mood, cx, cy + 45, now);
  if (!s.thinking) drawMoodAccent(g, mood, cx, cy, now);
}

void UiRenderer::drawEye(lgfx::LGFXBase* g, int ex, int ey, int w, int h, int pupilR,
                         float open, uint32_t now) {
  (void)now;
  const int hh = max(8, (int)(h * open));
  const int r = min(w / 2, hh / 2);
  g->fillRoundRect(ex - w / 2, ey - hh / 2, w, hh, r, kWhite);
  if (hh < 24) return;  // too closed for a pupil

  const int maxX = w / 2 - pupilR - 5;
  const int maxY = hh / 2 - pupilR - 5;
  const int px = ex + (int)(a_.lookX * maxX);
  const int py = ey + (int)(a_.lookY * max(0, maxY));
  g->fillCircle(px, py, pupilR, kBlack);
  g->fillCircle(px - pupilR / 3, py - pupilR / 3, max(2, pupilR / 3), kWhite);  // catch-light
}

void UiRenderer::drawMouth(lgfx::LGFXBase* g, Mood mood, int cx, int my, uint32_t now) {
  switch (mood) {
    case Mood::Happy:
      g->fillArc(cx, my - 10, 0, 32, 0, 180, kWhite);  // open D-smile
      g->fillArc(cx, my - 10, 0, 26, 0, 180, kMouthIn);
      g->fillEllipse(cx, my + 10, 12, 6, kTongue);
      break;
    case Mood::Curious:
      g->fillCircle(cx + 14, my, 10, kWhite);
      g->fillCircle(cx + 14, my, 5, kBlack);
      break;
    case Mood::Hungry: {
      g->fillEllipse(cx, my, 24, 17, kWhite);
      g->fillEllipse(cx, my + 1, 19, 12, kMouthIn);
      g->fillEllipse(cx, my + 7, 11, 5, kTongue);
      const int drop = (now / 30) % 40;  // drool
      g->fillCircle(cx + 20, my + 16 + drop / 2, 4, kEnergy);
      break;
    }
    case Mood::Sleepy:
      g->fillRoundRect(cx - 14, my, 28, 6, 3, kWhite);
      break;
    case Mood::Alert:
      g->fillEllipse(cx, my, 11, 15, kWhite);
      g->fillEllipse(cx, my, 6, 10, kMouthIn);
      break;
    case Mood::Idle:
    default:
      g->fillArc(cx, my - 18, 20, 26, 35, 145, kWhite);  // gentle smile
      break;
  }
}

void UiRenderer::drawMoodAccent(lgfx::LGFXBase* g, Mood mood, int cx, int cy, uint32_t now) {
  g->setTextDatum(lgfx::textdatum_t::middle_center);
  switch (mood) {
    case Mood::Sleepy: {
      // three Z's drifting up and fading
      g->setFont(&fonts::FreeSansBold12pt7b);
      for (int i = 0; i < 3; ++i) {
        const float t = fmodf(now / 2400.0f + i / 3.0f, 1.0f);
        const int x = cx + 95 + (int)(t * 35) + (int)(sinf(t * 6) * 6);
        const int y = cy - 80 - (int)(t * 70);
        const uint8_t v = (uint8_t)(255 * (1.0f - t));
        g->setTextSize(0.6f + t * 0.8f);
        g->setTextColor(rgb(v, v, v));
        g->drawString("Z", x, y);
      }
      g->setTextSize(1);
      break;
    }
    case Mood::Alert: {
      const bool on = (now / 350) % 2;
      if (on) {
        g->fillRoundRect(cx - 5, cy - 150, 10, 34, 5, kWarn);
        g->fillCircle(cx, cy - 104, 6, kWarn);
      }
      break;
    }
    case Mood::Curious: {
      g->setFont(&fonts::FreeSansBold18pt7b);
      g->setTextColor(kAccentYellow);
      g->drawString("?", cx + 120, cy - 95 + (int)(sinf(now / 300.0f) * 5));
      break;
    }
    case Mood::Hungry: {
      // tiny empty bowl
      g->fillArc(cx - 120, cy - 100, 0, 18, 0, 180, kFood);
      g->fillRect(cx - 140, cy - 101, 40, 3, kFood);
      break;
    }
    default:
      break;
  }
}

void UiRenderer::drawHeart(lgfx::LGFXBase* g, int x, int y, int size, uint16_t color) {
  const int r = size / 2;
  g->fillCircle(x - r, y, r, color);
  g->fillCircle(x + r, y, r, color);
  g->fillTriangle(x - 2 * r, y + r / 3, x + 2 * r, y + r / 3, x, y + 2 * r + r / 2, color);
}

void UiRenderer::drawEventFx(lgfx::LGFXBase* g, uint32_t now) {
  if (a_.fxEvent == PetEvent::Count) return;
  const uint32_t t = now - a_.fxStartMs;
  if (t > kFxMs) {
    a_.fxEvent = PetEvent::Count;
    return;
  }
  const float p = (float)t / kFxMs;
  const int x = cx_;
  const int y = cy_ - 115 - (int)(p * 40);
  const int sz = (int)(10 + 10 * sinf(p * kPi));
  switch (a_.fxEvent) {
    case PetEvent::Feed:  // cookie
      g->fillCircle(x, y, sz + 6, kFood);
      g->fillCircle(x - sz / 3, y - sz / 4, 3, kMouthIn);
      g->fillCircle(x + sz / 3, y + sz / 5, 3, kMouthIn);
      break;
    case PetEvent::Pet:
      drawHeart(g, x, y, sz, kHappy);
      break;
    case PetEvent::Play: {  // bouncing ball
      const int by = y + (int)(fabsf(sinf(p * kPi * 3)) * -25);
      g->fillCircle(x, by, sz, kEnergy);
      g->fillArc(x, by, sz - 3, sz, 200, 260, kWhite);
      break;
    }
    default:  // sparkle
      for (int i = 0; i < 4; ++i) {
        const float a = p * 3 + i * kPi / 2;
        g->fillCircle(x + (int)(cosf(a) * sz * 2), y + (int)(sinf(a) * sz * 2), 4, kAccentYellow);
      }
      break;
  }
}

// ---- HUD --------------------------------------------------------------------------------
void UiRenderer::drawStatArc(lgfx::LGFXBase* g, float a0, float a1, uint8_t value,
                             uint16_t color, bool warn, uint32_t now) {
  const int r1 = UI_SAFE_RADIUS - 2;
  const int r0 = r1 - 9;
  // Arcs may extend past 360 deg (energy arc 320..400): split at 0 deg.
  auto seg = [&](float s0, float s1, uint16_t c) {
    if (s1 <= 360.0f) {
      g->fillArc(cx_, cy_, r0, r1, s0, s1, c);
    } else if (s0 >= 360.0f) {
      g->fillArc(cx_, cy_, r0, r1, s0 - 360.0f, s1 - 360.0f, c);
    } else {
      g->fillArc(cx_, cy_, r0, r1, s0, 360.0f, c);
      g->fillArc(cx_, cy_, r0, r1, 0.0f, s1 - 360.0f, c);
    }
  };
  seg(a0, a1, kTrack);
  if (warn && (now / 400) % 2) color = kWarn;
  if (value == 0) return;
  const float end = a0 + (a1 - a0) * (value / 100.0f);
  seg(a0, end, color);
  // Rounded cap at the fill end
  const float rad = end * kPi / 180.0f;
  const int rm = (r0 + r1) / 2;
  g->fillCircle(cx_ + (int)(cosf(rad) * rm), cy_ + (int)(sinf(rad) * rm), (r1 - r0) / 2, color);
}

void UiRenderer::drawHud(lgfx::LGFXBase* g, const PetState& s, uint32_t now) {
  const uint8_t food = 100 - s.hunger;  // arc shows "fullness": full arc = good
  drawStatArc(g, kFoodA0, kFoodA1, food, kFood, food < LOW_STAT_THRESHOLD, now);
  drawStatArc(g, kHappyA0, kHappyA1, s.happiness, kHappy, s.happiness < LOW_STAT_THRESHOLD, now);
  drawStatArc(g, kEnergyA0, kEnergyA1, s.energy, kEnergy, s.energy < LOW_STAT_THRESHOLD, now);

  // Tiny glyphs at each arc start
  const int rl = UI_SAFE_RADIUS - 24;
  auto at = [&](float deg, int& x, int& y) {
    const float r = deg * kPi / 180.0f;
    x = cx_ + (int)(cosf(r) * rl);
    y = cy_ + (int)(sinf(r) * rl);
  };
  int x, y;
  at(kFoodA0 + 6, x, y);
  g->fillCircle(x, y, 5, kFood);
  at(kHappyA0 + 6, x, y);
  drawHeart(g, x, y - 2, 5, kHappy);
  at(kEnergyA0 + 6, x, y);
  g->fillTriangle(x + 2, y - 7, x - 4, y + 1, x + 1, y + 1, kEnergy);  // bolt
  g->fillTriangle(x - 1, y - 1, x + 4, y - 1, x - 2, y + 7, kEnergy);
}

void UiRenderer::drawSpinner(lgfx::LGFXBase* g, uint32_t now) {
  const int r1 = UI_SAFE_RADIUS - 16;
  const int r0 = r1 - 4;
  const float a = fmodf(now * 0.36f, 360.0f);  // one turn per second
  for (int i = 0; i < 6; ++i) {
    const float aa = a - i * 12.0f;
    const uint8_t v = 255 - i * 40;
    const float s0 = fmodf(aa + 720.0f, 360.0f);
    const uint16_t c = rgb(v / 3, v * 3 / 4, v);
    if (s0 <= 350.0f) {
      g->fillArc(cx_, cy_, r0, r1, s0, s0 + 10.0f, c);
    } else {  // split across 0 deg
      g->fillArc(cx_, cy_, r0, r1, s0, 360.0f, c);
      g->fillArc(cx_, cy_, r0, r1, 0.0f, s0 - 350.0f, c);
    }
  }
}

void UiRenderer::drawStatus(lgfx::LGFXBase* g, const PetState& s, uint32_t now) {
  g->setTextDatum(lgfx::textdatum_t::middle_center);
  g->setFont(&fonts::FreeSans9pt7b);
  g->setTextSize(1);
  g->setTextColor(kDim);
  char buf[32];
  const uint32_t days = s.age_minutes / 1440;
  if (days > 0) snprintf(buf, sizeof(buf), PET_NAME " - day %lu", (unsigned long)days + 1);
  else snprintf(buf, sizeof(buf), PET_NAME " - %luh %02lum", (unsigned long)(s.age_minutes / 60),
                (unsigned long)(s.age_minutes % 60));
  g->drawString(buf, cx_, cy_ - 150);

  // Connection dot in the bottom gap between the energy and food arcs.
  uint16_t c = kDim;
  switch (s.net) {
    case NetStatus::Online: c = kOnline; break;
    case NetStatus::Backoff: c = kAmber; break;
    case NetStatus::Connecting: c = ((now / 300) % 2) ? kDim : kTrack; break;
    default: c = kTrack; break;
  }
  g->fillCircle(cx_, cy_ + UI_SAFE_RADIUS - 18, 5, c);
}

void UiRenderer::drawReply(lgfx::LGFXBase* g, const PetState& s, uint32_t now) {
  const uint32_t age = now - a_.replyShownMs;
  const size_t len = strlen(s.last_reply);
  size_t shown = min<size_t>(len, 1 + age * kTypeCharsPerSec / 1000);  // typewriter
  char buf[PET_REPLY_MAX + 1];
  memcpy(buf, s.last_reply, shown);
  buf[shown] = '\0';
  const uint16_t color = (s.thinking || age > kReplyFreshMs) ? kDim : kWhite;
  g->setFont(&fonts::FreeSans9pt7b);
  g->setTextSize(1);
  wrapText(g, buf, cy_ + 84, 22, 3, color);
}

// Greedy word wrap where every line gets the width of the circle chord at its
// own height, so text hugs the round panel without touching the bezel.
void UiRenderer::wrapText(lgfx::LGFXBase* g, const char* text, int topY, int lineH,
                          int maxLines, uint16_t color) {
  g->setTextColor(color);
  g->setTextDatum(lgfx::textdatum_t::middle_center);
  const int R = UI_SAFE_RADIUS - 12;
  const char* p = text;
  char line[PET_REPLY_MAX + 4];

  for (int ln = 0; ln < maxLines && *p; ++ln) {
    const int y = topY + ln * lineH;
    const int dy = max(abs(y - lineH / 2 - cy_), abs(y + lineH / 2 - cy_));
    const int maxW = dy < R ? (int)(2 * sqrtf((float)(R * R - dy * dy))) - 20 : 0;
    if (maxW <= 0) break;

    while (*p == ' ') ++p;
    size_t n = 0, lastBreak = 0;
    const char* q = p;
    while (*q) {
      line[n] = *q;
      line[n + 1] = '\0';
      if (g->textWidth(line) > maxW) break;
      if (*q == ' ') lastBreak = n;
      ++n;
      ++q;
    }
    if (*q && lastBreak > 0) n = lastBreak;  // break at the last space
    if (n == 0) n = 1;                        // pathological: 1 glyph per line
    line[n] = '\0';

    const bool last = (ln == maxLines - 1);
    if (last && p[n] != '\0') {  // overflow -> ellipsis
      while (n > 0 && g->textWidth((String(line) + "...").c_str()) > maxW) line[--n] = '\0';
      strcat(line, "...");
    }
    g->drawString(line, cx_, y);
    p += n;
  }
}
