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
#include "ui_fonts.h"
#include "ui_aa.h"

using pa::rgb;
using namespace uistyle;

namespace {

constexpr int kMenuR = 140;   // v3.8: hexagon of 6 buttons per page (mockup "Menu azioni")
constexpr int kMenuBtnR = 50;
constexpr int kStyleDogY = 232;   // centre of Pepita on the Style page
constexpr int kPomoCY = 226;      // centre of the Pomodoro ring
constexpr int kPomoBtnDX = 191;   // side buttons of the Pomodoro
constexpr int kNeedsDogX = -4, kNeedsDogY = 114;   // Stato page: box of the sitting dog (scale 7)
constexpr int kMemDogX = -14, kMemDogY = 112;    // Memoria page: box of the sitting dog (scale 6)


struct MenuItem {
  ic::Id icon;
  const char* it;
  const char* en;
};
const MenuItem kMenu[kMenuItems] = {
    {ic::Id::MnFood, "Pappa", "Food"},
    {ic::Id::MnBall, "Gioco", "Play"},
    {ic::Id::MnTree, "Passeggiata", "Walk"},
    {ic::Id::MnShower, "Bagnetto", "Bath"},
    {ic::Id::MnTricks, "Trucchi", "Tricks"},
    {ic::Id::MnGamepad, "Sala giochi", "Arcade"},
    {ic::Id::MnShop, "Negozio", "Shop"},
    {ic::Id::MnTrophy, "Attività", "Activities"},
    {ic::Id::MnVet, "Veterinario", "Vet"},
    {ic::Id::MnSunrise, "Buongiorno", "Briefing"},
    {ic::Id::MnMoon, "Relax", "Relax"},
    {ic::Id::MnGear, "Impostazioni", "Settings"},
};
// Menu pages, clockwise from the top. Page 1 is the mockup: bath, vet, settings,
// relax, arcade, food around "Cura Pepita".
const uint8_t kMenuSlots[kMenuPages][6] = {{3, 8, 11, 10, 5, 0}, {1, 2, 4, 6, 7, 9}};

void menuPos(int slot, int cx, int cy, int& x, int& y) {
  const float a = (-90 + slot * 60.0f) * kPi / 180;
  x = cx + (int)lroundf(cosf(a) * kMenuR);
  y = cy + 8 + (int)lroundf(sinf(a) * kMenuR);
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
  uifont::init();
  ic::begin();
  rnd::begin();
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
int UiRenderer::menuItemAt(int x, int y, int page) const {
  page = page % kMenuPages;
  for (int j = 0; j < 6; ++j) {
    int bx, by;
    menuPos(j, cx_, cy_, bx, by);
    const int dx = x - bx, dy = y - by;
    if (dx * dx + dy * dy <= (kMenuBtnR + 8) * (kMenuBtnR + 8)) return kMenuSlots[page][j];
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
  const int half = 16 * dogScale(s) - 6;
  return abs(x - cx_) < half && abs(y - homeDogCY(s)) < half;
}

int UiRenderer::styleArrowAt(int x, int y) const {
  if (abs(y - kStyleDogY) > 60) return 0;
  if (x < 120) return -1;
  if (x > w_ - 120) return 1;
  return 0;
}

bool UiRenderer::timerCenterAt(int x, int y) const {
  const int dx = x - cx_, dy = y - kPomoCY;
  return dx * dx + dy * dy < 138 * 138 || (abs(y - 390) < 32 && abs(dx) < 110);   // v3.8: "Avvia" pill
}

int UiRenderer::timerButtonAt(int x, int y) const {
  auto near = [&](int bx) { return (x - bx) * (x - bx) + (y - kPomoCY) * (y - kPomoCY) < 36 * 36; };
  if (near(cx_ - kPomoBtnDX)) return -1;
  if (near(cx_ + kPomoBtnDX)) return 1;
  return 0;
}

const char* UiRenderer::menuLabel(int i, bool it) {
  if (i < 0 || i >= kMenuItems) return "";
  return it ? kMenu[i].it : kMenu[i].en;
}

// v3.6 home mockup: a big Pepita sitting on the rug (8 = the artwork's native size).
int UiRenderer::dogScale(const PetState& s) const {
  switch (stageForLevel(levelForXp(s.xp))) {
    case Stage::Puppy: return 6;
    case Stage::Young: return 7;
    default: return 8;
  }
}

// Centre of the dog box on the home: her paws rest on the middle of the rug.
int UiRenderer::homeDogCY(const PetState& s) const { return kHomeDogFeetY - 16 * dogScale(s); }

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
  anim::setClock(now);
  updateAnim(s, m, now);
  refreshCache(now);

  G* g = sprite_ ? static_cast<G*>(sprite_) : static_cast<G*>(&M5.Display);
  if (!sprite_) M5.Display.startWrite();
  g->fillScreen(kBlack);
  av::setTarget(sprite_ ? (uint16_t*)sprite_->getBuffer() : nullptr, w_, h_);
  aa::setTarget(sprite_ ? (uint16_t*)sprite_->getBuffer() : nullptr, w_, h_);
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
    g->fillScreen(kBlack);   // v3.8: the menu sits on black (mockup)
    drawMenu(g, m, now);
  } else {
    if (m.page == Page::Home) {
      bool painted = false;
      if (!m.pixelArt && sprite_) {
        if (s.activity == Activity::Walk) {   // the walk scene happens in the park
          painted = backdrop::blit(backdrop::Id::Park, (uint16_t*)sprite_->getBuffer(), w_, h_);
          if (painted) av::setLight(av::lightFor(15, false, false));
        } else {
          const bool talkingNow = s.thinking || (now - a_.replyShownMs < kReplyFreshMs && a_.replySeq != 0);
          const char* rn = renderName(s, m);   // v3.9: the sleeping render brings its own cushion
          painted = drawRoom(g, m, now, (s.activity != Activity::None && s.activity != Activity::Talk && !talkingNow) ||
                                            (rn && !strcmp(rn, "stanca")));
        }
      }
      if (!painted) drawSky(g, m, now);
    } else if (m.page == Page::Needs || m.page == Page::Agenda || m.page == Page::Tools ||
               m.page == Page::Timer || m.page == Page::Memory || m.page == Page::Progress) {
      g->fillScreen(kBlack);   // v3.7: the daily-life pages sit on pure black, like the mockups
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
      case Page::Progress: drawProgress(g, s, m); break;
      default: break;
    }
    if (!talking && m.page != Page::Home) drawPageDots(g, m);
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
  // v3.8 (mockup): Wi-Fi, big clock, battery only when it matters. y = clock baseline.
  ic::draw(m.wifiOn ? ic::Id::Wifi : ic::Id::WifiOff, cx_ - 78, y - 11);
  if (m.night) ic::draw(ic::Id::MoonSmall, cx_ - 112, y - 12);
  g->setFont(kFHead);
  char hm[6];
  if (m.timeValid) snprintf(hm, sizeof(hm), "%02u:%02u", m.hour, m.minute);
  else strcpy(hm, "--:--");
  txt::drawCentered(g, hm, cx_ + 4, y, kWhite);
  const bool showBatt = m.battery < 0 || m.battery < 20 || m.charging || m.page != Page::Home;
  const float bx = cx_ + 62, by = y - 20, bw = 30, bh = 15;
  if (showBatt) {
    aa::rrectStroke(bx, by, bw, bh, 4, 1.8f, aa::rgb(255, 255, 255));
    aa::rrect(bx + bw + 1, by + 4.5f, 3, 6, 1.2f, aa::rgb(255, 255, 255), aa::rgb(255, 255, 255));
    if (m.battery >= 0) {
      const uint32_t c = m.battery < 20 ? aa::rgb(250, 80, 80) : (m.charging ? aa::rgb(110, 230, 130) : aa::rgb(255, 255, 255));
      aa::rrect(bx + 3.5f, by + 3.5f, max(2.0f, (bw - 7) * m.battery / 100.0f), bh - 7, 1.5f, c, c);
    }
    if (m.charging) ic::draw(ic::Id::Bolt, (int)(bx + bw + 20), (int)(by + 7));
  }
  if (m.muted) {
    g->setFont(kFTiny);
    txt::draw(g, "x", (int)bx + (showBatt ? 40 : 8), y - 6, kDim);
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
  // v3.8 (mockups): small white dot for the current page, grey for the others
  const int n = (int)Page::Count, gap = 16;
  for (int i = 0; i < n; ++i) {
    const bool on = i == (int)m.page;
    const uint32_t c = on ? aa::rgb(255, 255, 255) : aa::rgb(110, 106, 118);
    aa::disc(cx_ - (n - 1) * gap / 2.0f + i * gap, 444, on ? 4.6f : 3.8f, c, c);
  }
  (void)g;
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
  if (allowScene && !inPark && (act == Activity::None || act == Activity::Talk)) drawDecor(g, pcx, ground, size);

  // ---- Sleeping on the cushion (night, or napping) ----
  if (act == Activity::None && (s.asleep || m.dnd || (m.night && s.mood == Mood::Sleepy))) {
    sc = min(sc, 7);   // curled up on the rug, as big as in the mockup
    const int w = 36 * sc, h = 18 * sc;
    cy = ground - h / 2 - 2 * sc;
    if (pg.cushion) pa::drawCushion(g, cx, cy + h / 2 - sc, w + 30, h / 2 + 34, pg.cushion);
    pa::drawSleeping(g, cx - w / 2, cy - h / 2 + bob / 2, sc);
    // "z z Z" rising to the right, as in the mockup
    g->setFont(kFTitle);
    txt::draw(g, "z", cx + 88, cy - h / 2 - 14, kWhite);
    g->setFont(kFHead);
    txt::draw(g, "z", cx + 114, cy - h / 2 - 34, kWhite);
    txt::draw(g, "Z", cx + 140, cy - h / 2 - 58, kWhite);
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
    const int x = cx - w / 2, y = (inPark ? cy - h / 2 : ground - h) + hop;   // paws on the rug
    pa::drawRun(g, x, y, sc, frame);
    if (walk) {  // leash from the collar to the top right
      const int lx = x + 24 * sc, ly = y + 11 * sc;
      if (m.pixelArt) for (int t = 0; t < 3; ++t) g->drawLine(lx + t, ly, cx + 150 + t, cy - 150, kRed);
      else aa::line(lx, ly, cx + 170, cy - 170, 5, aa::rgb(220, 40, 50));
    } else {
      const float p = (since % 900) / 900.0f;
      const int bx = x + w + 10 + (int)(p * 30);
      const int byy = cy + h / 2 - 30 - (int)(fabsf(sinf(p * kPi * 2)) * 70);
      if (m.pixelArt) pa::drawTennisBall(g, min(bx, cx + 160), byy, 14);
      else ic::draw(ic::Id::RedBall, x + w + 8, ground - 30);   // mockup: red ball at her nose
    }
    return;
  }

  // ---- Tricks ----
  if (act == Activity::Trick) {
    const int w = 36 * sc, h = 24 * sc;
    const Trick tr = (Trick)s.trick;
    if (tr == Trick::Roll || tr == Trick::Spin || tr == Trick::PlayDead) {
      const int x = cx - w / 2, y = ground - h - 2 * sc;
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
        if (!m.pixelArt) {   // mockup: white swooshes around her
          aa::arc(cx - 20, y + h / 2, size * 0.34f, 3.5f, 250, 340, aa::rgb(240, 240, 248), 210);
          aa::arc(cx + 20, y + h / 2 + 6, size * 0.36f, 3.5f, 100, 165, aa::rgb(240, 240, 248), 210);
        }
      } else {  // play dead: belly up, still, little stars
        pa::drawRun(g, x, y + 14, sc, 2, false, true);
        if (m.pixelArt) {
          for (int i = 0; i < 3; ++i) {
            const float a = now / 300.0f + i * 2.1f;
            pa::drawIcon(g, pa::Icon::Star, cx + 40 + (int)(cosf(a) * 30), y - 4 + (int)(sinf(a) * 10), 14, kYellow);
          }
        } else {
          ic::draw(ic::Id::Star, cx - 70, y - 30);   // mockup: one star above her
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
      if (m.pixelArt) g->fillEllipse(cx, ground + 4, size / 3 - (int)lift / 4, 6, kFaint);
      else av::shadow(cx, ground - 4, size / 3 - (int)lift / 3, 10, (uint8_t)(170 - lift));
    } else if (tr == Trick::Bark) {
      const bool open = (since / 250) & 1;
      mo = open ? pa::Mouth::Open : pa::Mouth::Smile;
      e = pa::Eyes::Big;
      if (open && m.pixelArt) {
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
    if (!m.pixelArt && tr != Trick::Sit) {   // mockup marks: yellow dashes by the paw / mouth, pink ones when jumping
      const float yy = yTop + size / 5;
      for (int i = 0; i < 3; ++i) {
        const float a = (tr == Trick::Jump ? -30 + (i - 1) * 30 : 50 + (i - 1) * 32) * kPi / 180;
        const float px = tr == Trick::Jump ? cx + size * 0.30f : cx + size * 0.42f;
        const float py = tr == Trick::Paw ? yy + size * 0.18f : yy;
        aa::line(px + sinf(a) * 18, py - cosf(a) * 18, px + sinf(a) * 38, py - cosf(a) * 38, 6,
                 tr == Trick::Jump ? aa::rgb(255, 120, 170) : aa::rgb(255, 214, 50));
      }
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
    pose.thermometer = m.pixelArt;   // v3.8: ice bag + thermometer beside her instead
    pose.sweat = m.pixelArt;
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

  // ---- Scene props in front / around (v3.8: glossy illustrations of the mockup) ----
  if (m.pixelArt) {   // the old pixel art keeps its simple props
    if (act == Activity::Eat) pa::drawIcon(g, pa::Icon::Bowl, cx + size / 2 - 3 * sc, ground - 3 * sc, 9 * sc, kRed);
    else if (act == Activity::Gift) pa::drawGift(g, cx + size / 2 + 12, ground - 18, 42);
    return;
  }
  const int headTop = y + size / 5;   // top of her head in the avatar box
  auto yellowDashes = [&](float px, float py, float baseAng, uint32_t col) {   // "excited" marks
    for (int i = 0; i < 3; ++i) {
      const float a = (baseAng + (i - 1) * 32) * kPi / 180;
      aa::line(px + sinf(a) * 18, py - cosf(a) * 18, px + sinf(a) * 36, py - cosf(a) * 36, 6, col);
    }
  };
  if (act == Activity::Eat) {   // pink bowl with kibble in front of her, two hearts
    aa::shadow(cx + 18, ground + 2, 78, 10, 150);
    ic::draw(ic::Id::BowlPinkBig, cx + 18, ground - 22);
    ic::draw(ic::Id::Heart, cx + 132, headTop - 8);
    ic::draw(ic::Id::HeartSmall, cx + 152, headTop + 44);
  } else if (act == Activity::Bath) {   // white tub with foam, soap bubbles around
    ic::draw(ic::Id::Tub, cx, ground - 56);
    static const int16_t kB[][3] = {{-148, -70, 1}, {-122, -42, 0}, {-158, -8, 0}, {104, -178, 1}, {142, -136, 1},
                                    {120, -96, 0}, {-98, -150, 0}, {160, -60, 0}};
    for (auto& b : kB) ic::draw(b[2] ? ic::Id::Bubble : ic::Id::BubbleSmall, cx + b[0], ground + b[1] - 60);
  } else if (act == Activity::Vet) {   // stethoscope on her chest, first-aid kit, a heart
    const float nx = cx, ny = y + size * 0.62f;
    aa::arc(nx, ny - 26, 34, 4, 120, 240, aa::rgb(70, 70, 80));
    aa::line(nx - 30, ny - 9, nx - 22, ny + 26, 4, aa::rgb(70, 70, 80));
    aa::disc(nx - 22, ny + 32, 9, aa::rgb(220, 224, 232), aa::rgb(150, 156, 170));
    aa::disc(nx - 22, ny + 32, 4, aa::rgb(120, 126, 140), aa::rgb(90, 96, 110));
    aa::shadow(cx + 118, ground + 2, 58, 9, 150);
    ic::draw(ic::Id::Medkit, cx + 118, ground - 42);
    ic::draw(ic::Id::HeartSmall, cx + 74, headTop + 38);
  } else if (act == Activity::Welcome) {   // two pink hearts either side
    ic::draw(ic::Id::HeartSmall, cx - 128, headTop + 92);
    ic::draw(ic::Id::Heart, cx + 132, headTop + 14);
  } else if (act == Activity::Gift) {   // big gift in front of her, sparkles
    aa::shadow(cx, ground + 2, 80, 10, 150);
    ic::draw(ic::Id::GiftBig, cx, ground - 56);
    ic::draw(ic::Id::Sparkle, cx - 140, headTop + 56);
    ic::draw(ic::Id::SparkleSmall, cx - 118, headTop + 100);
    ic::draw(ic::Id::Sparkle, cx + 136, headTop + 24);
    ic::draw(ic::Id::SparkleSmall, cx + 152, headTop + 70);
  } else if (act == Activity::None && q == Quirk::None) {
    // Mood marks of the "Stati e umori" mockup row.
    if (s.sick) {   // ice bag on her head, thermometer beside her
      ic::draw(ic::Id::IceBag, cx, headTop - 10);
      ic::draw(ic::Id::Thermometer, cx + 128, headTop + 50);
    } else if (s.mood == Mood::Happy) {
      ic::draw(ic::Id::Heart, cx + 96, headTop - 24);
    } else if (s.mood == Mood::Hungry) {
      ic::draw(ic::Id::Thought, cx + 92, headTop - 30);
    } else if (s.mood == Mood::Curious || s.mood == Mood::Alert) {
      const float qx = cx + 100, qy = headTop - 30;
      const uint32_t yc = aa::rgb(255, 214, 50);
      if (s.mood == Mood::Alert) {
        aa::line(qx, qy - 22, qx - 2, qy + 10, 10, yc);
        aa::disc(qx - 3, qy + 26, 6, yc, yc);
      } else {
        aa::arc(qx, qy - 12, 14, 9, -75, 175, yc);
        aa::line(qx + 1, qy + 2, qx, qy + 12, 9, yc);
        aa::disc(qx, qy + 28, 6, yc, yc);
      }
    }
  }
  (void)yellowDashes;
}


// ---- v3.9: Pepita as in the mockups ---------------------------------------------------------
// Name of the mockup render for what Pepita is doing (tools/render_lab), or nullptr.
const char* UiRenderer::renderName(const PetState& s, const UiModel& m) const {
  if (m.pixelArt) return nullptr;
  const char* n = nullptr;
  switch (s.activity) {
    case Activity::Walk: n = "passeggiata"; break;
    case Activity::Play: n = "gioca"; break;
    case Activity::Eat: n = "mangia"; break;
    case Activity::Bath: n = "bagnetto"; break;
    case Activity::Vet: n = "veterinario"; break;
    case Activity::Welcome: n = "bentornato"; break;
    case Activity::Gift: n = "regalo"; break;
    case Activity::Trick: {
      static const char* const kT[] = {"seduta", "zampa", "rotola", "salta", "abbaia", "gira", "morto"};
      n = s.trick >= 1 && s.trick <= 7 ? kT[s.trick - 1] : "seduta";
      break;
    }
    default: {
      uint8_t acc = m.accessory;
      if (c_.wx.valid && weather::wet(c_.wx) && progress::ownsAccessory(8)) acc = 8;   // raincoat in the rain
      if (sleepingPose(s, m)) n = "stanca";
      else if (s.sick) n = "malata";
      else if (s.mood == Mood::Hungry) n = "affamata";
      else if (s.mood == Mood::Sleepy) n = "stanca";
      else if (s.mood == Mood::Alert) n = "allerta";
      // Christmas: "normale" + the Santa hat of the mockup, also when she is just happy or curious
      else if (eventHat_ == (uint8_t)pa::EventHat::Santa && (acc <= 3 || acc == 7)) n = "natale";
      else if (s.mood == Mood::Happy) n = "felice";
      else if (s.mood == Mood::Curious) n = "curiosa";
      else if (acc >= 4 && acc <= 8) {
        static const char* const kA[] = {"acc4", "acc5", "acc6", "acc7", "acc8"};
        n = kA[acc - 4];
      } else n = "normale";
      break;
    }
  }
  return rnd::has(n) ? n : nullptr;
}

bool UiRenderer::sleepingPose(const PetState& s, const UiModel& m) const {
  return s.activity == Activity::None && (s.asleep || m.dnd || (m.night && s.mood == Mood::Sleepy));
}

// Pepita cut from the mockup at the mockup's place, then the marks and props of
// that mockup screen that are not part of the picture. Static (no animation).
bool UiRenderer::drawRenderScene(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const char* n = renderName(s, m);
  if (!n) return false;
  // Christmas: the whole home Pepita with the hat cut from the mockup's "Evento" close-up
  const bool santa = !strcmp(n, "natale") && rnd::has("santa") && rnd::has("normale");
  if (santa) n = "normale";
  int bx, by, bw, bh;
  rnd::box(n, bx, by, bw, bh);
  if (!strncmp(n, "acc", 3)) {   // drawn at 0.72 with her paws where the home pose has them
    bw = (int)(bw * 0.72f), bh = (int)(bh * 0.72f);
    bx = 235 - bw / 2, by = 383 - bh;
  }
  const int ground = by + bh, cx = bx + bw / 2;
  const Activity act = s.activity;
  const bool inPark = act == Activity::Walk && sprite_;
  if (!inPark) drawEventScene(g, m, cx, ground, 256, now, false);
  const bool sitting = act == Activity::None || act == Activity::Talk || act == Activity::Welcome || act == Activity::Gift ||
                       act == Activity::Vet || act == Activity::Trick;
  if (sitting && strcmp(n, "stanca") && strcmp(n, "rotola") && strcmp(n, "morto"))
    av::shadow(cx, ground - 6, bw * 0.36f, 9, 150);   // contact shadow on the floor
  // props that stand behind her
  if (act == Activity::Vet) {
    aa::shadow(352, 346, 54, 8, 150);
    ic::draw(ic::Id::Medkit, 352, 308);
  }
  // v3.10: the asset pack's animation of this state, where the pack has it
  // (its frames stand on the render's ground line); else the static render
  static const struct { const char* render; anim::Pet pet; } kAnimOf[] = {
      {"normale", anim::Pet::Idle},     {"felice", anim::Pet::Happy}, {"curiosa", anim::Pet::Curious},
      {"mangia", anim::Pet::Eating},    {"stanca", anim::Pet::Sleeping}, {"salta", anim::Pet::Jumping},
      {"abbaia", anim::Pet::Barking}};
  bool animated = false;
  if (!santa)   // the Santa hat is fitted on the static "normale"
    for (const auto& a : kAnimOf)
      if (!strcmp(n, a.render) && petAnim_.play(a.pet, now)) {
        petAnim_.update(now);
        animated = petAnim_.draw(cx, ground, anim::kToRender);
        break;
      }
  if (!animated) petAnim_.stop();
  if (animated) {
  } else if (!strncmp(n, "acc", 3)) rnd::drawScaled(n, 235, 383, 0.72f);   // accessory close-ups at the size of the home pose
  else rnd::draw(n);
  if (santa) {
    rnd::draw("santa");
    if (s.mood == Mood::Happy) ic::draw(ic::Id::Heart, 330, 146);
  }
  const uint32_t yc = aa::rgb(255, 214, 50);
  auto dashes = [&](float px, float py, float baseAng, uint32_t col) {   // "excited" marks
    for (int i = 0; i < 3; ++i) {
      const float a = (baseAng + (i - 1) * 32) * kPi / 180;
      aa::line(px + sinf(a) * 14, py - cosf(a) * 14, px + sinf(a) * 32, py - cosf(a) * 32, 6, col);
    }
  };
  if (!strcmp(n, "felice")) {
    ic::draw(ic::Id::Heart, 330, 146);
  } else if (!strcmp(n, "curiosa")) {
    const float qx = 334, qy = 150;
    aa::arc(qx, qy - 12, 14, 9, -75, 175, yc);
    aa::line(qx + 1, qy + 2, qx, qy + 12, 9, yc);
    aa::disc(qx, qy + 28, 6, yc, yc);
  } else if (!strcmp(n, "affamata")) {
    ic::draw(ic::Id::Thought, 336, 150);
  } else if (!strcmp(n, "allerta")) {
    aa::line(336, 126, 334, 158, 10, yc);
    aa::disc(333, 174, 6, yc, yc);
  } else if (!strcmp(n, "malata")) {
    ic::draw(ic::Id::Thermometer, 358, 176);
  } else if (!strcmp(n, "stanca")) {
    g->setFont(kFTitle);
    txt::draw(g, "z", 296, 214, kWhite);
    g->setFont(kFHead);
    txt::draw(g, "z", 320, 194, kWhite);
    txt::draw(g, "Z", 346, 172, kWhite);
  } else if (!strcmp(n, "mangia")) {
    ic::draw(ic::Id::Heart, 368, 140);
    ic::draw(ic::Id::HeartSmall, 392, 200);
  } else if (!strcmp(n, "bagnetto")) {
    static const int16_t kB[][3] = {{92, 250, 1}, {118, 286, 0}, {84, 330, 0}, {330, 170, 1}, {372, 206, 1},
                                    {352, 246, 0}, {142, 176, 0}, {386, 292, 0}};
    for (auto& b : kB) ic::draw(b[2] ? ic::Id::Bubble : ic::Id::BubbleSmall, b[0], b[1]);
  } else if (!strcmp(n, "veterinario")) {
    ic::draw(ic::Id::HeartSmall, 318, 168);
  } else if (!strcmp(n, "bentornato")) {
    ic::draw(ic::Id::HeartSmall, 76, 230);
    ic::draw(ic::Id::Heart, 376, 140);
  } else if (!strcmp(n, "regalo")) {
    ic::draw(ic::Id::Sparkle, 96, 216);
    ic::draw(ic::Id::SparkleSmall, 118, 256);
    ic::draw(ic::Id::Sparkle, 370, 150);
    ic::draw(ic::Id::SparkleSmall, 386, 196);
  } else if (!strcmp(n, "passeggiata")) {
    aa::line(bx + bw * 0.62f, by + bh * 0.36f, 420, 96, 5, aa::rgb(220, 40, 50));   // the leash up to your hand
  } else if (!strcmp(n, "zampa")) {
    dashes(352, 222, 60, yc);
  } else if (!strcmp(n, "abbaia")) {
    dashes(334, 176, 50, yc);
  } else if (!strcmp(n, "salta")) {
    dashes(318, 160, 30, aa::rgb(255, 120, 170));
  } else if (!strcmp(n, "morto")) {
    ic::draw(ic::Id::Star, 152, 212);
  }
  if (!inPark) drawEventScene(g, m, cx, ground, 256, now, true);
  return true;
}

// ---- Screens ---------------------------------------------------------------------------------
void UiRenderer::drawHome(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool scene = s.activity != Activity::None && s.activity != Activity::Talk;
  const bool trick = s.activity == Activity::Trick;
  const bool bubble = scene && now - a_.replyShownMs < kReplyFreshMs && a_.replySeq != 0;
  // Care scenes have their own big title (mockup); home, states and tricks the status bar.
  if (!scene || trick) drawStatusBar(g, m, 58);
  if (!m.night && (!scene || trick)) drawWeatherBadge(g, cx_, 101);
  if (!scene && drawClipIfAny(g, s.mood, now)) {
    // MJPEG clip replaces the dog
  } else {
    const int feet = scene && !trick ? kSceneDogFeetY : kHomeDogFeetY;
    // Scenes and tricks show her a little closer (bigger), as in the mockup.
    const int dsc = scene && !m.pixelArt && s.activity != Activity::Walk ? min(8, dogScale(s) + 1) : dogScale(s);
    const int dx = cx_ + (int)lroundf(parX_ * 6), dy = feet - 16 * dsc + (int)lroundf(parY_ * 4);
    if (!m.pixelArt && sprite_ && s.activity == Activity::None && !renderName(s, m)) {   // soft contact shadow on the rug
      av::shadow(dx, kHomeDogFeetY - 4, 13 * dogScale(s), 3 * dogScale(s) / 2 + 4, 150);
    }
    if (m.pixelArt || !drawRenderScene(g, s, m, now)) drawDogScene(g, s, m, dx, dy, dsc, now, true);
  }
  if (m.pixelArt) drawWeatherFx(g, m, now);   // the room shows the weather through its window
  if (bubble) {
    drawBubble(g, s.last_reply, 84, 2, a_.replyShownMs, now, true);
  }
  // The home is just the room and Pepita (mockup): name, level and wellbeing
  // live on the Stato page. Scenes get their header.
  if (scene) drawSceneHeader(g, s, m, now);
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
  const int sc = 4, size = 32 * sc, cy = kHomeDogFeetY - 16 * sc + 4;   // sitting on the rug
  pa::drawSitting(g, cx_ - size / 2, cy - size / 2, sc, e,
                  typing && ((now / 160) & 1) ? pa::Mouth::Open : pa::Mouth::Smile, m.accessory,
                  stageForLevel(levelForXp(s.xp)) == Stage::Champion);
  drawWaveform(g, 424, typing ? 0.5f + 0.5f * sinf(now / 90.0f) : 0.05f, typing || s.thinking, now);
}

void UiRenderer::bar(G* g, int x, int y, int w, int h, uint8_t v, uint16_t c) {
  g->fillRoundRect(x, y, w, h, h / 2, kFaint);
  const int fw = max(h, w * v / 100);
  if (v > 0) g->fillRoundRect(x, y, fw, h, h / 2, c);
}

void UiRenderer::drawNeeds(G* g, const PetState& s, const UiModel& m) {
  const bool it = m.italian;
  // Name in serif with a pink paw.
  g->setFont(kFSerif);
  const int tw = txt::width(g, m.petName);
  const int nx = cx_ - (tw + 12 + ic::width(ic::Id::PawBig)) / 2;
  txt::draw(g, m.petName, nx, 54, kWhite);
  ic::draw(ic::Id::PawBig, nx + tw + 12 + ic::width(ic::Id::PawBig) / 2, 41);
  // "Lv.5 Giovane" chip with a yellow border.
  const uint8_t lvl = levelForXp(s.xp);
  char lv[12];
  snprintf(lv, sizeof(lv), "Lv.%u", lvl);
  const char* stg = stageName(stageForLevel(lvl), it);
  g->setFont(kFBig);
  const int w1 = txt::width(g, lv);
  g->setFont(kFSmall);
  const int w2 = txt::width(g, stg);
  const int cw = w1 + w2 + 42;
  aa::rrect(cx_ - cw / 2, 70, cw, 33, 16.5f, aa::rgb(22, 20, 12), aa::rgb(14, 12, 8));
  aa::rrectStroke(cx_ - cw / 2, 70, cw, 33, 16.5f, 2.2f, aa::rgb(242, 204, 64));
  g->setFont(kFBig);
  txt::draw(g, lv, cx_ - cw / 2 + 17, 94, rgb(250, 214, 72));
  g->setFont(kFSmall);
  txt::draw(g, stg, cx_ - cw / 2 + 25 + w1, 93, kWhite);
  // Pepita on the left, big, with a soft shadow on the floor.
  aa::shadow(108, 336, 92, 12, 170);
  pa::Pose pose;
  pose.tail = (int8_t)roundf(sinf(millis() / 120.0f) * 2);
  const bool sad = wellbeing(s) < 40;
  pa::drawSitting(g, kNeedsDogX, kNeedsDogY, 7, sad ? pa::Eyes::Sad : pa::Eyes::Happy,
                  sad ? pa::Mouth::Smile : pa::Mouth::Tongue, m.accessory, stageForLevel(lvl) == Stage::Champion, pose);
  struct Row {
    ic::Id icon;
    const char* it;
    const char* en;
    uint8_t v;
    uint32_t top, bottom;
  } rows[] = {
      {ic::Id::Smile, "Felicità", "Happiness", s.happiness, aa::rgb(120, 234, 128), aa::rgb(72, 204, 98)},
      {ic::Id::Bowl, "Sazietà", "Fullness", (uint8_t)(100 - s.hunger), aa::rgb(255, 216, 84), aa::rgb(246, 182, 40)},
      {ic::Id::Bolt, "Energia", "Energy", s.energy, aa::rgb(190, 136, 252), aa::rgb(152, 98, 232)},
      {ic::Id::Drop, "Igiene", "Hygiene", s.hygiene, aa::rgb(116, 194, 255), aa::rgb(72, 152, 242)},
      {ic::Id::Heart, "Legame", "Bond", s.bond, aa::rgb(255, 124, 178), aa::rgb(242, 82, 146)},
  };
  for (int i = 0; i < 5; ++i) {
    const int y = 134 + i * 87 / 2;
    ic::draw(rows[i].icon, 216, y);
    g->setFont(kFSmall);
    txt::draw(g, it ? rows[i].it : rows[i].en, 251, y - 3, kWhite);
    aa::rrect(251, y + 6, 131, 12, 6, aa::rgb(60, 58, 66), aa::rgb(50, 48, 56));
    const int fw = max(12, 131 * rows[i].v / 100);
    if (rows[i].v > 0) aa::rrect(251, y + 6, fw, 12, 6, rows[i].top, rows[i].bottom);
    char pct[6];
    snprintf(pct, sizeof(pct), "%u%%", rows[i].v);
    const bool low = i < 4 && rows[i].v < LOW_STAT_THRESHOLD;
    txt::draw(g, pct, 434 - txt::width(g, pct), y + 6, low ? kRed : kWhite);
  }
  aa::line(65, 346, 410, 346, 1.4f, aa::rgb(74, 72, 80));
  // XP | coins | streak
  const uint32_t a = xpForLevel(lvl), b = xpForLevel(lvl + 1);
  char line[32];
  snprintf(line, sizeof(line), "%lu / %lu XP", (unsigned long)(s.xp - a), (unsigned long)(b - a));
  g->setFont(kFSmallB);
  txt::drawCentered(g, line, 153, 378, kWhite);
  aa::rrect(92, 386, 121, 11, 5.5f, aa::rgb(60, 58, 66), aa::rgb(50, 48, 56));
  const int xw = (int)(121 * min(1.0f, (float)(s.xp - a) / max<uint32_t>(1, b - a)));
  if (xw > 0) aa::rrect(92, 386, max(11, xw), 11, 5.5f, aa::rgb(255, 120, 170), aa::rgb(240, 84, 142));
  aa::line(228, 362, 228, 400, 1.4f, aa::rgb(92, 90, 98));
  aa::line(317, 362, 317, 400, 1.4f, aa::rgb(92, 90, 98));
  const progress::State pg = progress::get();
  snprintf(line, sizeof(line), "%lu", (unsigned long)pg.coins);
  ic::draw(ic::Id::Coin, 257, 382);
  txt::draw(g, line, 275, 389, kWhite);
  ic::draw(ic::Id::Flame, 341, 381);
  snprintf(line, sizeof(line), it ? "%u gg" : "%u d", pg.streak);
  txt::draw(g, line, 358, 389, kWhite);
  if (s.sick) {
    g->setFont(kFTiny);
    txt::drawCentered(g, it ? "Malata: portala dal veterinario!" : "Sick: see the vet!", cx_, 420, kRed);
  }
}

void UiRenderer::drawMemory(G* g, const PetState& s, const UiModel& m) {
  const bool it = m.italian;
  kit::title(g, cx_, 56, ic::Id::Brain, it ? "Memoria" : "Memory");
  g->setFont(kFBig);
  txt::draw(g, it ? "Ricorda:" : "Remembers:", 183, 98, rgb(250, 214, 72));
  // Pepita leaning on a ledge, hearts floating by her head.
  aa::rrect(-10, 297, 190, 14, 6, aa::rgb(54, 32, 64), aa::rgb(30, 18, 38));
  aa::shadow(90, 300, 86, 8, 120);
  pa::Pose pose;
  pose.tail = (int8_t)roundf(sinf(millis() / 120.0f) * 2);
  pa::drawSitting(g, kMemDogX, kMemDogY, 6, pa::Eyes::Happy, pa::Mouth::Tongue, m.accessory,
                  stageForLevel(levelForXp(s.xp)) == Stage::Champion, pose);
  ic::draw(ic::Id::HeartsOutline, 128, 134);
  if (s.fact_count == 0) {
    g->setFont(kFSmall);
    txt::wrap(g, it ? "Ancora niente... tieni premuto A e parlami di te!"
                    : "Nothing yet... hold A and tell me about you!",
              308, cy_, 222, 150, 22, 5, kDim, 9999, true, 230);
  }
  int y = 115;
  for (uint8_t i = 0; i < s.fact_count && i < MAX_FACTS; ++i) {
    g->setFont(kFFact);
    const int x0 = 162;
    char l1[96], l2[96];
    // Width first from the chord of a single-line card.
    int x1 = min(452, cx_ + min(kit::chord(232, cy_, y), kit::chord(232, cy_, y + 40)) - 4);
    const int lines = kit::split2(g, s.facts[i], l1, l2, sizeof(l1), x1 - x0 - 60);
    const int h = lines == 2 ? 48 : 40;
    if (y + h > 300) break;
    x1 = min(452, cx_ + min(kit::chord(232, cy_, y), kit::chord(232, cy_, y + h)) - 4);
    aa::rrect(x0, y, x1 - x0, h, 20, aa::rgb(56, 48, 64), aa::rgb(42, 36, 50));
    aa::rrectStroke(x0, y, x1 - x0, h, 20, 1.2f, aa::rgb(76, 66, 88), 160);
    ic::draw(ic::Id::HeartSmall, x0 + 30, y + h / 2);
    if (lines == 2) {
      txt::draw(g, l1, x0 + 52, y + 21, kWhite);
      txt::draw(g, l2, x0 + 52, y + 40, kWhite);
    } else {
      txt::draw(g, l1, x0 + 52, y + h / 2 + 6, kWhite);
    }
    y += h + 5;
  }
  aa::line(45, 316, 418, 316, 1.6f, aa::rgb(104, 102, 110));
  // "Carattere: curiosa e birichina"
  const char* tr = trait(stageForLevel(levelForXp(s.xp)), it);
  const char* colon = strchr(tr, ':');
  ic::draw(ic::Id::Paw, 107, 346);
  g->setFont(kFSmallB);
  if (colon) {
    char head[24];
    strlcpy(head, tr, min<size_t>(sizeof(head), colon - tr + 2));
    g->setFont(kFLabel);
    txt::draw(g, head, 136, 354, rgb(250, 214, 72));
    const int wh = txt::width(g, head);
    g->setFont(kFBody);
    char rest[64];
    kit::fit(g, colon + 1, rest, sizeof(rest), 424 - 140 - wh);
    txt::draw(g, rest, 136 + wh + 4, 354, kWhite);
  } else {
    txt::draw(g, tr, 136, 353, rgb(250, 214, 72));
  }
  ic::draw(ic::Id::Star, 108, 384);
  g->setFont(kFLabel);
  const char* tl = it ? "Trucchi fatti:" : "Tricks done:";
  txt::draw(g, tl, 136, 391, rgb(250, 214, 72));
  const int wt = txt::width(g, tl);
  char n[8];
  snprintf(n, sizeof(n), "%u", s.tricks_done);
  g->setFont(kFBig);
  txt::draw(g, n, 136 + wt + 10, 392, kWhite);
}

void UiRenderer::drawTimer(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const bool on = m.pomo != companion::Pomo::Off;
  const bool work = m.pomo == companion::Pomo::Work;
  const uint32_t c = work || !on ? aa::rgb(248, 94, 152) : aa::rgb(80, 214, 120);
  const float frac = on ? (float)m.pomoRemainS / (float)max<uint32_t>(1, m.pomoTotalS) : 1.0f;
  if (!on) {   // v3.8 idle, mockup "Tutte le schermate": big tomato, "25 min", "Avvia"
    kit::headTitle(g, cx_, 72, ic::Id::TomatoSmall, "Pomodoro");
    aa::shadow(cx_, 286, 80, 12, 150);
    ic::draw(ic::Id::TomatoBig, cx_, 196);
    char t[16];
    snprintf(t, sizeof(t), "%lu min", (unsigned long)(m.pomoTotalS >= 60 ? m.pomoTotalS / 60 : 25));
    g->setFont(kFHead);
    txt::drawCentered(g, t, cx_, 340, kWhite);
    kit::pinkPill(g, cx_, 390, it ? "Avvia" : "Start", 54, 170);
    (void)now;
    return;
  }
  kit::title(g, cx_, 57, ic::Id::Tomato, "Pomodoro");
  const int cy = kPomoCY;
  aa::ring(cx_, cy, 153, 14, aa::rgb(58, 48, 70));
  if (frac > 0) aa::arc(cx_, cy, 146, 14, 0, 360 * frac, c);
  if (on && work) ic::draw(ic::Id::Laptop, cx_, cy - 93);
  else if (on) pa::drawIcon(g, pa::Icon::Coffee, cx_, cy - 93, 36, rgb(130, 230, 160));
  else ic::draw(ic::Id::Tomato, cx_, cy - 93);
  g->setFont(kFBody);
  txt::drawCentered(g, !on ? (it ? "Pronto?" : "Ready?") : (work ? (it ? "Concentrazione" : "Focus") : (it ? "Pausa" : "Break")),
                    cx_, cy - 44, kWhite);
  char t[8];
  const uint32_t r = on ? m.pomoRemainS : (uint32_t)m.pomoTotalS;
  snprintf(t, sizeof(t), "%02lu:%02lu", (unsigned long)(r / 60), (unsigned long)(r % 60));
  g->setFont(kFDigits);
  txt::drawCentered(g, on ? t : "25:00", cx_, cy + 25, kWhite);
  // "Sessione 2 di 4" with the numbers in pink.
  const int session = min<int>(m.pomoDone + (on && work ? 1 : 0), 99);
  const int total = max(4, session);
  char n1[6], n2[6];
  snprintf(n1, sizeof(n1), "%d", max(1, session));
  snprintf(n2, sizeof(n2), "%d", total);
  const char* p1 = it ? "Sessione " : "Session ";
  const char* p2 = it ? " di " : " of ";
  g->setFont(kFSmall);
  const int sw = txt::width(g, p1) + txt::width(g, n1) + txt::width(g, p2) + txt::width(g, n2);
  int x = cx_ - sw / 2;
  const uint16_t pink = rgb(248, 110, 166);
  txt::draw(g, p1, x, cy + 69, kWhite);
  x += txt::width(g, p1);
  txt::draw(g, n1, x, cy + 69, pink);
  x += txt::width(g, n1);
  txt::draw(g, p2, x, cy + 69, kWhite);
  x += txt::width(g, p2);
  txt::draw(g, n2, x, cy + 69, pink);
  const int shown = min(total, 6);
  for (int i = 0; i < shown; ++i) {
    const int tx = cx_ - (shown - 1) * 39 / 2 + i * 39;
    ic::draw(i < max(1, session) && (on || i < m.pomoDone) ? ic::Id::TomatoSmall : ic::Id::TomatoOff, tx, cy + 92);
  }
  // Side buttons: pause/start and stop.
  for (int sx : {-1, 1}) {
    const int bx = cx_ + sx * kPomoBtnDX;
    aa::disc(bx, cy, 31, aa::rgb(70, 44, 64), aa::rgb(44, 28, 42));
    aa::ring(bx, cy, 31, 2.2f, aa::rgb(124, 86, 114));
  }
  if (on) {
    ic::draw(ic::Id::PausePink, cx_ - kPomoBtnDX, cy);
  } else {
    const int bx = cx_ - kPomoBtnDX;
    aa::tri(bx - 7, cy - 11, bx + 11, cy, bx - 7, cy + 11, aa::rgb(248, 180, 210));
  }
  ic::draw(ic::Id::StopPink, cx_ + kPomoBtnDX, cy);
  (void)now;
}

// v3.8, mockups "Accessori" and "Stile": the first card is the accessories
// overview (no accessory), then Pepita wears each one in the room.
void UiRenderer::drawStyle(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const uint8_t a = m.styleSel;
  if (a == 0) {
    g->fillScreen(kBlack);
    g->setFont(kFHead);
    txt::drawCentered(g, it ? "Accessori" : "Accessories", cx_, 92, kWhite);
    ic::draw(ic::Id::AccBow, 150, 170);
    ic::draw(ic::Id::AccBandana, 322, 176);
    ic::draw(ic::Id::AccHat, 148, 278);
    ic::draw(ic::Id::AccGlasses, 322, 276);
    ic::draw(ic::Id::AccCrown, cx_, 362);
    kit::arrows(g, cx_, 232, 206, rgb(246, 166, 196));
    const bool none = m.accessory == 0;
    g->setFont(kFTiny);
    txt::drawCentered(g, none ? (it ? "Scorri per provarli" : "Swipe to try them")
                              : (it ? "Tocca per toglierli" : "Tap to take it off"),
                      cx_, 428, rgb(190, 184, 204));
    return;
  }
  const Stage cur = stageForLevel(levelForXp(s.xp));
  const uint8_t need = accessoryUnlockLevel(a);
  const bool shopItem = a >= kFirstShopAccessory;
  const bool unlocked = shopItem ? progress::ownsAccessory(a) : levelForXp(s.xp) >= need;
  drawRoom(g, m, now, true);
  shade(0, 0, w_, 150, 0, 150);
  drawStatusBar(g, m, 50);
  kit::headTitle(g, cx_, 106, ic::Id::HdrHanger, it ? "Stile" : "Style");
  const int sc = 6, size = 32 * sc;   // v3.9: the mockup close-ups are taller (hats)
  pa::Pose pose;
  aa::shadow(cx_, kStyleDogY + 110, 80, 13, 150);
  pa::drawSitting(g, cx_ - size / 2, kStyleDogY + 112 - size, sc, pa::Eyes::Open, pa::Mouth::Smile, a,
                  cur == Stage::Champion, pose);
  kit::arrows(g, cx_, kStyleDogY, 196, rgb(246, 166, 196));
  // dark band under the name, as the mockup's lower vignette
  shade(0, 350, w_, h_ - 350, 0, 90);
  g->setFont(kFBig);
  txt::drawCentered(g, accessoryName(a), cx_ + 1, 377, kBlack);
  txt::drawCentered(g, accessoryName(a), cx_, 376, unlocked ? kWhite : rgb(190, 184, 204));
  g->setFont(kFSmallB);
  if (unlocked && a == m.accessory) {
    const char* t = it ? "Indossato" : "Equipped";
    const int w = txt::width(g, t) + 66;
    aa::rrect(cx_ - w / 2, 390, w, 40, 20, aa::rgb(62, 58, 70), aa::rgb(36, 34, 42), 235);
    aa::rrectStroke(cx_ - w / 2, 390, w, 40, 20, 1.4f, aa::rgb(130, 126, 140));
    aa::line(cx_ - w / 2 + 20, 410, cx_ - w / 2 + 27, 417, 3.4f, aa::rgb(110, 220, 120));
    aa::line(cx_ - w / 2 + 27, 417, cx_ - w / 2 + 40, 402, 3.4f, aa::rgb(110, 220, 120));
    txt::draw(g, t, cx_ - w / 2 + 50, 416, kWhite);
  } else {
    char info[40];
    if (!unlocked && shopItem) strcpy(info, it ? "Lo trovi nel negozio" : "Available in the shop");
    else if (!unlocked) snprintf(info, sizeof(info), it ? "Si sblocca al Lv.%u" : "Unlocks at Lv.%u", need);
    else strcpy(info, it ? "Tocca Pepita per indossarlo" : "Tap Pepita to wear it");
    if (!unlocked) ic::draw(ic::Id::Lock, cx_ - txt::width(g, info) / 2 - 16, 409);
    txt::drawCentered(g, info, cx_ + (unlocked ? 0 : 10), 416, rgb(220, 216, 228));
  }
}

// v3.8, mockup "Menu azioni": six glass discs around the pink paw, page dots.
void UiRenderer::drawMenu(G* g, const UiModel& m, uint32_t now) {
  const int page = m.menuPage % kMenuPages;
  for (int j = 0; j < 6; ++j) {
    int x, y;
    menuPos(j, cx_, cy_, x, y);
    aa::shadow(x, y + 6, kMenuBtnR + 2, kMenuBtnR + 2, 110);
    aa::disc(x, y, kMenuBtnR, aa::rgb(62, 58, 70), aa::rgb(30, 28, 36), 240);
    aa::ring(x, y, kMenuBtnR - 0.8f, 1.6f, aa::rgb(110, 106, 120), 210);
    aa::arc(x, y, kMenuBtnR - 3, 1.6f, -60, 60, aa::rgb(170, 166, 180), 90);
    ic::draw(kMenu[kMenuSlots[page][j]].icon, x, y);
  }
  ic::draw(ic::Id::PawHuge, cx_, cy_ - 12);
  g->setFont(kFBig);
  txt::drawCentered(g, m.italian ? "Cura Pepita" : "Pepita care", cx_, cy_ + 50, kWhite);
  for (int i = 0; i < kMenuPages; ++i) aa::disc(cx_ - (kMenuPages - 1) * 9 + i * 18, 448, 4.5f,
                                                i == page ? aa::rgb(255, 255, 255) : aa::rgb(96, 92, 104),
                                                i == page ? aa::rgb(255, 255, 255) : aa::rgb(96, 92, 104));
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

// v3.8, mockup "Registrazione": purple mic over the title, a ringed microphone
// between two waveforms, the elapsed time and a red stop pill.
void UiRenderer::drawVoice(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  ic::draw(ic::Id::MicPurpleSmall, cx_, 70);
  g->setFont(kFHead);
  txt::drawCentered(g, it ? "Parla con Pepita" : "Talk to Pepita", cx_, 136, kWhite);
  const int my = 232;
  const bool rec = m.voiceRecording;
  // waveform: seven bars each side, tallest in the middle (mockup), scaled by the voice level
  static const float kShape[7] = {0.55f, 0.95f, 0.7f, 1.0f, 0.6f, 0.8f, 0.4f};
  if (rec && now - a_.lastWaveMs > 60) {
    a_.lastWaveMs = now;
    a_.wave[a_.waveHead] = max(0.08f, min(1.0f, m.voiceLevel * (0.6f + frand() * 0.8f)));
    a_.waveHead = (a_.waveHead + 1) % 24;
  }
  for (int i = 0; i < 7; ++i) {
    const float lv = rec ? 0.45f + 0.55f * a_.wave[(a_.waveHead + 24 - 1 - i) % 24] : 0.45f;
    const float hb = 10 + 46 * kShape[i] * lv;
    const uint32_t c = aa::rgb(190 - i * 8, 150 - i * 6, 250 - i * 10);
    const uint8_t al = (uint8_t)(255 - i * 22);
    aa::line(cx_ - 100 - i * 13, my - hb / 2, cx_ - 100 - i * 13, my + hb / 2, 5, c, al);
    aa::line(cx_ + 100 + i * 13, my - hb / 2, cx_ + 100 + i * 13, my + hb / 2, 5, c, al);
  }
  aa::disc(cx_, my, 76, aa::rgb(150, 110, 230), aa::rgb(110, 70, 200), 40);
  aa::disc(cx_, my, 70, aa::rgb(30, 22, 44), aa::rgb(18, 14, 28));
  aa::ring(cx_, my, 70, 4.5f, aa::rgb(184, 146, 250));
  if (rec) aa::arc(cx_, my, 80, 3, 0, 360 * m.voiceProgress, aa::rgb(210, 180, 255), 200);
  ic::draw(ic::Id::MicPurple, cx_, my);
  if (rec) {
    char t[12];
    const uint32_t ms = (uint32_t)(m.voiceProgress * 6000);
    snprintf(t, sizeof(t), "0:%02lu", (unsigned long)(ms / 1000));
    g->setFont(kFBig);
    txt::drawCentered(g, t, cx_, 342, kWhite);
    // red stop pill: release A to send
    aa::rrect(cx_ - 66, 362, 132, 50, 25, aa::rgb(240, 96, 112), aa::rgb(200, 50, 72));
    aa::rrect(cx_ - 64, 364, 128, 18, 9, aa::rgb(255, 255, 255), aa::rgb(255, 255, 255), 30);
    aa::rrect(cx_ - 11, 376, 22, 22, 4, aa::rgb(255, 255, 255), aa::rgb(240, 236, 240));
    g->setFont(kFTiny);
    txt::drawCentered(g, it ? "Rilascia A per inviare" : "Release A to send", cx_, 436, rgb(190, 184, 204));
  } else {
    g->setFont(kFBig);
    txt::drawCentered(g, it ? "Ci penso..." : "Thinking...", cx_, 352, kWhite);
    drawThinkingDots(g, cx_, 388, now);
  }
}

void UiRenderer::drawGame(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const games::View& v = games::view();
  if (v.phase == games::Phase::Intro) return drawGameIntro(g, m, now);
  if (v.phase == games::Phase::Result) return drawGameResult(g, s, m, now);
  switch (v.kind) {
    case games::Kind::Catch: drawGameCatch(g, m, now); return;
    case games::Kind::Reflex: drawGameReflex(g, m, now); return;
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
