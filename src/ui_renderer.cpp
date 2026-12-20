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
#include "ui_kit.h"
#include "ui_style.h"
#include "ui_text.h"

using pa::rgb;
using namespace uistyle;

namespace {

constexpr int kMenuR = 160;   // ring radius of the menu buttons
constexpr int kMenuBtnR = 35;
constexpr int kStyleDogY = 232;   // centre of Pepita on the Style page
constexpr int kPomoCY = 250;      // centre of the Pomodoro ring
constexpr int kPomoBtnDX = 172;   // side buttons of the Pomodoro


struct MenuItem {
  pa::Icon icon;
  uint16_t color;
  const char* it;
  const char* en;
};
const MenuItem kMenu[kMenuItems] = {
    {pa::Icon::Bowl, rgb(240, 96, 86), "Pappa", "Food"},
    {pa::Icon::Ball, kYellow, "Gioco", "Play"},
    {pa::Icon::Tree, kGreen, "Passeggiata", "Walk"},
    {pa::Icon::Tub, kBlue, "Bagnetto", "Bath"},
    {pa::Icon::Paw, kPink, "Trucchi", "Tricks"},
    {pa::Icon::Gamepad, kPurple, "Sala giochi", "Arcade"},
    {pa::Icon::Bag, kOrange, "Negozio", "Shop"},
    {pa::Icon::Trophy, kYellow, "Attività", "Activities"},
    {pa::Icon::Medic, kRed, "Veterinario", "Vet"},
    {pa::Icon::Sunrise, kOrange, "Buongiorno", "Briefing"},
    {pa::Icon::Moon, rgb(170, 175, 255), "Relax", "Relax"},
    {pa::Icon::Gear, rgb(200, 196, 214), "Impostazioni", "Settings"},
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
  if (abs(y - kStyleDogY) > 60) return 0;
  if (x < 120) return -1;
  if (x > w_ - 120) return 1;
  return 0;
}

bool UiRenderer::timerCenterAt(int x, int y) const {
  const int dx = x - cx_, dy = y - kPomoCY;
  return dx * dx + dy * dy < 128 * 128;
}

int UiRenderer::timerButtonAt(int x, int y) const {
  auto near = [&](int bx) { return (x - bx) * (x - bx) + (y - kPomoCY) * (y - kPomoCY) < 40 * 40; };
  if (near(cx_ - kPomoBtnDX)) return -1;
  if (near(cx_ + kPomoBtnDX)) return 1;
  return 0;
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
    if (!first) {
      a_.confettiMs = now;
      a_.levelUpMs = now;   // full-screen "Level Up!" celebration
    }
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
    kit::pageBg(g, cx_, cy_, w_ / 2);
    drawVoice(g, m, now);
  } else if (m.watchFace) {
    drawWatchFace(g, s, m, now);
    if (s.notice.kind != NoticeKind::None) drawNotice(g, s, now);
  } else if (levelUpActive(now)) {
    drawLevelUp(g, s, m, now);
  } else if (m.overlay != Overlay::None) {
    if (m.overlay != Overlay::Walk) {
      kit::pageBg(g, cx_, cy_, w_ / 2);
      if (m.night) drawNightSky(g, now);
    }
    drawOverlay(g, s, m, now);
    if (s.notice.kind != NoticeKind::None) drawNotice(g, s, now);
  } else if (m.menuOpen) {
    kit::pageBg(g, cx_, cy_, w_ / 2);
    if (m.night) drawNightSky(g, now);
    drawMenu(g, m, now);
  } else {
    if (m.page == Page::Home) {
      bool painted = false;
      if (!m.pixelArt && sprite_) {
        if (s.activity == Activity::Walk) {   // the walk scene happens in the park
          painted = backdrop::blit(backdrop::Id::Park, (uint16_t*)sprite_->getBuffer(), w_, h_);
          if (painted) av::setLight(av::lightFor(15, false, false));
        } else {
          painted = drawRoom(g, m, now);
        }
      }
      if (!painted) drawSky(g, m, now);
    } else {
      kit::pageBg(g, cx_, cy_, w_ / 2);
      if (m.night) drawNightSky(g, now);
    }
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
      case Page::Weather: drawWeather(g, m, now); break;
      default: break;
    }
    if (!talking) drawPageDots(g, m);
    if (s.notice.kind != NoticeKind::None) drawNotice(g, s, now);
  }
  if (now - a_.confettiMs < kConfettiMs && a_.confettiMs && !m.watchFace) drawConfetti(g, now);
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
  kit::dots(g, cx_, 440, (int)Page::Count, (int)m.page, m.page == Page::Home ? kWhite : kPink);
}

void UiRenderer::drawNameLine(G* g, const PetState& s, const UiModel& m, int baseline) {
  char lv[12];
  snprintf(lv, sizeof(lv), "Lv.%u", levelForXp(s.xp));
  g->setFont(kFontSerif);
  const int wName = txt::width(g, m.petName);
  g->setFont(kFontMed);
  const int wLv = txt::width(g, lv);
  const int heart = 24, gap = 10;
  const int total = wName + gap + heart + gap + wLv;
  int x = cx_ - total / 2;
  g->setFont(kFontSerif);
  txt::draw(g, m.petName, x + 1, baseline + 1, kBlack);   // soft shadow on the room
  txt::draw(g, m.petName, x, baseline, kWhite);
  x += wName + gap;
  pa::drawHeart(g, x + heart / 2, baseline - 11, heart, kPink);
  x += heart + gap;
  g->setFont(kFontMed);
  txt::draw(g, lv, x + 1, baseline + 1, kBlack);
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
  const bool inPark = act == Activity::Walk && !m.pixelArt && sprite_;   // painted park backdrop
  if (allowScene && !inPark) drawEventScene(g, m, pcx, ground, size, now, false);
  if (allowScene && !inPark) drawDecor(g, pcx, ground, size);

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
    if (walk && !inPark) {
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
  const bool scene = s.activity != Activity::None && s.activity != Activity::Talk;
  const bool bubble = scene && now - a_.replyShownMs < kReplyFreshMs && a_.replySeq != 0;
  if (!m.night && !scene) drawWeatherBadge(g, cx_, 96);
  if (!scene && drawClipIfAny(g, s.mood, now)) {
    // MJPEG clip replaces the dog
  } else {
    drawDogScene(g, s, m, cx_ + (int)lroundf(parX_ * 6), kDogCY + (int)lroundf(parY_ * 4), dogScale(s), now, true);
  }
  if (m.pixelArt) drawWeatherFx(g, m, now);   // the room shows the weather through its window
  if (bubble) {
    drawBubble(g, s.last_reply, 84, 2, a_.replyShownMs, now, true);
  }
  if (scene) {
    drawSceneHeader(g, s, m, now);
  } else {
    drawNameLine(g, s, m, 376);
    drawHearts(g, s, 404);
  }
}

void UiRenderer::drawConversation(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  dimFrame();   // the room fades behind the conversation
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
  const bool it = m.italian;
  // Name in serif with a paw, level chip
  g->setFont(kFontSerif);
  const int tw = txt::width(g, m.petName);
  txt::draw(g, m.petName, cx_ - (tw + 34) / 2, 90, kWhite);
  pa::drawIcon(g, pa::Icon::Paw, cx_ + (tw + 34) / 2 - 13, 78, 24, kPink);
  const uint8_t lvl = levelForXp(s.xp);
  char lv[12];
  snprintf(lv, sizeof(lv), "Lv.%u", lvl);
  const char* stg = stageName(stageForLevel(lvl), it);
  g->setFont(kFontSmallBold);
  const int w1 = txt::width(g, lv), w2 = txt::width(g, stg);
  const int cw = w1 + w2 + 36;
  g->fillRoundRect(cx_ - cw / 2, 102, cw, 28, 14, kit::kGlass);
  g->drawRoundRect(cx_ - cw / 2, 102, cw, 28, 14, kYellow);
  txt::draw(g, lv, cx_ - cw / 2 + 15, 122, kYellow);
  txt::draw(g, stg, cx_ - cw / 2 + 21 + w1, 122, kWhite);
  // Pepita on the left
  pa::Pose pose;
  pose.tail = (int8_t)roundf(sinf(millis() / 120.0f) * 2);
  const bool sad = wellbeing(s) < 40;
  pa::drawSitting(g, 34, 150, 4, sad ? pa::Eyes::Sad : pa::Eyes::Happy, sad ? pa::Mouth::Smile : pa::Mouth::Tongue,
                  m.accessory, stageForLevel(lvl) == Stage::Champion, pose);
  struct Row {
    pa::Icon icon;
    const char* it;
    const char* en;
    uint8_t v;
    uint16_t c;
  } rows[] = {
      {pa::Icon::Smile, "Felicità", "Happiness", s.happiness, kYellow},
      {pa::Icon::Bowl, "Sazietà", "Fullness", (uint8_t)(100 - s.hunger), kOrange},
      {pa::Icon::Bolt, "Energia", "Energy", s.energy, kPurple},
      {pa::Icon::Drop, "Igiene", "Hygiene", s.hygiene, kBlue},
      {pa::Icon::Heart, "Legame", "Bond", s.bond, kPink},
  };
  for (int i = 0; i < 5; ++i) {
    const int y = 164 + i * 39;
    pa::drawIcon(g, rows[i].icon, 196, y + 2, 24, rows[i].c);
    g->setFont(kFontSmall);
    txt::draw(g, it ? rows[i].it : rows[i].en, 216, y - 2, kWhite);
    kit::bar(g, 216, y + 5, 146, 10, rows[i].v / 100.0f, rows[i].c);
    char pct[6];
    snprintf(pct, sizeof(pct), "%u%%", rows[i].v);
    g->setFont(kFontSmallBold);
    const bool low = i < 4 && rows[i].v < LOW_STAT_THRESHOLD;
    txt::draw(g, pct, 372, y + 15, low ? kRed : kWhite);
  }
  // XP | coins | streak
  const uint32_t a = xpForLevel(lvl), b = xpForLevel(lvl + 1);
  char line[32];
  snprintf(line, sizeof(line), "%lu / %lu XP", (unsigned long)(s.xp - a), (unsigned long)(b - a));
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, line, 146, 372, kWhite);
  kit::bar(g, 98, 380, 96, 7, (float)(s.xp - a) / max<uint32_t>(1, b - a), kPink);
  g->drawFastVLine(222, 354, 34, kFaint);
  const progress::State pg = progress::get();
  snprintf(line, sizeof(line), "%lu", (unsigned long)pg.coins);
  pa::drawIcon(g, pa::Icon::Coin, 244, 366, 20, kYellow);
  txt::draw(g, line, 258, 373, kWhite);
  g->drawFastVLine(312, 354, 34, kFaint);
  pa::drawIcon(g, pa::Icon::Flame, 332, 365, 20, kOrange);
  snprintf(line, sizeof(line), it ? "%u gg" : "%u d", pg.streak);
  txt::draw(g, line, 346, 373, kWhite);
  if (s.sick) {
    g->setFont(kFontSmallBold);
    pa::drawIcon(g, pa::Icon::Medic, cx_ - 84, 407, 18, kRed);
    txt::draw(g, it ? "Malata: veterinario!" : "Sick: see the vet!", cx_ - 70, 413, kRed);
  }
}

void UiRenderer::drawMemory(G* g, const PetState& s, const UiModel& m) {
  const bool it = m.italian;
  kit::header(g, cx_, 92, pa::Icon::Brain, kPink, it ? "Memoria" : "Memory");
  g->setFont(kFontMed);
  txt::draw(g, it ? "Ricorda:" : "Remembers:", 184, 136, kYellow);
  pa::Pose pose;
  pose.tail = (int8_t)roundf(sinf(millis() / 120.0f) * 2);
  pa::drawSitting(g, 22, 166, 4, pa::Eyes::Happy, pa::Mouth::Tongue, m.accessory,
                  stageForLevel(levelForXp(s.xp)) == Stage::Champion, pose);
  pa::drawHeartOutline(g, 132, 160, 16, kPink);
  pa::drawHeartOutline(g, 150, 146, 12, kPink);
  if (s.fact_count == 0) {
    g->setFont(kFontSmall);
    txt::wrap(g, it ? "Ancora niente... tieni premuto A e parlami di te!"
                    : "Nothing yet... hold A and tell me about you!",
              300, cy_, 220, 182, 24, 4, kDim, 9999, true, 190);
  }
  for (uint8_t i = 0; i < s.fact_count && i < MAX_FACTS; ++i) {
    const int y = 152 + i * 42;
    const int x0 = 172;
    const int x1 = cx_ + kit::chord(222, cy_, y + 17) - 8;
    kit::card(g, x0, y, x1 - x0, 34, 17);
    pa::drawHeart(g, x0 + 18, y + 17, 14, kPink);
    g->setFont(kFontSmall);
    char f[96];
    kit::fit(g, s.facts[i], f, sizeof(f), x1 - x0 - 44);
    txt::draw(g, f, x0 + 32, y + 23, kWhite);
  }
  g->drawFastHLine(84, 334, 298, kFaint);
  // "Carattere: curiosa e birichina"
  const char* tr = trait(stageForLevel(levelForXp(s.xp)), it);
  const char* colon = strchr(tr, ':');
  g->setFont(kFontSmallBold);
  if (colon) {
    char head[24];
    strlcpy(head, tr, min<size_t>(sizeof(head), colon - tr + 2));
    const int wh = txt::width(g, head), wr = txt::width(g, colon + 1);
    const int x = cx_ - (wh + wr + 26) / 2;
    pa::drawIcon(g, pa::Icon::Paw, x + 9, 357, 18, kPink);
    txt::draw(g, head, x + 26, 364, kYellow);
    txt::draw(g, colon + 1, x + 26 + wh, 364, kWhite);
  } else {
    txt::drawCentered(g, tr, cx_, 364, kYellow);
  }
  char rec[40];
  snprintf(rec, sizeof(rec), it ? "Trucchi fatti: %u" : "Tricks done: %u", s.tricks_done);
  const int wr = txt::width(g, rec);
  pa::drawIcon(g, pa::Icon::Star, cx_ - wr / 2 - 4, 389, 18, kYellow);
  txt::draw(g, rec, cx_ - wr / 2 + 12, 396, kWhite);
}

void UiRenderer::drawTimer(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const bool on = m.pomo != companion::Pomo::Off;
  const bool work = m.pomo == companion::Pomo::Work;
  const uint16_t c = work ? kPink : kGreen;
  const float frac = on ? (float)m.pomoRemainS / (float)max<uint32_t>(1, m.pomoTotalS) : 0.0f;
  kit::header(g, cx_, 92, pa::Icon::Tomato, kTomato, "Pomodoro");
  const int cy = kPomoCY;
  g->fillArc(cx_, cy, 142, 132, 0, 360, rgb(46, 38, 56));
  if (on && frac > 0) {
    g->fillArc(cx_, cy, 142, 132, -90, -90 + 360 * frac, c);
    const float a = (-90 + 360 * frac) * kPi / 180;
    g->fillCircle(cx_ + (int)(cosf(a) * 137), cy + (int)(sinf(a) * 137), 8, kit::lighten(c, 0.4f));
  }
  pa::drawIcon(g, on ? (work ? pa::Icon::Laptop : pa::Icon::Coffee) : pa::Icon::Tomato, cx_, cy - 74, 30,
               on ? kit::lighten(c, 0.5f) : kTomato);
  g->setFont(kFontMed);
  txt::drawCentered(g, !on ? (it ? "Pronto?" : "Ready?") : (work ? (it ? "Concentrazione" : "Focus") : (it ? "Pausa" : "Break")),
                    cx_, cy - 32, kWhite);
  char t[8];
  const uint32_t r = on ? m.pomoRemainS : (uint32_t)m.pomoTotalS;
  snprintf(t, sizeof(t), "%02lu:%02lu", (unsigned long)(r / 60), (unsigned long)(r % 60));
  g->setFont(kFontHuge);
  g->setTextSize(1.45f);
  txt::drawCentered(g, on ? t : "25:00", cx_, cy + 30, kWhite);
  g->setTextSize(1);
  const int session = min<int>(m.pomoDone + (on && work ? 1 : 0), 99);
  const int total = max(4, session);
  char ses[32];
  snprintf(ses, sizeof(ses), it ? "Sessione %d di %d" : "Session %d of %d", max(1, session), total);
  g->setFont(kFontSmall);
  txt::drawCentered(g, ses, cx_, cy + 60, kDim);
  for (int i = 0; i < total && i < 6; ++i) {
    const int x = cx_ - (min(total, 6) - 1) * 15 + i * 30;
    if (i < m.pomoDone) pa::drawIcon(g, pa::Icon::Tomato, x, cy + 86, 22, kTomato);
    else g->fillCircle(x, cy + 88, 9, rgb(70, 62, 80));
  }
  kit::roundButton(g, cx_ - kPomoBtnDX, cy, 28, kit::kGlassHi, on ? pa::Icon::Pause : pa::Icon::Play, 22);
  kit::roundButton(g, cx_ + kPomoBtnDX, cy, 28, kit::kGlassHi, pa::Icon::Stop, 20);
  (void)now;
}

void UiRenderer::drawStyle(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  kit::header(g, cx_, 92, pa::Icon::Hanger, kPink, it ? "Stile" : "Style");
  const Stage cur = stageForLevel(levelForXp(s.xp));
  const uint8_t a = m.styleSel;
  const uint8_t need = accessoryUnlockLevel(a);
  const bool shopItem = a >= kFirstShopAccessory;
  const bool unlocked = shopItem ? progress::ownsAccessory(a) : levelForXp(s.xp) >= need;
  // soft spotlight under Pepita
  g->fillEllipse(cx_, kStyleDogY + 84, 92, 16, rgb(40, 30, 50));
  g->fillEllipse(cx_, kStyleDogY + 84, 70, 11, rgb(56, 42, 68));
  const int sc = 5, size = 32 * sc;
  pa::Pose pose;
  pose.tail = (int8_t)roundf(sinf(now / 110.0f) * 2);
  pa::drawSitting(g, cx_ - size / 2, kStyleDogY - size / 2, sc, pa::Eyes::Happy, pa::Mouth::Smile, a,
                  cur == Stage::Champion, pose);
  if (!unlocked) {
    g->fillCircle(cx_ + 70, kStyleDogY + 50, 24, kit::kGlass);
    pa::drawIcon(g, pa::Icon::Lock, cx_ + 70, kStyleDogY + 50, 28, kDim);
  }
  kit::arrows(g, cx_, kStyleDogY, 178, rgb(200, 180, 230));
  g->setFont(kFontMed);
  txt::drawCentered(g, accessoryName(a), cx_, 352, unlocked ? kWhite : kDim);
  if (unlocked && a == m.accessory) {
    g->setFont(kFontSmallBold);
    const char* t = it ? "Indossato" : "Equipped";
    const int w = txt::width(g, t) + 56;
    g->fillRoundRect(cx_ - w / 2, 368, w, 32, 16, kit::kGlass);
    g->drawRoundRect(cx_ - w / 2, 368, w, 32, 16, kGreen);
    pa::drawIcon(g, pa::Icon::Check, cx_ - w / 2 + 20, 384, 16, kGreen);
    txt::draw(g, t, cx_ - w / 2 + 34, 390, kWhite);
  } else {
    char info[40];
    if (!unlocked && shopItem) strcpy(info, it ? "Lo trovi nel negozio" : "Available in the shop");
    else if (!unlocked) snprintf(info, sizeof(info), it ? "Si sblocca al Lv.%u" : "Unlocks at Lv.%u", need);
    else strcpy(info, it ? "Tocca Pepita per indossarlo" : "Tap Pepita to wear it");
    g->setFont(kFontSmall);
    txt::drawCentered(g, info, cx_, 390, kDim);
  }
}

void UiRenderer::drawMenu(G* g, const UiModel& m, uint32_t now) {
  for (int i = 0; i < kMenuItems; ++i) {
    int x, y;
    menuPos(i, cx_, cy_, x, y);
    kit::gradDisc(g, x, y, kMenuBtnR, rgb(64, 52, 80), rgb(24, 18, 32));
    g->drawCircle(x, y, kMenuBtnR, kit::scale(kMenu[i].color, 0.45f));
    pa::drawIcon(g, kMenu[i].icon, x, y, 34, kMenu[i].color);
  }
  kit::gradDisc(g, cx_, cy_, 82, rgb(50, 38, 62), rgb(16, 12, 22));
  pa::drawIcon(g, pa::Icon::Paw, cx_, cy_ - 34, 34, kPink);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, m.italian ? "Cosa facciamo?" : "What shall we do?", cx_, cy_ + 12, kWhite);
  g->setFont(kFontSmall);
  txt::drawCentered(g, m.italian ? "B: chiudi" : "B: close", cx_, cy_ + 38, kDim);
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
  if (age < 60000) dimFrame();   // modal: the screen behind fades to half brightness
  g->fillRoundRect(x0, y0, w, h, 28, kit::kGlass);
  g->drawRoundRect(x0, y0, w, h, 28, border);
  g->drawRoundRect(x0 + 1, y0 + 1, w - 2, h - 2, 27, kit::scale(border, 0.6f));
  g->fillCircle(cx_, y0 + 46, 34, kit::scale(border, 0.22f));
  g->drawCircle(cx_, y0 + 46, 34, kit::scale(border, 0.6f));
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
    kit::roundButton(g, cx_ - 65, by, 34, kGreen, pa::Icon::Check, 34);
    if (rem) {
      kit::roundButtonText(g, cx_ + 65, by, 34, kOrange, "+10'");
    } else {
      kit::roundButton(g, cx_ + 65, by, 34, kRed, pa::Icon::Cross, 30);
    }
  } else {
    kit::pill(g, cx_, y0 + h - 32, 96, 34, "OK", kit::kGlassHi, kit::kGlass, kWhite);
  }
}

void UiRenderer::drawVoice(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  kit::header(g, cx_, 96, pa::Icon::Mic, kPurple, it ? "Parla con Pepita" : "Talk to Pepita");
  const int my = 214;
  if (m.voiceRecording) {
    g->fillArc(cx_, cy_, 226, 220, 0, 360, rgb(40, 32, 52));
    g->fillArc(cx_, cy_, 226, 220, -90, -90 + 360 * m.voiceProgress, kPurple);
    // waveform bars on both sides of the microphone
    if (now - a_.lastWaveMs > 60) {
      a_.lastWaveMs = now;
      a_.wave[a_.waveHead] = max(0.08f, min(1.0f, m.voiceLevel * (0.6f + frand() * 0.8f)));
      a_.waveHead = (a_.waveHead + 1) % 24;
    }
    for (int i = 0; i < 7; ++i) {
      const float v = a_.wave[(a_.waveHead + 24 - 1 - i) % 24];
      const int hgt = 8 + (int)(v * (60 - i * 5));
      const uint16_t c = kit::mix(kPurple, rgb(60, 44, 90), i / 7.0f);
      g->fillRoundRect(cx_ - 84 - i * 13, my - hgt / 2, 6, hgt, 3, c);
      g->fillRoundRect(cx_ + 78 + i * 13, my - hgt / 2, 6, hgt, 3, c);
    }
    const int pulse = (int)(m.voiceLevel * 14);
    g->drawCircle(cx_, my, 64 + pulse, rgb(120, 80, 200));
    g->drawCircle(cx_, my, 65 + pulse, rgb(90, 60, 160));
    kit::gradDisc(g, cx_, my, 58, rgb(150, 96, 230), rgb(80, 40, 140));
    pa::drawIcon(g, pa::Icon::Mic, cx_, my, 56, kWhite);
    char t[12];
    const uint32_t ms = (uint32_t)(m.voiceProgress * 6000);
    snprintf(t, sizeof(t), "0:%02lu", (unsigned long)(ms / 1000));
    g->setFont(kFontMed);
    txt::drawCentered(g, t, cx_, 312, kWhite);
    g->setFont(kFontSmall);
    txt::drawCentered(g, it ? "Ti ascolto..." : "Listening...", cx_, 340, kDim);
    kit::pill(g, cx_, 384, 200, 38, it ? "Rilascia A per inviare" : "Release A to send", kRed, kit::scale(kRed, 0.7f));
  } else {
    kit::gradDisc(g, cx_, my, 58, rgb(70, 50, 110), rgb(36, 26, 60));
    pa::drawIcon(g, pa::Icon::Mic, cx_, my, 56, rgb(190, 170, 230));
    g->setFont(kFontMed);
    txt::drawCentered(g, it ? "Ci penso..." : "Thinking...", cx_, 320, kWhite);
    drawThinkingDots(g, cx_, 364, now);
  }
}

void UiRenderer::drawGame(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  const bool it = m.italian;
  if (v.phase == games::Phase::Intro || v.phase == games::Phase::Result) kit::pageBg(g, cx_, cy_, w_ / 2);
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
    kit::pill(g, cx_, 410, 150, 36, it ? "Tocca per uscire" : "Tap to exit");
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
  const int w = min(330, txt::width(g, m.toast) + 36);
  g->fillRoundRect(cx_ - w / 2, 330, w, 38, 19, kit::kGlassHi);
  g->drawRoundRect(cx_ - w / 2, 330, w, 38, 19, kPurple);
  txt::drawCentered(g, m.toast, cx_, 355, kWhite);
}

// ---- Pieces ------------------------------------------------------------------------------
// Halves the brightness of the whole canvas (behind modal cards).
void UiRenderer::dimFrame() {
  if (!sprite_) return;
  uint16_t* p = (uint16_t*)sprite_->getBuffer();
  const size_t n = (size_t)w_ * h_;
  for (size_t i = 0; i < n; ++i) {
    const uint16_t c = (uint16_t)((p[i] >> 8) | (p[i] << 8));   // canvas pixels are byte-swapped
    const uint16_t d = (c >> 1) & 0x7BEF;
    p[i] = (uint16_t)((d >> 8) | (d << 8));
  }
}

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
