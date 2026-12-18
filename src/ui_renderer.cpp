// -----------------------------------------------------------------------------
//  ui_renderer.cpp
//
//  Home layout (466x466 round panel, centre C = 233,233):
//
//            (wifi)  12:34  (batt)      <- status bar, baseline y 66
//                                       <- speech bubble during scenes
//              [ pixel-art dog ]        <- centre y 238, scale 4..6 by stage
//            Pepita  ♡  Lv.5            <- baseline y 372
//            ♥ ♥ ♥ ♥ ♡                  <- hearts, y 404
//               •  •  •  •  •           <- page dots, y 438
//
//  Background is pure black (AMOLED pixels off = power saving, the bezel edge
//  disappears); at night a few twinkling stars appear and brightness drops.
// -----------------------------------------------------------------------------
#include "ui_renderer.h"

#include <LittleFS.h>
#include <math.h>

#include "config.h"
#include "games.h"
#include "pet_art.h"
#include "ui_text.h"

using pa::rgb;

namespace {

constexpr uint16_t kBlack = 0x0000;
constexpr uint16_t kWhite = 0xFFFF;
constexpr uint16_t kDim = rgb(120, 112, 140);
constexpr uint16_t kFaint = rgb(45, 40, 58);
constexpr uint16_t kPink = rgb(255, 92, 154);
constexpr uint16_t kYellow = rgb(255, 210, 60);
constexpr uint16_t kGreen = rgb(69, 210, 107);
constexpr uint16_t kBlue = rgb(74, 168, 255);
constexpr uint16_t kPurple = rgb(155, 107, 255);
constexpr uint16_t kPurpleDark = rgb(52, 38, 86);
constexpr uint16_t kCard = rgb(38, 30, 58);
constexpr uint16_t kBubble = rgb(246, 240, 255);
constexpr uint16_t kBubbleText = rgb(40, 28, 64);
constexpr uint16_t kRed = rgb(240, 70, 70);
constexpr uint16_t kTomato = rgb(255, 99, 71);
constexpr uint16_t kOrange = rgb(255, 160, 40);

const lgfx::IFont* const kFontSmall = &fonts::FreeSans9pt7b;
const lgfx::IFont* const kFontSmallBold = &fonts::FreeSansBold9pt7b;
const lgfx::IFont* const kFontMed = &fonts::FreeSansBold12pt7b;
const lgfx::IFont* const kFontBig = &fonts::FreeSansBold18pt7b;
const lgfx::IFont* const kFontHuge = &fonts::FreeSansBold24pt7b;

constexpr float kPi = 3.14159265f;
constexpr uint32_t kBlinkMs = 150;
constexpr uint32_t kReplyFreshMs = 11000;
constexpr uint32_t kTypeCharsPerSec = 40;
constexpr uint32_t kConfettiMs = 3500;

constexpr int kDogCY = 238;
constexpr int kMenuR = 150;   // ring radius of the menu buttons
constexpr int kMenuBtnR = 40;

float frand() { return (float)esp_random() / (float)UINT32_MAX; }

struct MenuItem {
  pa::Icon icon;
  uint16_t color;
  const char* it;
  const char* en;
};
const MenuItem kMenu[kMenuItems] = {
    {pa::Icon::Bowl, rgb(230, 80, 70), "Pappa", "Food"},
    {pa::Icon::Ball, kYellow, "Gioco", "Play"},
    {pa::Icon::Tree, kGreen, "Passeggiata", "Walk"},
    {pa::Icon::Tub, kBlue, "Bagnetto", "Bath"},
    {pa::Icon::Heart, kPink, "Coccole", "Cuddles"},
    {pa::Icon::Trophy, kOrange, "Acchiappa", "Catch"},
    {pa::Icon::Bolt, kPurple, "Riflessi", "Reflex"},
    {pa::Icon::Gear, kDim, "Configura", "Setup"},
};

void menuPos(int i, int cx, int cy, int& x, int& y) {
  const float a = (-90 + i * (360.0f / kMenuItems)) * kPi / 180;
  x = cx + (int)(cosf(a) * kMenuR);
  y = cy + (int)(sinf(a) * kMenuR);
}

const char* trait(Stage st, bool it) {
  switch (st) {
    case Stage::Puppy: return it ? "Carattere: pasticciona e allegra" : "Clumsy and cheerful";
    case Stage::Young: return it ? "Carattere: curiosa e birichina" : "Curious and cheeky";
    case Stage::Adult: return it ? "Carattere: fedele e premurosa" : "Loyal and caring";
    default: return it ? "Carattere: saggia e fiera" : "Wise and proud";
  }
}

}  // namespace

// ============================================================================
bool UiRenderer::begin() {
  pa::begin();
  w_ = M5.Display.width();
  h_ = M5.Display.height();
  cx_ = w_ / 2;
  cy_ = h_ / 2;

  const bool panelHasFb = M5.getBoard() == m5::board_t::board_M5StopWatch;
  Serial.printf("[ui] display %dx%d, board %d, M5GFX framebuffer: %s\n", w_, h_,
                (int)M5.getBoard(), panelHasFb ? "yes" : "no");
  setSpriteMode(!panelHasFb);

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
    Serial.println(F("[ui] clips present but not enough PSRAM -> pixel art only"));
    for (bool& h : hasClip_) h = false;
  }
  a_.nextBlinkMs = millis() + 1500;
  return true;
}

bool UiRenderer::setSpriteMode(bool on) {
  if (on && !sprite_) {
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

// ---- Hit testing --------------------------------------------------------------------
int UiRenderer::menuItemAt(int x, int y) const {
  for (int i = 0; i < kMenuItems; ++i) {
    int bx, by;
    menuPos(i, cx_, cy_, bx, by);
    const int dx = x - bx, dy = y - by;
    if (dx * dx + dy * dy <= (kMenuBtnR + 12) * (kMenuBtnR + 12)) return i;
  }
  return -1;
}

int UiRenderer::noticeButtonAt(int x, int y) const {
  const int by = cy_ + 70;
  auto near = [&](int bx) { return (x - bx) * (x - bx) + (y - by) * (y - by) < 48 * 48; };
  if (near(cx_ - 65)) return 1;
  if (near(cx_ + 65)) return 0;
  return -1;
}

bool UiRenderer::dogAt(int x, int y, const PetState& s) const {
  const int half = 16 * dogScale(s) + 10;
  return abs(x - cx_) < half && abs(y - kDogCY) < half;
}

int UiRenderer::styleArrowAt(int x, int y) const {
  if (abs(y - 265) > 60) return 0;
  if (x < 120) return -1;
  if (x > w_ - 120) return 1;
  return 0;
}

bool UiRenderer::timerCenterAt(int x, int y) const {
  const int dx = x - cx_, dy = y - cy_;
  return dx * dx + dy * dy < 170 * 170;
}

const char* UiRenderer::menuLabel(int i, bool it) {
  if (i < 0 || i >= kMenuItems) return "";
  return it ? kMenu[i].it : kMenu[i].en;
}

int UiRenderer::dogScale(const PetState& s) const {
  switch (stageForLevel(levelForXp(s.xp))) {
    case Stage::Puppy: return 4;
    case Stage::Young: return 5;
    default: return 6;
  }
}

// ---- Animation state -------------------------------------------------------------------
void UiRenderer::updateAnim(const PetState& s, uint32_t now) {
  if ((int32_t)(now - a_.nextBlinkMs) >= 0) {
    a_.blinkStartMs = now;
    a_.nextBlinkMs = now + 2200 + (uint32_t)(frand() * 3500);
  }
  if (s.reply_seq != a_.replySeq) {
    a_.replySeq = s.reply_seq;
    a_.replyShownMs = now;
  }
  if (s.levelup_seq != a_.levelSeq) {
    const bool first = a_.levelSeq == 0 && frames_ == 0;
    a_.levelSeq = s.levelup_seq;
    if (!first) a_.confettiMs = now;
  }
  if (s.notice.seq != a_.noticeSeq) {
    a_.noticeSeq = s.notice.seq;
    a_.noticeShownMs = now;
  }
}

// ============================================================================
void UiRenderer::render(const PetState& s, const UiModel& m, uint32_t now) {
  const uint32_t t0 = micros();
  updateAnim(s, now);

  G* g = sprite_ ? static_cast<G*>(sprite_) : static_cast<G*>(&M5.Display);
  if (!sprite_) M5.Display.startWrite();
  g->fillScreen(kBlack);

  if ((int32_t)(testUntilMs_ - now) > 0) {
    drawTestPattern(g);
  } else if (m.ota >= 0) {
    drawOta(g, m);
  } else if (m.setupMode) {
    drawSetup(g, m);
  } else if (games::active()) {
    drawGame(g, s, m, now);
  } else if (m.voiceRecording || m.voiceWaiting) {
    drawVoice(g, m, now);
  } else if (m.menuOpen) {
    if (m.night) drawNightSky(g, now);
    drawMenu(g, m, now);
  } else {
    if (m.night) drawNightSky(g, now);
    const bool fresh = now - a_.replyShownMs < kReplyFreshMs && a_.replySeq != 0;
    const bool inScene = s.activity != Activity::None && s.activity != Activity::Talk;
    const bool talking = m.page == Page::Home && ((fresh && !inScene) || s.thinking);
    switch (m.page) {
      case Page::Home:
        if (talking) drawConversation(g, s, m, now);
        else drawHome(g, s, m, now);
        break;
      case Page::Needs: drawNeeds(g, s, m); break;
      case Page::Memory: drawMemory(g, s, m); break;
      case Page::Timer: drawTimer(g, m, now); break;
      case Page::Style: drawStyle(g, s, m, now); break;
      default: break;
    }
    if (!talking) drawPageDots(g, m);
    if (s.notice.kind != NoticeKind::None) drawNotice(g, s, now);
  }
  if (now - a_.confettiMs < kConfettiMs && a_.confettiMs) drawConfetti(g, now);
  drawToast(g, m, now);

  if (sprite_) sprite_->pushSprite(0, 0);
  else M5.Display.endWrite();
  lastFrameUs_ = micros() - t0;
  if (frames_++ == 0) Serial.printf("[ui] first frame drawn in %lu us\n", (unsigned long)lastFrameUs_);
}

// ---- Status bar: wifi, clock, battery ----------------------------------------------------
void UiRenderer::drawStatusBar(G* g, const UiModel& m, int y) {
  // Wi-Fi: three arcs, dim when offline.
  const int wx = cx_ - 92, wy = y + 2;
  const uint16_t wc = m.wifiOn ? kWhite : kFaint;
  for (int i = 0; i < 3; ++i) g->drawArc(wx, wy, 6 + i * 6, 4 + i * 6, 225, 315, wc);
  g->fillCircle(wx, wy - 1, 2, wc);
  if (!m.wifiOn) g->drawLine(wx - 12, wy - 18, wx + 12, wy + 2, kRed);

  // Day / night icon at the far left.
  if (m.night) pa::drawIcon(g, pa::Icon::Moon, cx_ - 128, y - 6, 18, kYellow);
  else if (m.timeValid) pa::drawIcon(g, pa::Icon::Sun, cx_ - 128, y - 6, 20, kYellow);

  // Clock
  g->setFont(kFontMed);
  char hm[6];
  if (m.timeValid) snprintf(hm, sizeof(hm), "%02u:%02u", m.hour, m.minute);
  else strcpy(hm, "--:--");
  txt::drawCentered(g, hm, cx_, y + 4, kWhite);

  // Battery
  const int bx = cx_ + 70, by = y - 11, bw = 34, bh = 16;
  g->drawRoundRect(bx, by, bw, bh, 3, kWhite);
  g->fillRect(bx + bw, by + 5, 3, 6, kWhite);
  if (m.battery >= 0) {
    const uint16_t bc = m.battery < 20 ? kRed : (m.charging ? kGreen : kWhite);
    g->fillRect(bx + 3, by + 3, (bw - 6) * m.battery / 100, bh - 6, bc);
  }
  if (m.charging) pa::drawIcon(g, pa::Icon::Bolt, bx + bw + 16, by + 8, 16, kYellow);
  if (m.muted) {
    g->setFont(kFontSmall);
    txt::draw(g, "x", bx + bw + 8, by + 13, kDim);
  }
}

void UiRenderer::drawNightSky(G* g, uint32_t now) {
  static const int16_t stars[][2] = {{120, 120}, {340, 105}, {80, 230}, {390, 210}, {150, 340},
                                     {330, 360}, {233, 95},  {60, 300}, {405, 300}, {270, 150}};
  for (int i = 0; i < 10; ++i) {
    const float tw = 0.5f + 0.5f * sinf(now / 700.0f + i * 1.7f);
    const uint8_t v = 60 + (uint8_t)(tw * 120);
    g->fillCircle(stars[i][0], stars[i][1], i % 3 == 0 ? 2 : 1, rgb(v, v, v + 20 > 255 ? 255 : v + 20));
  }
}

void UiRenderer::drawPageDots(G* g, const UiModel& m) {
  const int n = (int)Page::Count, gap = 16, y = 440;
  const int x0 = cx_ - (n - 1) * gap / 2;
  for (int i = 0; i < n; ++i) {
    if (i == (int)m.page) g->fillCircle(x0 + i * gap, y, 4, kWhite);
    else g->fillCircle(x0 + i * gap, y, 3, kFaint);
  }
}

void UiRenderer::drawNameLine(G* g, const PetState& s, const UiModel& m, int baseline) {
  g->setFont(kFontBig);
  char lv[12];
  snprintf(lv, sizeof(lv), "Lv.%u", levelForXp(s.xp));
  const int wName = txt::width(g, m.petName);
  g->setFont(kFontMed);
  const int wLv = txt::width(g, lv);
  const int heart = 26, gap = 12;
  const int total = wName + gap + heart + gap + wLv;
  int x = cx_ - total / 2;
  g->setFont(kFontBig);
  txt::draw(g, m.petName, x, baseline, kWhite);
  x += wName + gap;
  pa::drawHeart(g, x + heart / 2, baseline - 12, heart, kPink);
  x += heart + gap;
  g->setFont(kFontMed);
  txt::draw(g, lv, x, baseline, kYellow);
}

void UiRenderer::drawHearts(G* g, const PetState& s, int cy) {
  const int wb = wellbeing(s);           // 0..100 -> 0..5 hearts (halves rounded)
  const int full = (wb + 10) / 20;
  const int gap = 36, x0 = cx_ - 2 * gap;
  for (int i = 0; i < 5; ++i) {
    if (i < full) pa::drawHeart(g, x0 + i * gap, cy, 26, kPink);
    else pa::drawHeartOutline(g, x0 + i * gap, cy, 26, rgb(110, 50, 80));
  }
}

// ---- The dog with scenes ------------------------------------------------------------------
void UiRenderer::drawDogScene(G* g, const PetState& s, const UiModel& m, int cx, int cy, int sc,
                              uint32_t now, bool allowScene) {
  const bool crown = stageForLevel(levelForXp(s.xp)) == Stage::Champion;
  const uint32_t since = now - (s.activity_until_ms - ACTIVITY_SCENE_MS);
  const Activity act = allowScene ? s.activity : Activity::None;
  const int bob = (int)roundf(sinf(now / 450.0f) * 2);  // breathing

  // ---- Sleeping on the cushion (night, or napping) ----
  if (act == Activity::None && (s.asleep || (m.night && s.mood == Mood::Sleepy))) {
    const int w = 36 * sc, h = 18 * sc;
    pa::drawCushion(g, cx, cy + h / 2 - sc, w + 30, h / 2 + 34);
    pa::drawSprite(g, art::kSleep, cx - w / 2, cy - h / 2 + bob / 2, sc);
    g->setFont(kFontBig);
    const float t = (now % 2400) / 2400.0f;
    txt::draw(g, "z", cx + w / 2 - 30 + (int)(t * 20), cy - h / 2 - (int)(t * 40), kDim);
    g->setFont(kFontMed);
    const float t2 = ((now + 1200) % 2400) / 2400.0f;
    txt::draw(g, "Z", cx + w / 2 - 10 + (int)(t2 * 20), cy - h / 2 - 20 - (int)(t2 * 40), kWhite);
    return;
  }

  // ---- Walk: trees scrolling, red leash ----
  if (act == Activity::Walk || act == Activity::Play) {
    const bool walk = act == Activity::Walk;
    const int w = 36 * sc, h = 24 * sc;
    const int ground = cy + h / 2 - 2 * sc;
    if (walk) {
      const int span = 520;
      const int off = (int)((now / 6) % span);
      for (int i = 0; i < 3; ++i) {
        int tx = 470 - ((off + i * span / 3) % span);
        pa::drawTree(g, tx, ground, 110 + (i % 2) * 30);
      }
      g->drawFastHLine(cx - 200, ground + 1, 400, rgb(60, 120, 60));
    }
    const bool frame = (now / (walk ? 220 : 140)) & 1;
    const int hop = walk ? 0 : (int)(fabsf(sinf(now / 140.0f)) * -10);
    const int x = cx - w / 2, y = cy - h / 2 + hop;
    pa::drawSprite(g, frame ? art::kRun2 : art::kRun, x, y, sc);
    if (walk) {  // leash from the collar to the top right
      const int lx = x + 24 * sc, ly = y + 11 * sc;
      for (int t = 0; t < 3; ++t) g->drawLine(lx + t, ly, cx + 150 + t, cy - 150, kRed);
    } else {     // tennis ball bouncing ahead
      const float p = (since % 900) / 900.0f;
      const int bx = x + w + 10 + (int)(p * 30);
      const int byy = cy + h / 2 - 30 - (int)(fabsf(sinf(p * kPi * 2)) * 70);
      pa::drawTennisBall(g, min(bx, cx + 160), byy, 14);
    }
    return;
  }

  // ---- Sitting poses ----
  pa::Eyes eyes = pa::Eyes::Open;
  pa::Mouth mouth = pa::Mouth::Smile;
  switch (s.mood) {
    case Mood::Happy: eyes = pa::Eyes::Happy; mouth = pa::Mouth::Tongue; break;
    case Mood::Curious: eyes = pa::Eyes::Big; break;
    case Mood::Hungry: eyes = pa::Eyes::Sad; mouth = pa::Mouth::Open; break;
    case Mood::Sleepy: eyes = pa::Eyes::Closed; mouth = (now / 3000) % 4 == 0 ? pa::Mouth::Open : pa::Mouth::Flat; break;
    case Mood::Alert: eyes = pa::Eyes::Big; mouth = pa::Mouth::Open; break;
    default: break;
  }
  if (act == Activity::Eat) {
    eyes = pa::Eyes::Happy;
    mouth = (now / 250) & 1 ? pa::Mouth::Open : pa::Mouth::Flat;
  } else if (act == Activity::Bath) {
    eyes = (now / 900) & 1 ? pa::Eyes::Happy : pa::Eyes::Closed;
    mouth = pa::Mouth::Smile;
  } else if (act == Activity::Talk) {
    mouth = (now / 180) & 1 ? pa::Mouth::Open : pa::Mouth::Smile;
  }
  if (eyes == pa::Eyes::Open && now - a_.blinkStartMs < kBlinkMs) eyes = pa::Eyes::Closed;

  const int size = 32 * sc;
  const int x = cx - size / 2, y = cy - size / 2 + bob;
  pa::drawSitting(g, x, y, sc, eyes, mouth, m.accessory, crown);

  // ---- Scene props in front / around ----
  if (act == Activity::Eat) {
    pa::drawIcon(g, pa::Icon::Bowl, cx, y + size - 4, 15 * sc, kRed);
  } else if (act == Activity::Bath) {
    const int tubTop = y + size * 5 / 8;
    g->fillRoundRect(cx - size / 2 - 20, tubTop, size + 40, size * 3 / 8 + 14, 18, rgb(200, 205, 215));
    g->fillRect(cx - size / 2 - 26, tubTop - 4, size + 52, 12, rgb(235, 238, 245));
    for (int i = 0; i < 7; ++i) {  // bubbles rising
      const float t = ((now + i * 377) % 2000) / 2000.0f;
      const int bx = cx - size / 2 + (i * 53) % (size + 10);
      const int byy = tubTop - (int)(t * 120);
      g->drawCircle(bx, byy, 5 + i % 3 * 3, rgb(190, 225, 255));
    }
    g->fillCircle(cx - size / 3, tubTop + 2, 12, kWhite);
    g->fillCircle(cx + size / 4, tubTop - 2, 15, kWhite);
    g->fillCircle(cx, tubTop + 4, 10, kWhite);
  } else if (act == Activity::None) {
    if (s.mood == Mood::Happy) {  // yellow sparkle lines around the head
      const float ph = (now % 1200) / 1200.0f;
      const int len = 10 + (int)(ph * 8);
      for (int i = 0; i < 6; ++i) {
        const float ang = (-150 + i * 24 + (i > 2 ? 72 : 0)) * kPi / 180;
        const int r0 = size / 2 + 6;
        for (int t = 0; t < 3; ++t) {
          g->drawLine(cx + (int)(cosf(ang) * r0) + t, cy - size / 6 + (int)(sinf(ang) * r0),
                      cx + (int)(cosf(ang) * (r0 + len)) + t, cy - size / 6 + (int)(sinf(ang) * (r0 + len)),
                      kYellow);
        }
      }
    } else if (s.mood == Mood::Hungry) {  // thought bubble with a bowl
      const int tx = cx + size / 2 + 10, ty = y + 6;
      g->fillCircle(cx + size / 2 - 14, y + size / 4, 6, kWhite);
      g->fillCircle(cx + size / 2 - 2, y + size / 8, 9, kWhite);
      g->fillEllipse(tx + 18, ty - 22, 44, 32, kWhite);
      pa::drawIcon(g, pa::Icon::Bowl, tx + 18, ty - 20, 46, kRed);
    } else if (s.mood == Mood::Curious || s.mood == Mood::Alert) {
      g->setFont(kFontHuge);
      txt::draw(g, s.mood == Mood::Curious ? "?" : "!", cx + size / 2, y + 30, kYellow);
    } else if (s.mood == Mood::Sleepy) {
      g->setFont(kFontMed);
      txt::draw(g, "z", cx + size / 2, y + 20 - (int)((now % 2000) / 100), kDim);
    }
  }
}

// ---- Screens ---------------------------------------------------------------------------------
void UiRenderer::drawHome(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  drawStatusBar(g, m, 62);
  const bool scene = s.activity != Activity::None && s.activity != Activity::Talk;
  if (!scene && drawClipIfAny(g, s.mood, now)) {
    // MJPEG clip replaces the pixel-art dog
  } else {
    drawDogScene(g, s, m, cx_, kDogCY, dogScale(s), now, true);
  }
  if (scene && now - a_.replyShownMs < kReplyFreshMs) {
    drawBubble(g, s.last_reply, 84, 2, a_.replyShownMs, now, true);
  }
  drawNameLine(g, s, m, 375);
  drawHearts(g, s, 404);
}

void UiRenderer::drawConversation(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  int top = 62;
  if (s.last_said[0] && now - a_.replyShownMs < kReplyFreshMs + 2000) {
    g->setFont(kFontSmall);
    char said[PET_SAID_BYTES + 8];
    snprintf(said, sizeof(said), "%s %s", m.italian ? "Tu:" : "You:", s.last_said);
    txt::wrap(g, said, cx_, cy_, 215, top + 8, 20, 2, kDim);
    top += 30;
  }
  if (s.thinking) {
    drawThinkingDots(g, cx_, top + 50, now);
  } else {
    drawBubble(g, s.last_reply, top + 8, 4, a_.replyShownMs, now, false);
  }
  pa::Eyes e = s.thinking ? pa::Eyes::Big : pa::Eyes::Happy;
  const bool typing = !s.thinking && (now - a_.replyShownMs) * kTypeCharsPerSec / 1000 < strlen(s.last_reply);
  const int sc = 4, size = 32 * sc, cy = 300;
  pa::drawSitting(g, cx_ - size / 2, cy - size / 2, sc, e,
                  typing && ((now / 160) & 1) ? pa::Mouth::Open : pa::Mouth::Smile, m.accessory,
                  stageForLevel(levelForXp(s.xp)) == Stage::Champion);
  drawWaveform(g, 400, typing ? 0.5f + 0.5f * sinf(now / 90.0f) : 0.05f, typing || s.thinking, now);
}

void UiRenderer::bar(G* g, int x, int y, int w, int h, uint8_t v, uint16_t c) {
  g->fillRoundRect(x, y, w, h, h / 2, kFaint);
  const int fw = max(h, w * v / 100);
  if (v > 0) g->fillRoundRect(x, y, fw, h, h / 2, c);
}

void UiRenderer::drawNeeds(G* g, const PetState& s, const UiModel& m) {
  g->setFont(kFontMed);
  txt::drawCentered(g, m.italian ? "Stato e bisogni" : "Needs", cx_, 100, kWhite);
  struct Row {
    pa::Icon icon;
    const char* it;
    const char* en;
    uint8_t v;
    uint16_t c;
  } rows[] = {
      {pa::Icon::Heart, "Felicità", "Happiness", s.happiness, kPink},
      {pa::Icon::Bowl, "Sazietà", "Fullness", (uint8_t)(100 - s.hunger), kYellow},
      {pa::Icon::Bolt, "Energia", "Energy", s.energy, kGreen},
      {pa::Icon::Tub, "Igiene", "Hygiene", s.hygiene, kBlue},
  };
  for (int i = 0; i < 4; ++i) {
    const int y = 148 + i * 58;
    pa::drawIcon(g, rows[i].icon, 88, y + 4, 30, rows[i].c);
    g->setFont(kFontSmallBold);
    txt::draw(g, m.italian ? rows[i].it : rows[i].en, 120, y - 2, kWhite);
    char pct[6];
    snprintf(pct, sizeof(pct), "%u%%", rows[i].v);
    g->setFont(kFontSmall);
    txt::draw(g, pct, 340, y - 2, rows[i].v < LOW_STAT_THRESHOLD ? kRed : kDim);
    bar(g, 120, y + 6, 260, 14, rows[i].v, rows[i].c);
  }
  // Level + XP
  const uint8_t lvl = levelForXp(s.xp);
  const uint32_t a = xpForLevel(lvl), b = xpForLevel(lvl + 1);
  char line[40];
  snprintf(line, sizeof(line), "Lv.%u  %s", lvl, stageName(stageForLevel(lvl), m.italian));
  g->setFont(kFontMed);
  txt::drawCentered(g, line, cx_, 392, kYellow);
  bar(g, cx_ - 90, 402, 180, 8, (uint8_t)((s.xp - a) * 100 / max<uint32_t>(1, b - a)), kYellow);
}

void UiRenderer::drawMemory(G* g, const PetState& s, const UiModel& m) {
  g->setFont(kFontMed);
  txt::drawCentered(g, m.italian ? "Memoria e personalità" : "Memory", cx_, 100, kWhite);
  g->setFont(kFontSmallBold);
  txt::draw(g, m.italian ? "Ricorda:" : "Remembers:", 75, 145, kPurple);
  g->setFont(kFontSmall);
  if (s.fact_count == 0) {
    txt::wrap(g, m.italian ? "Ancora niente... tieni premuto A e parlami di te!"
                           : "Nothing yet... hold A and tell me about you!",
              cx_, cy_, 200, 190, 26, 3, kDim);
  }
  for (uint8_t i = 0; i < s.fact_count && i < MAX_FACTS; ++i) {
    const int y = 185 + i * 40;
    pa::drawHeart(g, 72, y - 6, 16, kPink);
    txt::draw(g, s.facts[i], 92, y, kWhite);
  }
  g->setFont(kFontSmall);
  txt::drawCentered(g, trait(stageForLevel(levelForXp(s.xp)), m.italian), cx_, 370, kYellow);
  if (s.best_catch || s.best_reflex_ms) {
    char rec[48];
    snprintf(rec, sizeof(rec), m.italian ? "Record: %u palline, %u ms" : "Best: %u balls, %u ms",
             s.best_catch, s.best_reflex_ms);
    txt::drawCentered(g, rec, cx_, 400, kDim);
  }
}

void UiRenderer::drawTimer(G* g, const UiModel& m, uint32_t now) {
  const bool on = m.pomo != companion::Pomo::Off;
  const bool work = m.pomo == companion::Pomo::Work;
  const uint16_t c = work ? kTomato : kGreen;
  const float frac = on ? (float)m.pomoRemainS / (float)max<uint32_t>(1, m.pomoTotalS) : 1.0f;
  g->fillArc(cx_, cy_, 175, 160, 0, 360, kFaint);
  if (on) g->fillArc(cx_, cy_, 175, 160, -90, -90 + 360 * frac, c);
  g->setFont(kFontMed);
  txt::drawCentered(g, !on ? "Pomodoro" : (work ? (m.italian ? "Concentrazione" : "Focus")
                                                : (m.italian ? "Pausa" : "Break")),
                    cx_, 150, on ? c : kWhite);
  char t[8];
  const uint32_t r = on ? m.pomoRemainS : 0;
  if (on) snprintf(t, sizeof(t), "%02lu:%02lu", (unsigned long)(r / 60), (unsigned long)(r % 60));
  else strcpy(t, "--:--");
  g->setFont(kFontHuge);
  g->setTextSize(1.6f);
  txt::drawCentered(g, t, cx_, cy_ + 28, kWhite);
  g->setTextSize(1);
  g->setFont(kFontSmall);
  txt::drawCentered(g, on ? (m.italian ? "Tocca per fermare" : "Tap to stop")
                          : (m.italian ? "Tocca per iniziare" : "Tap to start"),
                    cx_, 300, kDim);
  for (uint8_t i = 0; i < m.pomoDone && i < 8; ++i) {  // tomatoes done today
    const int x = cx_ - (min<int>(m.pomoDone, 8) - 1) * 14 + i * 28;
    g->fillCircle(x, 335, 9, kTomato);
    g->fillRect(x - 2, 323, 4, 5, kGreen);
  }
  (void)now;
}

void UiRenderer::drawStyle(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  g->setFont(kFontMed);
  txt::drawCentered(g, m.italian ? "Crescita e stile" : "Growth & style", cx_, 100, kWhite);
  // Growth strip: puppy, young, adult, champion; current stage highlighted.
  const Stage cur = stageForLevel(levelForXp(s.xp));
  const int scales[4] = {1, 1, 2, 2};
  const int xs[4] = {cx_ - 105, cx_ - 50, cx_ + 15, cx_ + 90};
  for (int i = 0; i < 4; ++i) {
    const int sz = 32 * scales[i];
    const int y = 150 - sz / 2;
    if (i == (int)cur) g->drawRoundRect(xs[i] - sz / 2 - 6, y - 8, sz + 12, sz + 12, 8, kYellow);
    pa::drawSitting(g, xs[i] - sz / 2, y, scales[i], pa::Eyes::Open, pa::Mouth::Smile, 0, i == 3);
  }
  // Accessory preview
  const uint8_t a = m.styleSel;
  const uint8_t need = accessoryUnlockLevel(a);
  const bool unlocked = levelForXp(s.xp) >= need;
  const int sc = 4, size = 32 * sc;
  pa::drawSitting(g, cx_ - size / 2, 265 - size / 2, sc, pa::Eyes::Happy, pa::Mouth::Smile, a,
                  cur == Stage::Champion);
  if (!unlocked) {
    pa::drawIcon(g, pa::Icon::Lock, cx_ + 60, 300, 36, kDim);
  }
  // Arrows
  g->fillTriangle(80, 265, 104, 245, 104, 285, kDim);
  g->fillTriangle(w_ - 80, 265, w_ - 104, 245, w_ - 104, 285, kDim);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, accessoryName(a), cx_, 370, unlocked ? kWhite : kDim);
  g->setFont(kFontSmall);
  char info[40];
  if (!unlocked) snprintf(info, sizeof(info), m.italian ? "Si sblocca al Lv.%u" : "Unlocks at Lv.%u", need);
  else if (a == m.accessory) strcpy(info, m.italian ? "Indossato" : "Equipped");
  else strcpy(info, m.italian ? "Tocca il cane per indossarlo" : "Tap the dog to wear it");
  txt::drawCentered(g, info, cx_, 398, a == m.accessory && unlocked ? kGreen : kDim);
  (void)now;
}

void UiRenderer::drawMenu(G* g, const UiModel& m, uint32_t now) {
  for (int i = 0; i < kMenuItems; ++i) {
    int x, y;
    menuPos(i, cx_, cy_, x, y);
    g->fillCircle(x, y, kMenuBtnR, kCard);
    g->drawCircle(x, y, kMenuBtnR, kMenu[i].color);
    pa::drawIcon(g, kMenu[i].icon, x, y, 40, kMenu[i].color);
  }
  g->setFont(kFontMed);
  txt::drawCentered(g, m.italian ? "Cosa facciamo?" : "What shall we do?", cx_, cy_ - 4, kWhite);
  g->setFont(kFontSmall);
  txt::drawCentered(g, m.italian ? "B: chiudi" : "B: close", cx_, cy_ + 24, kDim);
  (void)now;
}

void UiRenderer::drawNotice(G* g, const PetState& s, uint32_t now) {
  const Notice& n = s.notice;
  const bool ask = n.kind == NoticeKind::Ask;
  // Slide-in from the bottom.
  const uint32_t age = now - a_.noticeShownMs;
  const int off = age < 250 ? (int)((250 - age) * 0.8f) : 0;
  const int x0 = cx_ - 165, y0 = cy_ - 115 + off, w = 330, h = ask ? 272 : 200;
  g->fillRoundRect(x0, y0, w, h, 28, kCard);
  g->drawRoundRect(x0, y0, w, h, 28, kPurple);
  const float swing = sinf(now / 120.0f) * (age < 1500 ? 1.0f : 0.0f);
  pa::Icon icon = pa::Icon::Bell;
  uint16_t ic = kYellow;
  switch (n.wish) {
    case Wish::Walk: icon = pa::Icon::Tree; ic = kGreen; break;
    case Wish::Play: icon = pa::Icon::Ball; break;
    case Wish::Food: icon = pa::Icon::Bowl; ic = kRed; break;
    case Wish::Bath: icon = pa::Icon::Tub; ic = kBlue; break;
    case Wish::Sleep: icon = pa::Icon::Moon; break;
    default: if (n.kind == NoticeKind::Info) { icon = pa::Icon::Star; } break;
  }
  pa::drawIcon(g, icon, cx_ + (int)(swing * 6), y0 + 44, 48, ic);
  g->setFont(kFontMed);
  txt::wrap(g, n.text, cx_, cy_, 200, y0 + 104, 30, 2, kWhite);
  if (ask) {
    const int by = cy_ + 70 + off;
    g->fillCircle(cx_ - 65, by, 36, kGreen);
    pa::drawIcon(g, pa::Icon::Check, cx_ - 65, by, 40, kWhite);
    g->fillCircle(cx_ + 65, by, 36, kRed);
    pa::drawIcon(g, pa::Icon::Cross, cx_ + 65, by, 36, kWhite);
  } else {
    g->setFont(kFontSmall);
    txt::drawCentered(g, "OK", cx_, y0 + h - 24, kDim);
  }
}

void UiRenderer::drawVoice(G* g, const UiModel& m, uint32_t now) {
  if (m.voiceRecording) {
    g->fillArc(cx_, cy_, 222, 212, -90, -90 + 360 * m.voiceProgress, kPurple);
    const int pulse = (int)(m.voiceLevel * 18);
    g->fillCircle(cx_, 185, 62 + pulse, kPurpleDark);
    g->fillCircle(cx_, 185, 54, kPurple);
    pa::drawIcon(g, pa::Icon::Mic, cx_, 185, 60, kWhite);
    g->setFont(kFontMed);
    txt::drawCentered(g, m.italian ? "Ti ascolto..." : "Listening...", cx_, 300, kWhite);
    g->setFont(kFontSmall);
    txt::drawCentered(g, m.italian ? "rilascia A per inviare" : "release A to send", cx_, 328, kDim);
    drawWaveform(g, 385, m.voiceLevel, true, now);
  } else {
    pa::drawIcon(g, pa::Icon::Mic, cx_, 185, 60, kDim);
    g->setFont(kFontMed);
    txt::drawCentered(g, m.italian ? "Ci penso..." : "Thinking...", cx_, 300, kWhite);
    drawThinkingDots(g, cx_, 350, now);
  }
}

void UiRenderer::drawGame(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  g->setFont(kFontMed);
  if (v.phase == games::Phase::Intro) {
    txt::drawCentered(g, games::name(v.kind), cx_, 150, kYellow);
    g->setFont(kFontSmall);
    txt::wrap(g, v.kind == games::Kind::Catch
                     ? (m.italian ? "Trascina il dito per prendere le palline!" : "Drag to catch the balls!")
                     : (m.italian ? "Tocca appena vedi la pallina!" : "Tap as soon as the ball shows!"),
              cx_, cy_, 200, 190, 24, 2, kWhite);
    pa::drawSitting(g, cx_ - 64, 250, 4, pa::Eyes::Big, pa::Mouth::Tongue, m.accessory, false);
    return;
  }
  if (v.phase == games::Phase::Result) {
    txt::drawCentered(g, m.italian ? "Fine!" : "Done!", cx_, 120, kYellow);
    char line[40];
    if (v.kind == games::Kind::Catch) snprintf(line, sizeof(line), m.italian ? "%d palline!" : "%d balls!", v.score);
    else snprintf(line, sizeof(line), "%d ms", v.score);
    g->setFont(kFontHuge);
    txt::drawCentered(g, line, cx_, 190, kWhite);
    if (v.record) {
      g->setFont(kFontMed);
      txt::drawCentered(g, m.italian ? "Nuovo record!" : "New record!", cx_, 230, kPink);
    }
    pa::drawSitting(g, cx_ - 64, 255, 4, pa::Eyes::Happy, pa::Mouth::Tongue, m.accessory, false);
    g->setFont(kFontSmall);
    txt::drawCentered(g, m.italian ? "tocca per uscire" : "tap to exit", cx_, 415, kDim);
    return;
  }
  if (v.kind == games::Kind::Catch) {
    const uint32_t left = games::kCatchMs - min<uint32_t>(games::kCatchMs, now - v.phaseStartMs);
    g->fillArc(cx_, cy_, 228, 220, -90, -90 + 360.0f * left / games::kCatchMs, kYellow);
    char sc[8];
    snprintf(sc, sizeof(sc), "%d", v.caught);
    g->setFont(kFontBig);
    txt::drawCentered(g, sc, cx_, 70, kWhite);
    for (const auto& b : v.balls) {
      if (b.active) pa::drawTennisBall(g, (int)b.x, (int)b.y, 13);
    }
    const bool frame = (now / 140) & 1;
    const int sc3 = 3, w = 36 * sc3, h = 24 * sc3;
    static float lastX = cx_;
    const bool left2 = v.dogX < lastX - 0.5f;
    lastX = v.dogX;
    pa::drawSprite(g, frame ? art::kRun2 : art::kRun, (int)v.dogX - w / 2, 330 - h / 2 + 8, sc3, left2);
    if (now - v.lastHitMs < 300) {
      g->setFont(kFontMed);
      txt::drawCentered(g, "+1", (int)v.dogX, 290, kGreen);
    }
    return;
  }
  // Reflex
  char rd[24];
  snprintf(rd, sizeof(rd), m.italian ? "Round %d/%d" : "Round %d/%d", min(v.round + 1, games::kReflexRounds),
           games::kReflexRounds);
  g->setFont(kFontSmall);
  txt::drawCentered(g, rd, cx_, 80, kDim);
  if (v.ballShown) {
    pa::drawTennisBall(g, cx_, 190, 50);
    g->setFont(kFontHuge);
    txt::drawCentered(g, m.italian ? "ORA!" : "NOW!", cx_, 300, kYellow);
  } else {
    g->setFont(kFontMed);
    txt::drawCentered(g, v.falseStart ? (m.italian ? "Troppo presto!" : "Too early!")
                                      : (m.italian ? "Aspetta..." : "Wait..."),
                      cx_, 190, v.falseStart ? kRed : kWhite);
    pa::drawSitting(g, cx_ - 64, 225, 4, pa::Eyes::Big, pa::Mouth::Smile, m.accessory, false);
  }
  if (v.lastMs) {
    char last[24];
    snprintf(last, sizeof(last), "%lu ms", (unsigned long)v.lastMs);
    g->setFont(kFontMed);
    txt::drawCentered(g, last, cx_, 410, kGreen);
  }
  (void)s;
}

void UiRenderer::drawSetup(G* g, const UiModel& m) {
  g->setFont(kFontMed);
  txt::drawCentered(g, m.italian ? "Configurazione" : "Setup", cx_, 78, kWhite);
  char qr[80];
  snprintf(qr, sizeof(qr), "WIFI:T:WPA;S:%s;P:%s;;", m.apSsid, m.apPass);
  const int qs = 180;
  g->fillRoundRect(cx_ - qs / 2 - 10, 92, qs + 20, qs + 20, 10, kWhite);
  g->qrcode(qr, cx_ - qs / 2, 102, qs, 3);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, m.apSsid, cx_, 320, kYellow);
  char pw[32];
  snprintf(pw, sizeof(pw), "Password: %s", m.apPass);
  txt::drawCentered(g, pw, cx_, 346, kWhite);
  g->setFont(kFontSmall);
  txt::drawCentered(g, m.italian ? "Inquadra il QR, poi apri" : "Scan the QR, then open", cx_, 378, kDim);
  txt::drawCentered(g, "http://192.168.4.1", cx_, 400, kDim);
}

void UiRenderer::drawOta(G* g, const UiModel& m) {
  g->fillArc(cx_, cy_, 175, 160, 0, 360, kFaint);
  g->fillArc(cx_, cy_, 175, 160, -90, -90 + 3.6f * m.ota, kPurple);
  g->setFont(kFontMed);
  txt::drawCentered(g, m.italian ? "Aggiornamento" : "Updating", cx_, cy_ - 30, kWhite);
  char p[8];
  snprintf(p, sizeof(p), "%d%%", m.ota);
  g->setFont(kFontHuge);
  txt::drawCentered(g, p, cx_, cy_ + 30, kWhite);
}

void UiRenderer::drawToast(G* g, const UiModel& m, uint32_t now) {
  if (!m.toast[0] || (int32_t)(m.toastUntilMs - now) <= 0) return;
  g->setFont(kFontSmallBold);
  const int w = min(320, txt::width(g, m.toast) + 30);
  g->fillRoundRect(cx_ - w / 2, 330, w, 36, 18, kPurpleDark);
  txt::drawCentered(g, m.toast, cx_, 354, kWhite);
}

// ---- Pieces ------------------------------------------------------------------------------
void UiRenderer::drawBubble(G* g, const char* text, int topY, int maxLines, uint32_t shownMs,
                            uint32_t now, bool small) {
  g->setFont(small ? kFontSmallBold : kFontMed);
  const int lineH = small ? 22 : 30;
  const size_t chars = (now - shownMs) * kTypeCharsPerSec / 1000;
  const int r = 205;
  const int lines = txt::wrap(g, text, cx_, cy_, r - 18, topY + lineH, lineH, maxLines, 0, 9999, false);
  if (lines == 0) return;
  const int h = lines * lineH + (small ? 18 : 22);
  const int dy = abs(topY + h / 2 - cy_);
  const int w = min(2 * (int)sqrtf((float)(r * r - dy * dy)), 380);
  g->fillRoundRect(cx_ - w / 2, topY, w, h, 18, kBubble);
  g->fillTriangle(cx_ - 14, topY + h - 1, cx_ + 14, topY + h - 1, cx_ + 4, topY + h + 16, kBubble);
  txt::wrap(g, text, cx_, cy_, r - 18, topY + lineH - (small ? 2 : 0) + 4, lineH, maxLines,
            kBubbleText, chars);
}

void UiRenderer::drawWaveform(G* g, int cy, float level, bool active, uint32_t now) {
  if (now - a_.lastWaveMs > 60) {
    a_.lastWaveMs = now;
    a_.wave[a_.waveHead] = active ? max(0.08f, min(1.0f, level * (0.6f + frand() * 0.8f))) : 0.06f;
    a_.waveHead = (a_.waveHead + 1) % 24;
  }
  const int n = 24, bw = 6, gap = 5;
  const int x0 = cx_ - (n * (bw + gap) - gap) / 2;
  for (int i = 0; i < n; ++i) {
    // Mirror the history from the centre outwards, newest in the middle.
    const int d = abs(i - n / 2);
    const float v = a_.wave[(a_.waveHead + 24 - 1 - d) % 24];
    const int h = 4 + (int)(v * 46);
    g->fillRoundRect(x0 + i * (bw + gap), cy - h / 2, bw, h, 3, active ? kPurple : kFaint);
  }
}

void UiRenderer::drawThinkingDots(G* g, int cx, int cy, uint32_t now) {
  for (int i = 0; i < 3; ++i) {
    const float ph = sinf(now / 200.0f - i * 0.9f);
    g->fillCircle(cx - 30 + i * 30, cy - (int)(ph * 8), 9, ph > 0 ? kPurple : kPurpleDark);
  }
}

void UiRenderer::drawConfetti(G* g, uint32_t now) {
  static const uint16_t cols[] = {kPink, kYellow, kGreen, kBlue, kPurple, kOrange};
  const float t = (now - a_.confettiMs) / 1000.0f;
  for (int i = 0; i < 40; ++i) {
    const uint32_t h = (uint32_t)i * 2654435761u;
    const int x = 40 + (int)(h % 386) + (int)(sinf(t * 3 + i) * 12);
    const int y = -20 + (int)(t * (120 + (h >> 8) % 140)) + (int)((h >> 16) % 80);
    if (y > h_) continue;
    g->fillRect(x, y, 7, 7, cols[i % 6]);
  }
}

bool UiRenderer::drawClipIfAny(G* g, Mood mood, uint32_t now) {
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
    if ((int32_t)(now - nextClipFrameMs_) > 500) nextClipFrameMs_ = now;
    if (!player_.drawNextFrame(clipSprite_, CLIP_MAX_SIZE / 2, CLIP_MAX_SIZE / 2)) {
      hasClip_[m] = false;
      clipMood_ = -1;
      return false;
    }
  }
  // Clip area: centred on the dog, scaled to leave room for name and hearts.
  const int x = cx_ - CLIP_MAX_SIZE / 2, y = kDogCY - CLIP_MAX_SIZE / 2;
  (void)g;
  if (sprite_) clipSprite_->pushSprite(sprite_, x, max(80, y));
  else clipSprite_->pushSprite(&M5.Display, x, max(80, y));
  return true;
}

void UiRenderer::drawTestPattern(G* g) {
  static constexpr uint16_t bars[] = {kWhite, rgb(255, 255, 0), rgb(0, 255, 255), rgb(0, 255, 0),
                                      rgb(255, 0, 255), rgb(255, 0, 0), rgb(0, 0, 255), kDim};
  const int bw = (w_ + 7) / 8;
  for (int i = 0; i < 8; ++i) g->fillRect(i * bw, 0, bw, h_, bars[i]);
  g->fillCircle(cx_, cy_, 90, kBlack);
  g->drawCircle(cx_, cy_, UI_SAFE_RADIUS, kWhite);
  g->drawCircle(cx_, cy_, min(w_, h_) / 2 - 1, kRed);
  g->setFont(kFontMed);
  char buf[24];
  snprintf(buf, sizeof(buf), "%dx%d", w_, h_);
  txt::drawCentered(g, "TEST", cx_, cy_ - 6, kWhite);
  txt::drawCentered(g, buf, cx_, cy_ + 26, kWhite);
}
