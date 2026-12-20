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

#include "avatar.h"
#include "config.h"
#include "games.h"
#include "intents.h"
#include "pet_art.h"
#include "progress.h"
#include "settings.h"
#include "ui_style.h"
#include "ui_text.h"

using pa::rgb;
using namespace uistyle;

namespace {

constexpr int kMenuR = 158;   // ring radius of the menu buttons
constexpr int kMenuBtnR = 38;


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
    {pa::Icon::Gamepad, kPurple, "Sala giochi", "Arcade"},
    {pa::Icon::Bag, kOrange, "Negozio", "Shop"},
    {pa::Icon::Trophy, kYellow, "Sfide", "Challenges"},
    {pa::Icon::Medic, kRed, "Veterinario", "Vet"},
    {pa::Icon::Sunrise, kOrange, "Buongiorno", "Briefing"},
    {pa::Icon::Moon, rgb(150, 160, 255), "Relax", "Relax"},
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
  // The realistic avatar blends into a frame buffer we can read: it needs the
  // canvas (sprite) mode even on panels that keep their own framebuffer.
  // The canvas comes first (it is what the user sees); the avatar layers only
  // if there is PSRAM left, otherwise the panel goes back to direct drawing.
  setSpriteMode(true);
  const bool avatarOk = sprite_ && av::begin();
  if (!avatarOk) {
    Serial.println(F("[ui] realistic avatar unavailable -> pixel art"));
    if (panelHasFb) setSpriteMode(false);
  }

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
  const int by = cy_ + 80;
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

void UiRenderer::yawn(uint32_t now) {
  a_.quirk = Quirk::Yawn;
  a_.quirkStartMs = now;
}

// ---- Animation state -------------------------------------------------------------------
void UiRenderer::updateAnim(const PetState& s, const UiModel& m, uint32_t now) {
  // Idle quirks: a sneeze, a scratch, chasing the tail, a yawn.
  if (a_.nextQuirkMs == 0) a_.nextQuirkMs = now + 20000;
  if (a_.quirk != Quirk::None && now - a_.quirkStartMs > 2600) a_.quirk = Quirk::None;
  if ((int32_t)(now - a_.nextQuirkMs) >= 0) {
    a_.nextQuirkMs = now + 25000 + (uint32_t)(frand() * 35000);
    const bool idle = m.page == Page::Home && m.overlay == Overlay::None && !m.menuOpen &&
                      s.activity == Activity::None && !s.asleep && !s.thinking && !m.night &&
                      s.notice.kind == NoticeKind::None && now - a_.replyShownMs > kReplyFreshMs;
    if (idle) {
      static const Quirk kQ[] = {Quirk::Sneeze, Quirk::Scratch, Quirk::ChaseTail, Quirk::Yawn};
      a_.quirk = s.mood == Mood::Sleepy ? Quirk::Yawn : kQ[esp_random() % 4];
      a_.quirkStartMs = now;
    }
  }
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
  updateAnim(s, m, now);
  refreshCache(now);

  G* g = sprite_ ? static_cast<G*>(sprite_) : static_cast<G*>(&M5.Display);
  if (!sprite_) M5.Display.startWrite();
  g->fillScreen(kBlack);
  av::setTarget(sprite_ ? (uint16_t*)sprite_->getBuffer() : nullptr, w_, h_);
  av::setLight(av::neutralLight());
  pa::setRealistic(!m.pixelArt);
  eventHat_ = m.eventHat;
  const bool home = m.page == Page::Home && m.overlay == Overlay::None && !m.menuOpen && !games::active();
  parX_ = home ? m.tiltX : 0;
  parY_ = home ? m.tiltY : 0;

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
  } else if (m.watchFace) {
    drawWatchFace(g, s, m, now);
    if (s.notice.kind != NoticeKind::None) drawNotice(g, s, now);
  } else if (m.overlay != Overlay::None) {
    drawOverlay(g, s, m, now);
    if (s.notice.kind != NoticeKind::None) drawNotice(g, s, now);
  } else if (m.menuOpen) {
    if (m.night) drawNightSky(g, now);
    drawMenu(g, m, now);
  } else {
    if (m.page == Page::Home) drawSky(g, m, now);
    else if (m.night) drawNightSky(g, now);
    const bool fresh = now - a_.replyShownMs < kReplyFreshMs && a_.replySeq != 0;
    const bool inScene = s.activity != Activity::None && s.activity != Activity::Talk;
    const bool talking = m.page == Page::Home && ((fresh && !inScene) || s.thinking);
    switch (m.page) {
      case Page::Home:
        if (talking) drawConversation(g, s, m, now);
        else drawHome(g, s, m, now);
        break;
      case Page::Needs: drawNeeds(g, s, m); break;
      case Page::Agenda: drawAgenda(g, m, now); break;
      case Page::Tools: drawTools(g, m, now); break;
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
  else if (m.timeValid && !c_.wx.valid) pa::drawIcon(g, pa::Icon::Sun, cx_ - 128, y - 6, 20, kYellow);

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

uint8_t UiRenderer::blinkStage(uint32_t now) const {
  // open -> 1/3 -> 2/3 -> closed (held) -> 2/3 -> 1/3 -> open, ~230 ms
  static const uint16_t kEnd[] = {35, 70, 130, 170, 230};
  static const uint8_t kStage[] = {1, 2, 3, 2, 1};
  const uint32_t t = now - a_.blinkStartMs;
  for (int i = 0; i < 5; ++i) {
    if (t < kEnd[i]) return kStage[i];
  }
  return 0;
}

void UiRenderer::applyBlink(pa::Eyes& eyes, pa::Pose& pose, bool sleepy, uint32_t now) const {
  uint8_t st = blinkStage(now);
  if (sleepy) {  // drowsy: half-closed lids, slow blinks, now and then nodding off
    const uint32_t cyc = now % 7000;
    uint8_t base = 2;
    if (cyc > 5200 && cyc < 6400) base = 3;
    else if ((cyc > 4800 && cyc <= 5200) || (cyc >= 6400 && cyc < 6800)) base = 2;
    else base = (cyc / 1600) & 1 ? 2 : 1;
    if (st < base) st = base;
  }
  if (eyes != pa::Eyes::Open || st == 0) return;
  if (st >= 3) {
    eyes = pa::Eyes::Closed;
  } else {
    pose.lids = st;
  }
}

void UiRenderer::earPhysics(pa::Pose& pose, float yTop, int size, uint32_t now) {
  float dt = (now - a_.earMs) / 1000.0f;
  a_.earMs = now;
  if (dt <= 0.0f || dt > 0.2f || fabsf(yTop - a_.earPrevY) > size * 0.6f) {  // first frame or a jump cut
    a_.earPrevY = yTop;
    a_.earPrevVel = 0;
    a_.earAcc = 0;
    if (dt > 0.2f) a_.earE = a_.earV = 0;
    dt = 0.0f;
  }
  if (dt > 0.0f) {
    if (dt > 0.05f) dt = 0.05f;
    const float vel = (yTop - a_.earPrevY) / dt;
    float acc = (vel - a_.earPrevVel) / dt;
    a_.earPrevY = yTop;
    a_.earPrevVel = vel;
    acc *= 224.0f / (float)size;  // same feel at every dog size
    if (acc > 6000) acc = 6000;
    if (acc < -6000) acc = -6000;
    a_.earAcc += (acc - a_.earAcc) * 0.5f;  // a little smoothing of the frame jitter
    // damped spring: e'' = -K e - D e' + G a   (falling / decelerating -> ears fly up)
    const float K = 190.0f, D = 6.5f, Gk = 0.17f;
    for (int i = 0; i < 2; ++i) {  // two half steps for stability
      const float h = dt * 0.5f;
      a_.earV += (-K * a_.earE - D * a_.earV + Gk * a_.earAcc) * h;
      a_.earE += a_.earV * h;
    }
    if (a_.earE > 1.6f) a_.earE = 1.6f, a_.earV = 0;
    if (a_.earE < -1.2f) a_.earE = -1.2f, a_.earV = 0;
  }
  const float e = a_.earE;
  float rot = 0.22f * e;
  if (rot < -0.05f) rot = -0.05f;  // never swing into the face
  pose.earL = pose.earR = rot;
  pose.earStretch = 1.0f - 0.10f * e;
}

// ---- The dog with scenes ------------------------------------------------------------------
void UiRenderer::drawDogScene(G* g, const PetState& s, const UiModel& m, int cx, int cy, int sc,
                              uint32_t now, bool allowScene) {
  const bool crown = stageForLevel(levelForXp(s.xp)) == Stage::Champion;
  const uint32_t since = now - (s.activity_until_ms - ACTIVITY_SCENE_MS);
  const Activity act = allowScene ? s.activity : Activity::None;
  const int bob = (int)roundf(sinf(now / 450.0f) * 2);  // breathing
  const progress::State pg = progress::get();
  // Raincoat goes on by itself when it rains (if you bought it).
  uint8_t acc = m.accessory;
  if (allowScene && c_.wx.valid && weather::wet(c_.wx) && progress::ownsAccessory(8)) acc = 8;
  const int size = 32 * sc;
  const int ground = cy + size / 2;
  const int pcx = cx - (int)lroundf(parX_ * 14);   // props further back move the other way
  if (allowScene) drawEventScene(g, m, pcx, ground, size, now, false);
  if (allowScene) drawDecor(g, pcx, ground, size);

  // ---- Sleeping on the cushion (night, or napping) ----
  if (act == Activity::None && (s.asleep || m.dnd || (m.night && s.mood == Mood::Sleepy))) {
    const int w = 36 * sc, h = 18 * sc;
    pa::drawCushion(g, cx, cy + h / 2 - sc, w + 30, h / 2 + 34, pg.cushion);
    pa::drawSleeping(g, cx - w / 2, cy - h / 2 + bob / 2, sc);
    g->setFont(kFontBig);
    const float t = (now % 2400) / 2400.0f;
    txt::draw(g, "z", cx + w / 2 - 30 + (int)(t * 20), cy - h / 2 - (int)(t * 40), kDim);
    g->setFont(kFontMed);
    const float t2 = ((now + 1200) % 2400) / 2400.0f;
    txt::draw(g, "Z", cx + w / 2 - 10 + (int)(t2 * 20), cy - h / 2 - 20 - (int)(t2 * 40), kWhite);
    return;
  }

  // ---- Walk: trees scrolling, red leash.  Play: ball bouncing ----
  if (act == Activity::Walk || act == Activity::Play) {
    const bool walk = act == Activity::Walk;
    const int w = 36 * sc, h = 24 * sc;
    const int gy = cy + h / 2 - 2 * sc;
    if (walk) {
      const int span = 520;
      const int off = (int)((now / 6) % span);
      for (int i = 0; i < 3; ++i) {
        int tx = 470 - ((off + i * span / 3) % span);
        pa::drawTree(g, tx, gy, 110 + (i % 2) * 30);
      }
      g->drawFastHLine(cx - 200, gy + 1, 400, rgb(60, 120, 60));
    }
    const int frame = (int)(now / (walk ? 130 : 90));
    const int hop = walk ? 0 : (int)(fabsf(sinf(now / 140.0f)) * -10);
    const int x = cx - w / 2, y = cy - h / 2 + hop;
    pa::drawRun(g, x, y, sc, frame);
    if (walk) {  // leash from the collar to the top right
      const int lx = x + 24 * sc, ly = y + 11 * sc;
      for (int t = 0; t < 3; ++t) g->drawLine(lx + t, ly, cx + 150 + t, cy - 150, kRed);
    } else {
      const float p = (since % 900) / 900.0f;
      const int bx = x + w + 10 + (int)(p * 30);
      const int byy = cy + h / 2 - 30 - (int)(fabsf(sinf(p * kPi * 2)) * 70);
      pa::drawTennisBall(g, min(bx, cx + 160), byy, 14);
    }
    return;
  }

  // ---- Tricks ----
  if (act == Activity::Trick) {
    const int w = 36 * sc, h = 24 * sc;
    const Trick tr = (Trick)s.trick;
    if (tr == Trick::Roll || tr == Trick::Spin || tr == Trick::PlayDead) {
      const int x = cx - w / 2, y = cy - h / 2;
      if (tr == Trick::Roll) {
        const int ph = (int)(since / 260) % 4;  // side, belly up, side flipped, belly up
        pa::drawRun(g, x, y + (ph & 1 ? 8 : 0), sc, 0, ph >= 2, ph & 1);
      } else if (tr == Trick::Spin) {
        const int ph = (int)(since / 160) % 4;
        if (ph == 1 || ph == 3) {
          pa::drawRun(g, x, y, sc, ph, ph == 3);
        } else {
          pa::drawSitting(g, cx - size / 2, cy - size / 2, sc, pa::Eyes::Happy, pa::Mouth::Tongue,
                          acc, crown);
        }
      } else {  // play dead: belly up, still, little stars
        pa::drawRun(g, x, y + 14, sc, 2, false, true);
        for (int i = 0; i < 3; ++i) {
          const float a = now / 300.0f + i * 2.1f;
          pa::drawIcon(g, pa::Icon::Star, cx + 40 + (int)(cosf(a) * 30), y - 4 + (int)(sinf(a) * 10), 14, kYellow);
        }
      }
      return;
    }
    pa::Pose pose;
    pose.tail = (int8_t)roundf(sinf(now / 80.0f) * 2);
    float lift = 0;
    pa::Eyes e = pa::Eyes::Happy;
    pa::Mouth mo = pa::Mouth::Tongue;
    if (tr == Trick::Paw) {
      pose.pawUp = true;
      mo = pa::Mouth::Smile;
    } else if (tr == Trick::Jump) {
      const float p = (since % 800) / 800.0f;
      lift = sinf(p * kPi) * 70;
      g->fillEllipse(cx, ground + 4, size / 3 - (int)lift / 4, 6, kFaint);
    } else if (tr == Trick::Bark) {
      const bool open = (since / 250) & 1;
      mo = open ? pa::Mouth::Open : pa::Mouth::Smile;
      e = pa::Eyes::Big;
      if (open) {
        g->setFont(kFontMed);
        txt::draw(g, m.italian ? "Bau!" : "Woof!", cx + size / 2 - 6, cy - size / 2 + 20, kYellow);
      }
    } else {  // Sit: proud little bounce
      lift = fabsf(sinf(since / 200.0f)) * 6;
    }
    const float yTop = cy - size / 2 - lift + sinf(now / 450.0f) * 2;
    earPhysics(pose, yTop, size, now);
    pose.eventHat = eventHat_;
    pa::drawSitting(g, cx - size / 2, (int)lroundf(yTop), sc, e, mo, acc, crown, pose);
    if (since > 900) {  // sparkle: done!
      const float a = since / 200.0f;
      pa::drawIcon(g, pa::Icon::Star, cx - size / 2 - 10, cy - size / 2 + (int)(sinf(a) * 6), 18, kYellow);
      pa::drawIcon(g, pa::Icon::Star, cx + size / 2 + 10, cy - size / 3 + (int)(cosf(a) * 6), 14, kYellow);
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
  pa::Pose pose;
  // Tail: fast wag when happy, lazy otherwise, still when sad or sleepy.
  if (s.mood == Mood::Happy || act == Activity::Welcome || act == Activity::Gift) {
    pose.tail = (int8_t)roundf(sinf(now / 70.0f) * 2);
  } else if (s.mood == Mood::Idle || s.mood == Mood::Curious) {
    pose.tail = (int8_t)roundf(sinf(now / 260.0f) * 1.5f);
  }
  pose.blush = s.bond >= 80;
  if (s.sick && act == Activity::None) {
    eyes = pa::Eyes::Sad;
    mouth = pa::Mouth::Flat;
    pose.thermometer = true;
    pose.sweat = true;
    pose.tail = 0;
  }
  if (act == Activity::Eat) {
    eyes = pa::Eyes::Happy;
    mouth = (now / 250) & 1 ? pa::Mouth::Open : pa::Mouth::Flat;
  } else if (act == Activity::Bath) {
    eyes = (now / 900) & 1 ? pa::Eyes::Happy : pa::Eyes::Closed;
    mouth = pa::Mouth::Smile;
  } else if (act == Activity::Talk) {
    mouth = (now / 180) & 1 ? pa::Mouth::Open : pa::Mouth::Smile;
  } else if (act == Activity::Vet) {
    eyes = since < 3000 ? pa::Eyes::Big : pa::Eyes::Happy;
    mouth = since < 3000 ? pa::Mouth::Flat : pa::Mouth::Smile;
  } else if (act == Activity::Welcome || act == Activity::Gift) {
    eyes = pa::Eyes::Happy;
    mouth = pa::Mouth::Tongue;
  }
  const bool sleepy = s.mood == Mood::Sleepy && act == Activity::None && !s.sick;
  if (sleepy) eyes = pa::Eyes::Open;  // drowsy half lids instead of shut eyes
  pose.eventHat = eventHat_;

  // Quirks (idle only) and the tap hop.
  int dx = 0;
  float lift = 0;
  const uint32_t qt = now - a_.quirkStartMs;
  const Quirk q = act == Activity::None ? a_.quirk : Quirk::None;
  if (q == Quirk::ChaseTail) {
    const int w = 36 * sc, h = 24 * sc;
    const int ph = (int)(qt / 150) % 4;
    const float ang = qt / 380.0f;
    pa::drawRun(g, cx - w / 2 + (int)(cosf(ang) * 24), cy - h / 2 + (int)(sinf(ang) * 8), sc,
                (int)(qt / 90), ph >= 2);
    return;
  }
  if (q == Quirk::Sneeze) {
    if (qt < 900) {
      eyes = pa::Eyes::Closed;
      mouth = pa::Mouth::Flat;
      lift = qt / 150.0f;
    } else if (qt < 1500) {
      eyes = pa::Eyes::Closed;
      mouth = pa::Mouth::Open;
      dx = (qt / 40) & 1 ? 4 : -4;
      g->setFont(kFontMed);
      txt::drawCentered(g, m.italian ? "Etciu!" : "Achoo!", cx + size / 2 + 20, cy - size / 2 + 10, kWhite);
    }
  } else if (q == Quirk::Scratch) {
    dx = (qt / 60) & 1 ? 3 : -3;
    eyes = pa::Eyes::Happy;
    for (int i = 0; i < 3; ++i) {  // motion lines by the ear
      const int lx = cx - size / 2 - 14 - i * 6, ly = cy - size / 4 + i * 10;
      g->drawFastHLine(lx - 10, ly, 12, kDim);
    }
  } else if (q == Quirk::Yawn) {
    eyes = pa::Eyes::Closed;
    mouth = qt < 1800 ? pa::Mouth::Open : pa::Mouth::Flat;
  }
  if (m.bounceMs && now - m.bounceMs < 600) {
    const float t = (now - m.bounceMs) / 600.0f;
    lift += fabsf(sinf(t * kPi * 2)) * 22 * (1 - t);
    eyes = pa::Eyes::Happy;
  }
  // Shaken after the bath: she shakes the water off, ears flapping.
  const uint32_t shk = now - m.shakeOffMs;
  const bool shaking = allowScene && m.shakeOffMs && shk < 1500;
  // Double tap on the glass: she turns to you and barks.
  const uint32_t cal = now - m.calledMs;
  const bool called = allowScene && m.calledMs && cal < 1600 && !shaking;
  if (called) {
    eyes = pa::Eyes::Big;
    mouth = (cal / 220) & 1 ? pa::Mouth::Open : pa::Mouth::Smile;
    if (cal < 500) lift += sinf(cal / 500.0f * kPi) * 16;
    pose.tail = (int8_t)roundf(sinf(now / 60.0f) * 2);
  }
  if (shaking) {
    eyes = pa::Eyes::Closed;
    mouth = pa::Mouth::Flat;
    const float amp = shk < 1100 ? 1.0f : (1500 - shk) / 400.0f;
    dx += (int)lroundf(sinf(shk / 24.0f) * 7 * amp);
  }
  if (!shaking && !called && allowScene) {   // looks where you tilt the watch
    pose.lookX = parX_ * 5 * sc / 4.0f;
    pose.lookY = parY_ * 3 * sc / 4.0f;
  }
  applyBlink(eyes, pose, sleepy && q == Quirk::None && !called, now);

  if (act == Activity::Welcome) {  // jumping for joy
    const float p = (since % 700) / 700.0f;
    lift += sinf(p * kPi) * 40;
  }
  const float yTop = cy - size / 2 + sinf(now / 450.0f) * 2 - lift;
  earPhysics(pose, yTop, size, now);
  if (shaking) {   // ears flap opposite ways
    const float f = sinf(shk / 24.0f) * 0.45f * (shk < 1100 ? 1.0f : (1500 - shk) / 400.0f);
    pose.earL += f;
    pose.earR -= f;
  }
  const int x = cx - size / 2 + dx, y = (int)lroundf(yTop);
  pa::drawSitting(g, x, y, sc, eyes, mouth, acc, crown, pose);
  if (allowScene) drawEventScene(g, m, cx, ground, size, now, true);
  if (shaking) {   // drops flying off
    for (int i = 0; i < 14; ++i) {
      const float a = i * 0.45f + (i & 1) * 3.1f;
      const float t = ((shk + i * 97) % 600) / 600.0f;
      const int r = size / 3 + (int)(t * size * 0.55f);
      const int px = cx + (int)(cosf(a) * r), py = y + size / 2 + (int)(sinf(a) * r * 0.7f) - (int)(t * 20);
      g->fillCircle(px, py, 3 + (i % 3), rgb(140, 200, 255));
      g->drawPixel(px - 1, py - 1, kWhite);
    }
    g->setFont(kFontMed);
    txt::drawCentered(g, "Brrr!", cx, y - 6, kWhite);
  }
  if (called && (cal / 220) & 1) {
    g->setFont(kFontMed);
    txt::draw(g, m.italian ? "Bau!" : "Woof!", cx + size / 2 - 6, y + 20, kYellow);
  }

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
  } else if (act == Activity::Vet) {
    pa::drawIcon(g, pa::Icon::Medic, cx - size / 2 - 22, y + 30, 40, kRed);
    if (since > 3000) {  // all better
      for (int i = 0; i < 3; ++i) {
        const float t = ((since + i * 500) % 1500) / 1500.0f;
        pa::drawHeart(g, cx + size / 2 + 10 + i * 12, y + 40 - (int)(t * 60), 16, kPink);
      }
    }
  } else if (act == Activity::Welcome) {
    for (int i = 0; i < 6; ++i) {
      const float t = ((now + i * 330) % 2000) / 2000.0f;
      const int hx = cx - size / 2 - 20 + (i * 47) % (size + 40);
      pa::drawHeart(g, hx, cy + size / 3 - (int)(t * 150), 14 + (i % 3) * 4, kPink);
    }
  } else if (act == Activity::Gift) {
    const int gy = ground - 18;
    pa::drawGift(g, cx + size / 2 + 12, gy, 42);
    const float a = now / 250.0f;
    for (int i = 0; i < 4; ++i) {
      pa::drawIcon(g, pa::Icon::Star, cx + size / 2 + 12 + (int)(cosf(a + i * 1.57f) * 36),
                   gy - 20 + (int)(sinf(a + i * 1.57f) * 20), 10, kYellow);
    }
  } else if (act == Activity::None && q == Quirk::None) {
    if (s.sick) {
      // nothing more: thermometer and sweat drop are on the face
    } else if (s.mood == Mood::Happy) {  // yellow sparkle lines around the head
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
  if (!m.night) drawWeatherBadge(g, cx_, 96);
  const bool scene = s.activity != Activity::None && s.activity != Activity::Talk;
  if (!scene && drawClipIfAny(g, s.mood, now)) {
    // MJPEG clip replaces the pixel-art dog
  } else {
    drawDogScene(g, s, m, cx_ + (int)lroundf(parX_ * 6), kDogCY + (int)lroundf(parY_ * 4), dogScale(s), now, true);
  }
  drawWeatherFx(g, m, now);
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
  txt::drawCentered(g, m.italian ? "Stato e bisogni" : "Needs", cx_, 96, kWhite);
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
      {pa::Icon::Paw, "Legame", "Bond", s.bond, kPurple},
  };
  for (int i = 0; i < 5; ++i) {
    const int y = 136 + i * 46;
    pa::drawIcon(g, rows[i].icon, 92, y + 3, 26, rows[i].c);
    g->setFont(kFontSmallBold);
    txt::draw(g, m.italian ? rows[i].it : rows[i].en, 120, y - 3, kWhite);
    char pct[6];
    snprintf(pct, sizeof(pct), "%u%%", rows[i].v);
    g->setFont(kFontSmall);
    const bool low = i < 4 && rows[i].v < LOW_STAT_THRESHOLD;
    txt::draw(g, pct, 340, y - 3, low ? kRed : kDim);
    bar(g, 120, y + 5, 255, 12, rows[i].v, rows[i].c);
  }
  // Level + XP, then health and coins
  const uint8_t lvl = levelForXp(s.xp);
  const uint32_t a = xpForLevel(lvl), b = xpForLevel(lvl + 1);
  char line[48];
  snprintf(line, sizeof(line), "Lv.%u  %s", lvl, stageName(stageForLevel(lvl), m.italian));
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, line, cx_, 371, kYellow);
  bar(g, cx_ - 90, 379, 180, 7, (uint8_t)((s.xp - a) * 100 / max<uint32_t>(1, b - a)), kYellow);
  const progress::State pg = progress::get();
  g->setFont(kFontSmall);
  if (s.sick) {
    pa::drawIcon(g, pa::Icon::Medic, cx_ - 70, 406, 18, kRed);
    txt::draw(g, m.italian ? "Malata: veterinario!" : "Sick: see the vet!", cx_ - 54, 412, kRed);
  } else {
    snprintf(line, sizeof(line), "%lu", (unsigned long)pg.coins);
    const int wc = txt::width(g, line);
    char st[24];
    snprintf(st, sizeof(st), m.italian ? "serie %u gg" : "streak %u d", pg.streak);
    const int ws = txt::width(g, st);
    const int total = 22 + wc + 18 + ws;
    int x = cx_ - total / 2;
    pa::drawIcon(g, pa::Icon::Coin, x + 8, 406, 16, kYellow);
    txt::draw(g, line, x + 22, 412, kYellow);
    txt::draw(g, st, x + 22 + wc + 18, 412, kDim);
  }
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
  char rec[48];
  snprintf(rec, sizeof(rec), m.italian ? "Trucchi fatti: %u" : "Tricks done: %u", s.tricks_done);
  txt::drawCentered(g, rec, cx_, 400, kDim);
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
  const bool shopItem = a >= kFirstShopAccessory;
  const bool unlocked = shopItem ? progress::ownsAccessory(a) : levelForXp(s.xp) >= need;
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
  if (!unlocked && shopItem) strcpy(info, m.italian ? "Lo trovi nel negozio" : "Available in the shop");
  else if (!unlocked) snprintf(info, sizeof(info), m.italian ? "Si sblocca al Lv.%u" : "Unlocks at Lv.%u", need);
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
  const bool rem = n.kind == NoticeKind::Reminder;
  const bool twoButtons = ask || rem;
  // Slide-in from the bottom.
  const uint32_t age = now - a_.noticeShownMs;
  const int off = age < 250 ? (int)((250 - age) * 0.8f) : 0;
  const int x0 = cx_ - 165, y0 = cy_ - 125 + off, w = 330, h = twoButtons ? 282 : 220;
  uint16_t border = kPurple;
  if (n.kind == NoticeKind::Alarm || rem) border = kOrange;
  else if (n.kind == NoticeKind::Phone) border = kBlue;
  else if (n.kind == NoticeKind::Event) border = kGreen;
  g->fillRoundRect(x0, y0, w, h, 28, kCard);
  g->drawRoundRect(x0, y0, w, h, 28, border);
  g->drawRoundRect(x0 + 1, y0 + 1, w - 2, h - 2, 27, border);
  const float swing = sinf(now / 120.0f) * (age < 1500 || n.kind == NoticeKind::Alarm ? 1.0f : 0.0f);
  pa::Icon icon = pa::Icon::Bell;
  uint16_t ic = kYellow;
  switch (n.kind) {
    case NoticeKind::Reminder: icon = pa::Icon::Bell; ic = kOrange; break;
    case NoticeKind::Alarm: icon = pa::Icon::Timer; ic = kOrange; break;
    case NoticeKind::Event: icon = pa::Icon::Calendar; ic = kGreen; break;
    case NoticeKind::Phone: icon = pa::Icon::Phone; ic = kBlue; break;
    default:
      switch (n.wish) {
        case Wish::Walk: icon = pa::Icon::Tree; ic = kGreen; break;
        case Wish::Play: icon = pa::Icon::Ball; break;
        case Wish::Food: icon = pa::Icon::Bowl; ic = kRed; break;
        case Wish::Bath: icon = pa::Icon::Tub; ic = kBlue; break;
        case Wish::Sleep: icon = pa::Icon::Moon; break;
        case Wish::Vet: icon = pa::Icon::Medic; ic = kRed; break;
        default: if (n.kind == NoticeKind::Info) icon = pa::Icon::Star; break;
      }
  }
  pa::drawIcon(g, icon, cx_ + (int)(swing * 6), y0 + 44, 46, ic);
  // Long texts (phone notifications, reminders) use the small font.
  g->setFont(kFontMed);
  const bool longText = txt::wrap(g, n.text, cx_, cy_, 200, 0, 30, 9, 0, 9999, false, 290) > 2;
  if (longText) {
    g->setFont(kFontSmallBold);
    txt::wrap(g, n.text, cx_, cy_, 200, y0 + 96, 23, twoButtons ? 3 : 5, kWhite, 9999, true, 290);
  } else {
    txt::wrap(g, n.text, cx_, cy_, 200, y0 + 106, 30, 2, kWhite, 9999, true, 290);
  }
  if (twoButtons) {
    const int by = cy_ + 80 + off;
    g->fillCircle(cx_ - 65, by, 36, kGreen);
    pa::drawIcon(g, pa::Icon::Check, cx_ - 65, by, 40, kWhite);
    g->fillCircle(cx_ + 65, by, 36, rem ? kOrange : kRed);
    if (rem) {
      g->setFont(kFontSmallBold);
      txt::drawCentered(g, "+10'", cx_ + 65, by + 7, kWhite);
    } else {
      pa::drawIcon(g, pa::Icon::Cross, cx_ + 65, by, 36, kWhite);
    }
  } else {
    g->setFont(kFontSmall);
    txt::drawCentered(g, "OK", cx_, y0 + h - 22, kDim);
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
  const bool it = m.italian;
  g->setFont(kFontMed);
  if (v.phase == games::Phase::Intro) {
    drawGameIcon(g, (int)v.kind, cx_, 110, 56, false);
    txt::drawCentered(g, games::name(v.kind, it), cx_, 175, kYellow);
    g->setFont(kFontSmall);
    txt::wrap(g, games::help(v.kind, it), cx_, cy_, 200, 210, 24, 3, kWhite, 9999, true, 320);
    pa::drawSitting(g, cx_ - 48, 285, 3, pa::Eyes::Big, pa::Mouth::Tongue, m.accessory, false);
    const int best = games::best(v.kind);
    if (best) {
      char rec[40];
      if (games::lowerIsBetter(v.kind)) snprintf(rec, sizeof(rec), "Record: %d ms", best);
      else snprintf(rec, sizeof(rec), "Record: %d", best);
      txt::drawCentered(g, rec, cx_, 410, kDim);
    }
    return;
  }
  if (v.phase == games::Phase::Result) {
    txt::drawCentered(g, it ? "Fine!" : "Done!", cx_, 112, kYellow);
    char line[40];
    switch (v.kind) {
      case games::Kind::Catch: snprintf(line, sizeof(line), it ? "%d palline!" : "%d balls!", v.score); break;
      case games::Kind::Reflex: snprintf(line, sizeof(line), "%d ms", v.score); break;
      case games::Kind::Orbit: snprintf(line, sizeof(line), it ? "%d/%d centri" : "%d/%d hits", v.score, games::kOrbitThrows); break;
      case games::Kind::Simon: snprintf(line, sizeof(line), it ? "%d di fila!" : "%d in a row!", v.score); break;
      case games::Kind::Dig: snprintf(line, sizeof(line), it ? "%d punti" : "%d points", v.score); break;
      case games::Kind::Runner: snprintf(line, sizeof(line), it ? "%d punti" : "%d points", v.score); break;
      case games::Kind::Balance: snprintf(line, sizeof(line), it ? "%d biscotti!" : "%d treats!", v.score); break;
      case games::Kind::Frisbee: snprintf(line, sizeof(line), "%d / %d", v.score, games::kFrisbeeThrows * 3); break;
      case games::Kind::Says: snprintf(line, sizeof(line), it ? "%d mosse giuste" : "%d right moves", v.score); break;
      case games::Kind::Fireflies: snprintf(line, sizeof(line), it ? "%d lucciole" : "%d fireflies", v.score); break;
      case games::Kind::Steady: snprintf(line, sizeof(line), "%d s", v.score); break;
      default: snprintf(line, sizeof(line), it ? "%d punti" : "%d points", v.score); break;
    }
    g->setFont(kFontBig);
    txt::drawCentered(g, line, cx_, 168, kWhite);
    int y = 204;
    if (v.record) {
      g->setFont(kFontMed);
      txt::drawCentered(g, it ? "Nuovo record!" : "New record!", cx_, y, kPink);
      y += 30;
    }
    if (v.coins) {
      g->setFont(kFontMed);
      snprintf(line, sizeof(line), "+%d", v.coins);
      const int w = txt::width(g, line);
      pa::drawIcon(g, pa::Icon::Coin, cx_ - w / 2 - 10, y - 8, 22, kYellow);
      txt::draw(g, line, cx_ - w / 2 + 6, y, kYellow);
    }
    pa::drawSitting(g, cx_ - 64, 262, 4, pa::Eyes::Happy, pa::Mouth::Tongue, m.accessory, false,
                    pa::Pose{(int8_t)roundf(sinf(now / 70.0f) * 2)});
    g->setFont(kFontSmall);
    txt::drawCentered(g, it ? "tocca per uscire" : "tap to exit", cx_, 415, kDim);
    return;
  }
  switch (v.kind) {
    case games::Kind::Orbit: drawGameOrbit(g, m, now); return;
    case games::Kind::Simon: drawGameSimon(g, m, now); return;
    case games::Kind::Dig: drawGameDig(g, m, now); return;
    case games::Kind::Runner: drawGameRunner(g, m, now); return;
    case games::Kind::Rhythm: drawGameRhythm(g, m, now); return;
    case games::Kind::Maze: drawGameMaze(g, m, now); return;
    case games::Kind::Balance: drawGameBalance(g, m, now); return;
    case games::Kind::Sled: drawGameSled(g, m, now); return;
    case games::Kind::Frisbee: drawGameFrisbee(g, m, now); return;
    case games::Kind::Says: drawGameSays(g, m, now); return;
    case games::Kind::Fireflies: drawGameFireflies(g, m, now); return;
    case games::Kind::Steady: drawGameSteady(g, m, now); return;
    default: break;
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
    const int sc3 = 3, w = 36 * sc3, h = 24 * sc3;
    static float lastX = cx_;
    static bool facingLeft = false;
    if (v.dogX < lastX - 0.5f) facingLeft = true;
    else if (v.dogX > lastX + 0.5f) facingLeft = false;
    lastX = v.dogX;
    pa::drawRun(g, (int)v.dogX - w / 2, 330 - h / 2 + 8, sc3, (int)(now / 90), facingLeft);
    if (now - v.lastHitMs < 300) {
      g->setFont(kFontMed);
      txt::drawCentered(g, "+1", (int)v.dogX, 290, kGreen);
    }
    return;
  }
  // Reflex
  char rd[24];
  snprintf(rd, sizeof(rd), "Round %d/%d", min(v.round + 1, games::kReflexRounds), games::kReflexRounds);
  g->setFont(kFontSmall);
  txt::drawCentered(g, rd, cx_, 80, kDim);
  if (v.ballShown) {
    pa::drawTennisBall(g, cx_, 190, 50);
    g->setFont(kFontHuge);
    txt::drawCentered(g, it ? "ORA!" : "NOW!", cx_, 300, kYellow);
  } else {
    g->setFont(kFontMed);
    txt::drawCentered(g, v.falseStart ? (it ? "Troppo presto!" : "Too early!") : (it ? "Aspetta..." : "Wait..."),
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
