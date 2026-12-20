// -----------------------------------------------------------------------------
//  CavieBuddy - AI virtual pet (Cavalier King Charles "Pepita") for the
//  M5Stack StopWatch (C152)
//
//  Task layout
//    core 1  "ui"   : input, game clock, companion timers, mini-games,
//                     microphone, rendering (~30 fps), sound sequencer
//    core 0  "ai"   : Wi-Fi, NTP, Claude + speech-to-text HTTPS, offline
//                     fallback, diary, NVS writes
//    core 0  "web"  : setup portal / web panel, OTA
//    core 1  loop() : USB serial console
//
//  Controls
//    BtnA click : next page (Home > Needs > Agenda > Tools > Timer > Memory > Style)
//    BtnA hold  : push-to-talk (speak, release to send): questions, tricks,
//                 notes, shopping list, to-dos, reminders
//    BtnB click : action menu (open / close)     BtnB hold : mute / unmute
//    BtnPWR     : back to Home / close a panel / quit a game
//    Notices    : BtnB = yes (✓), BtnA = no (✗ / snooze), or tap the buttons
//    Touch      : swipe left/right = pages, tap the dog = cuddles,
//                 Agenda: arrows = list, tap = done/read, hold = delete,
//                         swipe up/down = scroll
//                 Tools: tap a tool, tap the title to go back
//                 Timer page tap = start/stop Pomodoro,
//                 Style page arrows = accessory, tap dog = wear it
//    The first input while the screen is dimmed only wakes the display
//    (dimmed = watch face, if enabled in the web panel).
// -----------------------------------------------------------------------------
#include <Arduino.h>
#include <LittleFS.h>
#include <M5Unified.h>
#include <WiFi.h>

#include "ai_task.h"
#include "assistant.h"
#include "audio_sfx.h"
#include "calendar.h"
#include "clock_service.h"
#include "companion.h"
#include "config.h"
#include "diary.h"
#include "games.h"
#include "motion.h"
#include "pet_state.h"
#include "progress.h"
#include "settings.h"
#include "events.h"
#include "relax.h"
#include "tools.h"
#include "ui_renderer.h"
#include "ui_aa.h"
#include <esp_heap_caps.h>
#include "voice.h"
#include "weather.h"
#include "web_portal.h"

namespace {

UiRenderer gUi;
TaskHandle_t gUiTask = nullptr;

volatile bool gReqTestPattern = false;
volatile int8_t gReqSpriteMode = -1;
volatile float gUiFps = 0;

struct UiCtl {
  UiModel m;
  uint32_t lastInputMs = 0;
  bool dimmed = false;
  uint8_t brightness = 0;
  uint32_t settingsRev = 0;
  uint32_t voiceReplySeq = 0;
  uint32_t voiceSentMs = 0;
  uint32_t lastBatteryMs = 0;
  uint32_t lastNetInfoMs = 0;     // Wi-Fi name / IP for the settings panel
  uint32_t lastNoticeSeq = 0;
  uint32_t noticeSinceMs = 0;
  uint32_t lastLevelSeq = 0;
  uint32_t lastAnswerSeq = 0;
  uint32_t lastBriefingSeq = 0;
  bool watchFaceEnabled = true;
  uint32_t lastRenderMs = 0;
  int lastRenderMinute = -1;
  // Motion (v3.3)
  bool dnd = false;               // face down: muted, screen off, Pepita sleeps
  bool dndPrevMuted = false;
  uint32_t dndSinceMs = 0;
  uint32_t lastBathSceneMs = 0;   // a shake soon after the bath = she shakes off
  uint32_t walkSteps0 = 0;
  games::Phase lastGamePhase = games::Phase::Result;
  float parBaseX = 0, parBaseY = 0;
};
UiCtl gC;

void toast(const char* text, uint32_t now) {
  strlcpy(gC.m.toast, text, sizeof(gC.m.toast));
  gC.m.toastUntilMs = now + 2500;
}

void wake(uint32_t now) {
  gC.lastInputMs = now;
  gC.dimmed = false;
  gC.m.watchFace = false;
}

void openOverlay(Overlay o, uint32_t now) {
  gC.m.overlay = o;
  gC.m.overlayCover = o == Overlay::Arcade || o == Overlay::Shop;   // v3.8: cover first
  gC.m.overlaySinceMs = now;
  gC.m.menuOpen = false;
}

bool sleepingNow(uint32_t now) {
  if (!gC.m.night) return false;
  toast(gC.m.italian ? "Shh... ora si dorme" : "Shh... sleeping time", now);
  return true;
}

void applyBrightness(uint32_t now) {
  static const uint8_t kActive[3] = {UI_BRIGHTNESS_LOW, UI_BRIGHTNESS_ACTIVE, UI_BRIGHTNESS_HIGH};
  uint8_t want = kActive[min<uint8_t>(2, gC.m.brightLevel)];
  if (gC.dimmed) want = gC.m.night ? UI_BRIGHTNESS_NIGHT : UI_BRIGHTNESS_DIM;
  if (gC.dnd) want = 0;   // face down: nobody is looking
  if (want != gC.brightness) {
    gC.brightness = want;
    M5.Display.setBrightness(want);
  }
  if (!gC.dimmed && now - gC.lastInputMs > UI_DIM_AFTER_MS) gC.dimmed = true;
}

bool post(PetEvent ev, uint32_t now) {
  switch (ev) {
    case PetEvent::Feed: sfx::play(sfx::Id::Feed); break;
    case PetEvent::Play:
    case PetEvent::Walk: sfx::play(sfx::Id::Play); break;
    case PetEvent::Pet: sfx::play(sfx::Id::Pet); break;
    default: sfx::play(sfx::Id::Click); break;
  }
  if (!ai::post(ev)) {
    sfx::play(sfx::Id::LowStat);
    toast(gC.m.italian ? "Un attimo, ci sto pensando..." : "One moment...", now);
    return false;
  }
  gC.m.page = Page::Home;  // show the reaction
  return true;
}

void runMenuItem(int i, uint32_t now) {
  gC.m.menuOpen = false;
  switch (i) {
    case 0: post(PetEvent::Feed, now); break;
    case 1: post(PetEvent::Play, now); break;
    case 2:
      if (motion::present()) {   // a real walk: steps from the motion sensor
        if (sleepingNow(now)) break;
        openOverlay(Overlay::Walk, now);
        gC.m.walkStartMs = now;
        gC.m.walkSteps = 0;
        gC.m.walkLastStepMs = 0;
        gC.walkSteps0 = motion::stepsToday();
      } else {
        post(PetEvent::Walk, now);
      }
      break;
    case 3: post(PetEvent::Bath, now); break;
    case 4:
      if (sleepingNow(now)) break;
      openOverlay(Overlay::Tricks, now);
      break;
    case 5:
      if (sleepingNow(now)) break;
      openOverlay(Overlay::Arcade, now);
      break;
    case 6: openOverlay(Overlay::Shop, now); break;
    case 7: openOverlay(Overlay::Challenges, now); break;
    case 8: post(PetEvent::Vet, now); break;
    case 9:
      openOverlay(Overlay::Briefing, now);
      ai::post(PetEvent::Morning);
      break;
    case 10:
      openOverlay(Overlay::Relax, now);
      gC.m.overlaySel = (int)relax::sound();
      break;
    case 11: openOverlay(Overlay::Settings, now); break;
    default: break;
  }
}

// On-device settings rows: audio, brightness, Wi-Fi, language, info.
void runSetting(int row, uint32_t now) {
  const bool it = gC.m.italian;
  Settings st = settings::get();
  switch (row) {
    case 0:
      sfx::setMuted(!sfx::muted());
      settings::setSound(!sfx::muted());
      if (!sfx::muted()) sfx::play(sfx::Id::Click);
      break;
    case 1:
      st.brightness = (st.brightness + 1) % 3;
      settings::save(st);
      gC.m.brightLevel = st.brightness;
      sfx::play(sfx::Id::Click);
      break;
    case 2:
      gC.m.overlay = Overlay::None;
      portal::requestSetupMode();
      break;
    case 3: {
      static const char* const kLang[] = {"it", "en", "it+en"};
      const int cur = st.language == "en" ? 1 : (st.language == "it+en" ? 2 : 0);
      st.language = kLang[(cur + 1) % 3];
      settings::save(st);
      sfx::play(sfx::Id::Click);
      break;
    }
    case 4: {
      char t[48];
      if (gC.m.wifiOn && gC.m.ip[0]) snprintf(t, sizeof(t), "CavieBuddy %s - %s", FW_VERSION, gC.m.ip);
      else snprintf(t, sizeof(t), "CavieBuddy %s", FW_VERSION);
      toast(t, now);
      sfx::play(sfx::Id::Click);
      break;
    }
    default: break;
  }
  (void)it;
}

void answerNotice(const PetState& s, bool yes, uint32_t now) {
  sfx::play(sfx::Id::Click);
  if (s.notice.kind == NoticeKind::Reminder) {
    gPet.clearNotice();
    if (yes) {
      assist::Item it;
      if (assist::find(s.notice.ref, it) && !it.done) assist::toggle(s.notice.ref);
      toast(gC.m.italian ? "Fatto!" : "Done!", now);
    } else {
      assist::snooze(s.notice.ref, 10);
      toast(gC.m.italian ? "Te lo ricordo tra 10 minuti" : "I'll remind you in 10 min", now);
    }
    return;
  }
  const PetEvent ev = companion::answer(s.notice.wish, yes);
  if (ev != PetEvent::Count) post(ev, now);
}

int agendaTotal(uint8_t tab) {
  if (tab < 4) {
    static const assist::List kL[] = {assist::List::Notes, assist::List::Shopping, assist::List::Todo,
                                      assist::List::Reminders};
    return assist::count(kL[tab], false);
  }
  static cal::Event tmp[cal::kMaxEvents];
  return cal::upcoming(tmp, cal::kMaxEvents, false);
}

void clampAgendaScroll() {
  const int maxScroll = max(0, agendaTotal(gC.m.agendaTab) - kAgendaRows);
  gC.m.agendaScroll = constrain(gC.m.agendaScroll, 0, maxScroll);
}

// End of a real walk: rewards by steps, Claude comments (value = steps).
void finishWalk(uint32_t now) {
  gC.m.overlay = Overlay::None;
  const uint32_t steps = gC.m.walkSteps;
  const bool it = gC.m.italian;
  if (steps < 100) {   // too short to count: a quick virtual stroll
    post(PetEvent::Walk, now);
    return;
  }
  const uint32_t xp = min<uint32_t>(60, 10 + steps / 100);
  const int coins = (int)min<uint32_t>(15, steps / 250);
  gPet.addXp(xp);
  if (coins) progress::addCoins(coins);
  gPet.modify([steps](PetState& s) { s.bond = min<int>(100, s.bond + (steps >= 1000 ? 3 : 1)); });
  char t[48];
  snprintf(t, sizeof(t), it ? "%u passi insieme! +%d" : "%u steps together! +%d", (unsigned)steps, coins);
  toast(t, now);
  sfx::play(sfx::Id::Play);
  if (ai::post(PetEvent::Walk, (int)steps)) gC.m.page = Page::Home;
  motion::saveSteps();
}

void handleOverlay(const m5::touch_detail_t& t, uint32_t now) {
  if (gC.m.overlay == Overlay::Walk) {   // buttons do not close it by mistake: only BtnPWR / "Done"
    if (M5.BtnPWR.wasClicked() || (t.wasClicked() && gUi.hitTest(gC.m, t.x, t.y).hit == Hit::Center)) {
      finishWalk(now);
    }
    return;
  }
  if (M5.BtnPWR.wasClicked() || M5.BtnA.wasClicked() || M5.BtnB.wasClicked()) {
    gC.m.overlay = Overlay::None;
    sfx::play(sfx::Id::Click);
    return;
  }
  if (!t.wasClicked()) return;
  const HitResult h = gUi.hitTest(gC.m, t.x, t.y);
  const bool it = gC.m.italian;
  if (gC.m.overlay == Overlay::Relax) {  // sounds keep playing after closing
    const int n = relax::kSoundCount;
    const relax::Sound sel = (relax::Sound)(gC.m.overlaySel % n);
    if (h.hit == Hit::Back) {
      gC.m.overlay = Overlay::None;
    } else if (h.hit == Hit::Prev || h.hit == Hit::Next) {
      gC.m.overlaySel = (gC.m.overlaySel + (h.hit == Hit::Next ? 1 : n - 1)) % n;
      if (relax::playing()) relax::start((relax::Sound)gC.m.overlaySel, now);  // switch sound
      else sfx::play(sfx::Id::Click);
    } else if (h.hit == Hit::Chip && h.index == 0) {
      relax::cycleTimer(now);
      sfx::play(sfx::Id::Click);
    } else if (h.hit == Hit::Chip) {
      relax::cycleVolume();
    } else if (h.hit == Hit::Center) {
      if (relax::playing() && relax::sound() == sel) relax::stop(now);
      else relax::start(sel, now);
    }
    return;
  }
  if (gC.m.overlay == Overlay::Settings) {
    if (h.hit == Hit::Back) gC.m.overlay = Overlay::None;
    else if (h.hit == Hit::Item) runSetting(h.index, now);
    return;
  }
  if (gC.m.overlay == Overlay::Tricks) {
    if (h.hit == Hit::Back) {
      gC.m.overlay = Overlay::None;
    } else if (h.hit == Hit::Item) {
      gC.m.overlay = Overlay::None;
      sfx::play(sfx::Id::Pet);
      if (ai::post(PetEvent::Trick, h.index)) gC.m.page = Page::Home;
    }
    return;
  }
  if (gC.m.overlay == Overlay::Arcade || gC.m.overlay == Overlay::Shop) {
    const int n = gC.m.overlay == Overlay::Arcade ? games::kGameCount : progress::shopCount();
    if (h.hit == Hit::Back) {
      gC.m.overlay = Overlay::None;
    } else if (gC.m.overlayCover) {   // cover: a tap on the pill or the arrows enters
      if (h.hit != Hit::None) {
        gC.m.overlayCover = false;
        sfx::play(sfx::Id::Click);
      }
    } else if (h.hit == Hit::Prev || h.hit == Hit::Next) {
      gC.m.overlaySel = (gC.m.overlaySel + (h.hit == Hit::Next ? 1 : n - 1)) % n;
      sfx::play(sfx::Id::Click);
    } else if (h.hit == Hit::Center && gC.m.overlay == Overlay::Arcade) {
      const games::Kind k = (games::Kind)(gC.m.overlaySel + 1);
      if (levelForXp(gPet.snapshot().xp) < games::unlockLevel(k)) {
        sfx::play(sfx::Id::GameMiss);
        toast(it ? "Ancora bloccato: cresci di livello!" : "Locked: level up first!", now);
      } else if (games::needsMotion(k) && !motion::present()) {
        sfx::play(sfx::Id::GameMiss);
        toast(it ? "Serve il sensore di movimento" : "Needs the motion sensor", now);
      } else if (!sleepingNow(now)) {
        gC.m.overlay = Overlay::None;
        games::start(k, now, gUi.width(), gUi.height());
      }
    } else if (h.hit == Hit::Center) {
      const int r = progress::buyOrToggle(gC.m.overlaySel);
      if (r == 1) {
        toast(it ? "Comprato! Grazie!" : "Bought! Thank you!", now);
        sfx::play(sfx::Id::GameWin);
      } else if (r == 2) {
        sfx::play(sfx::Id::Pet);
      } else {
        sfx::play(sfx::Id::GameMiss);
        toast(it ? "Gioca e fai le sfide per le crocchette!" : "Play and do challenges for kibble!", now);
      }
    }
    return;
  }
  gC.m.overlay = Overlay::None;  // other panels: tap to close
}

void handleAgenda(const m5::touch_detail_t& t, uint32_t now) {
  const bool it = gC.m.italian;
  if (t.wasFlicked() && abs(t.distanceY()) > 50 && abs(t.distanceY()) > abs(t.distanceX())) {
    gC.m.agendaScroll += t.distanceY() < 0 ? 3 : -3;
    clampAgendaScroll();
    return;
  }
  const bool hold = t.wasHold();
  if (!t.wasClicked() && !hold) return;
  const HitResult h = gUi.hitTest(gC.m, t.x, t.y);
  if (h.hit == Hit::Prev || h.hit == Hit::Next) {
    if (hold) return;
    gC.m.agendaTab = (gC.m.agendaTab + (h.hit == Hit::Next ? 1 : kAgendaTabs - 1)) % kAgendaTabs;
    gC.m.agendaScroll = 0;
    sfx::play(sfx::Id::Click);
    return;
  }
  if (h.hit != Hit::Item || gC.m.agendaTab >= 4) return;
  if (hold) {
    assist::remove(h.id);
    clampAgendaScroll();
    sfx::play(sfx::Id::GameMiss);
    toast(it ? "Eliminato" : "Deleted", now);
    return;
  }
  if (gC.m.agendaTab == 0) {
    assist::Item item;
    if (assist::find(h.id, item)) {
      strlcpy(gC.m.noteText, item.text, sizeof(gC.m.noteText));
      openOverlay(Overlay::NoteView, now);
    }
    return;
  }
  assist::toggle(h.id);
  sfx::play(sfx::Id::Pet);
}

void handleTools(const m5::touch_detail_t& t, uint32_t now) {
  using tools::Tool;
  if (!t.wasClicked()) return;
  const HitResult h = gUi.hitTest(gC.m, t.x, t.y);
  const bool it = gC.m.italian;
  if (h.hit == Hit::None) return;
  sfx::play(sfx::Id::Click);
  if (gC.m.tool == Tool::None) {
    if (h.hit == Hit::Item) gC.m.tool = (Tool)(h.index + 1);
    return;
  }
  if (h.hit == Hit::Back) {
    gC.m.tool = Tool::None;
    return;
  }
  switch (gC.m.tool) {
    case Tool::Stopwatch:
      if (h.hit == Hit::BtnRight) tools::swToggle(now);
      else if (h.hit == Hit::BtnLeft && tools::swRunning()) tools::swLap(now);
      else if (h.hit == Hit::Center) tools::swReset();
      break;
    case Tool::Timers:
      if (h.hit == Hit::Chip) {
        if (tools::timerStart(UiRenderer::kTimerPresetsS[h.index], now) < 0) {
          toast(it ? "Massimo 3 timer insieme" : "3 timers at most", now);
        }
      } else if (h.hit == Hit::Item) {
        tools::timerCancel(h.index);
      }
      break;
    case Tool::Water:
      if (h.hit == Hit::BtnLeft) {
        tools::waterAdd(-1);
      } else if (h.hit == Hit::BtnRight) {
        tools::waterAdd(+1);
        progress::track(progress::Metric::Water);
        sfx::play(sfx::Id::Feed);
        if (tools::water() == tools::kWaterGoal) toast(it ? "Obiettivo acqua raggiunto!" : "Water goal reached!", now);
      }
      break;
    case Tool::Dice:
      if (h.hit == Hit::Toggle) tools::roll(now, !tools::coinMode());
      else tools::roll(now, tools::coinMode());
      sfx::play(sfx::Id::Play);
      break;
    default: break;
  }
}

void changePage(int dir) {
  const int n = (int)Page::Count;
  gC.m.page = (Page)(((int)gC.m.page + dir + n) % n);
  if (gC.m.page == Page::Style) gC.m.styleSel = gC.m.accessory;
  sfx::play(sfx::Id::Click);
}

void startVoice(uint32_t now) {
  const Settings st = settings::get();
  if (st.sttKey.length() < 10) {
    toast(gC.m.italian ? "Manca la chiave voce (web)" : "No speech key (web setup)", now);
    return;
  }
  if (!voice::start()) {
    toast(gC.m.italian ? "Microfono non disponibile" : "Microphone unavailable", now);
    return;
  }
  gC.m.voiceRecording = true;
}

void serviceVoice(const PetState& s, uint32_t now) {
  voice::service();
  gC.m.voiceLevel = voice::level();
  gC.m.voiceProgress = voice::progress();
  if (gC.m.voiceRecording && !voice::recording()) {
    // Finished (released or time limit reached)
    uint32_t ms = 0;
    if (voice::takeFinished(ms)) {
      gC.m.voiceRecording = false;
      if (ms == 0) {
        toast(gC.m.italian ? "Troppo breve, tieni premuto A" : "Too short, hold A", now);
      } else if (ai::post(PetEvent::Voice)) {
        gC.m.voiceWaiting = true;
        gC.voiceReplySeq = s.reply_seq;
        gC.voiceSentMs = now;
      } else {
        voice::release();
      }
    }
  }
  if (gC.m.voiceWaiting && ((s.reply_seq != gC.voiceReplySeq && !s.thinking) ||
                            now - gC.voiceSentMs > 40000)) {
    gC.m.voiceWaiting = false;
    gC.m.page = Page::Home;
  }
}

// ---- Input --------------------------------------------------------------------------------
void handleInput(const PetState& s, uint32_t now) {
  const bool notice = s.notice.kind != NoticeKind::None;
  const bool ask = s.notice.kind == NoticeKind::Ask;
  const auto t = M5.Touch.isEnabled() ? M5.Touch.getDetail() : m5::touch_detail_t();
  const bool any = M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || M5.BtnPWR.wasPressed() ||
                   t.wasPressed();
  if (any || t.isPressed()) {
    const bool wasDimmed = gC.dimmed;
    wake(now);
    if (any) companion::userActive(now, ai::postSimple);
    if (wasDimmed && any && !games::active()) return;  // first touch only wakes the screen
  }
  if (gC.m.setupMode || gC.m.ota >= 0) return;

  // ---- Push-to-talk ----
  if (M5.BtnA.wasHold() && !games::active() && !gC.m.voiceRecording && !gC.m.voiceWaiting) {
    startVoice(now);
    return;
  }
  if (gC.m.voiceRecording) {
    if (M5.BtnA.wasReleased() || !M5.BtnA.isPressed()) voice::stop();
    return;
  }
  if (gC.m.voiceWaiting) return;

  // ---- Mini-game ----
  if (games::active()) {
    games::Input in;
    in.touching = t.isPressed();
    in.x = t.x;
    in.y = t.y;
    in.tapped = t.wasPressed();
    in.button = M5.BtnA.wasClicked() || M5.BtnB.wasClicked();
    const motion::State& ms = motion::state();
    in.imu = ms.present;
    in.tx = ms.tiltX;
    in.ty = ms.tiltY;
    in.gestures = ms.events;
    in.flick = ms.flickStrength;
    in.motionLevel = ms.motionLevel;
    if (M5.BtnPWR.wasClicked()) games::quit();
    if (games::update(now, in)) {
      const games::View& v = games::view();
      ai::post(PetEvent::Game, v.score, games::tag(v.kind));
    }
    return;
  }

  if (M5.BtnB.wasHold()) {
    sfx::setMuted(!sfx::muted());
    settings::setSound(!sfx::muted());
    if (!sfx::muted()) sfx::play(sfx::Id::Click);
    toast(sfx::muted() ? (gC.m.italian ? "Audio disattivato" : "Sound off")
                       : (gC.m.italian ? "Audio attivo" : "Sound on"),
          now);
    return;
  }

  // ---- Level-up celebration: any tap or button closes it ----
  if (gUi.levelUpActive(now)) {
    if (t.wasClicked() || M5.BtnA.wasClicked() || M5.BtnB.wasClicked() || M5.BtnPWR.wasClicked()) {
      gUi.dismissLevelUp();
      sfx::play(sfx::Id::Click);
    }
    return;
  }

  // ---- Notice on top ----
  if (notice && s.notice.kind == NoticeKind::Reminder) {
    if (M5.BtnB.wasClicked()) { answerNotice(s, true, now); return; }
    if (M5.BtnA.wasClicked()) { answerNotice(s, false, now); return; }
    if (t.wasClicked()) {
      const int b = gUi.noticeButtonAt(t.x, t.y);
      if (b >= 0) answerNotice(s, b == 1, now);
    }
    return;
  }
  if (notice) {
    if (M5.BtnB.wasClicked()) { if (ask) answerNotice(s, true, now); else gPet.clearNotice(); return; }
    if (M5.BtnA.wasClicked()) { if (ask) answerNotice(s, false, now); else gPet.clearNotice(); return; }
    if (t.wasClicked()) {
      if (ask) {
        const int b = gUi.noticeButtonAt(t.x, t.y);
        if (b >= 0) answerNotice(s, b == 1, now);
      } else {
        gPet.clearNotice();
      }
    }
    return;
  }

  // ---- Panels (arcade, shop, challenges, briefing, answer, note) ----
  if (gC.m.overlay != Overlay::None) {
    handleOverlay(t, now);
    return;
  }

  if (M5.BtnPWR.wasClicked()) {
    gC.m.menuOpen = false;
    if (gC.m.page == Page::Tools && gC.m.tool != tools::Tool::None) gC.m.tool = tools::Tool::None;
    else gC.m.page = Page::Home;
    return;
  }
  if (M5.BtnB.wasClicked()) {
    gC.m.menuOpen = !gC.m.menuOpen;
    gC.m.menuPage = 0;
    sfx::play(sfx::Id::Click);
    return;
  }

  // ---- Menu ----
  if (gC.m.menuOpen) {
    // v3.8: two pages of six buttons; A or a swipe turns the page
    if (M5.BtnA.wasClicked()) {
      gC.m.menuPage = (gC.m.menuPage + 1) % kMenuPages;
      sfx::play(sfx::Id::Click);
    }
    if (t.wasFlicked() && abs(t.distanceX()) > 60 && abs(t.distanceX()) > abs(t.distanceY())) {
      gC.m.menuPage = (gC.m.menuPage + (t.distanceX() < 0 ? 1 : kMenuPages - 1)) % kMenuPages;
      sfx::play(sfx::Id::Click);
      return;
    }
    if (t.wasClicked()) {
      const int i = gUi.menuItemAt(t.x, t.y, gC.m.menuPage);
      if (i >= 0) runMenuItem(i, now);
      else gC.m.menuOpen = false;
    }
    return;
  }

  if (M5.BtnA.wasClicked()) {
    changePage(+1);
    return;
  }
  if (t.wasFlicked() && abs(t.distanceX()) > 60 && abs(t.distanceX()) > abs(t.distanceY())) {
    changePage(t.distanceX() < 0 ? +1 : -1);
    return;
  }
  if (gC.m.page == Page::Agenda) {
    handleAgenda(t, now);
    return;
  }
  if (gC.m.page == Page::Tools) {
    handleTools(t, now);
    return;
  }
  if (!t.wasClicked()) return;

  switch (gC.m.page) {
    case Page::Home:
      if (gUi.dogAt(t.x, t.y, s)) {
        gC.m.bounceMs = now;
        post(PetEvent::Pet, now);
      } else if (t.y < 110) {
        post(PetEvent::ButtonPress, now);
      }
      break;
    case Page::Timer: {
      const int b = gUi.timerButtonAt(t.x, t.y);
      const bool on = companion::pomoState() != companion::Pomo::Off;
      if (b == -1 || (b == 0 && gUi.timerCenterAt(t.x, t.y)) || (b == 1 && on)) {
        companion::pomoToggle(now);
        sfx::play(sfx::Id::Click);
      }
      break;
    }
    case Page::Style: {
      const int dir = gUi.styleArrowAt(t.x, t.y);
      if (dir) {
        gC.m.styleSel = (gC.m.styleSel + kAccessoryCount + dir) % kAccessoryCount;
        sfx::play(sfx::Id::Click);
      } else if (gUi.dogAt(t.x, 232, s) && abs(t.y - 232) < 90) {
        const bool shopItem = gC.m.styleSel >= kFirstShopAccessory;
        if (shopItem ? progress::ownsAccessory(gC.m.styleSel)
                     : levelForXp(s.xp) >= accessoryUnlockLevel(gC.m.styleSel)) {
          gC.m.accessory = gC.m.styleSel;
          settings::setAccessory(gC.m.accessory);
          sfx::play(sfx::Id::Pet);
        } else {
          sfx::play(sfx::Id::GameMiss);
        }
      }
      break;
    }
    default:
      break;
  }
}

// Chime once when a stat crosses into the danger zone (with cooldown).
void checkLowStats(const PetState& s, uint32_t now) {
  static bool wasLow[4] = {false, false, false, false};
  static uint32_t lastAlertMs = 0;
  const bool low[4] = {s.hunger > 100 - LOW_STAT_THRESHOLD, s.happiness < LOW_STAT_THRESHOLD,
                       s.energy < LOW_STAT_THRESHOLD, s.hygiene < LOW_STAT_THRESHOLD};
  bool newlyLow = false;
  for (int i = 0; i < 4; ++i) {
    if (low[i] && !wasLow[i]) newlyLow = true;
    wasLow[i] = low[i];
  }
  if (newlyLow && !companion::night() &&
      (lastAlertMs == 0 || now - lastAlertMs > LOW_STAT_ALERT_COOLDOWN_MS)) {
    lastAlertMs = now;
    sfx::play(sfx::Id::LowStat);
  }
}

void refreshModel(const PetState& s, uint32_t now) {
  if (settings::revision() != gC.settingsRev) {
    gC.settingsRev = settings::revision();
    const Settings st = settings::get();
    strlcpy(gC.m.petName, st.petName.c_str(), sizeof(gC.m.petName));
    gC.m.italian = st.language != "en";
    gC.m.langMode = st.language == "en" ? 1 : (st.language == "it+en" ? 2 : 0);
    gC.m.female = st.gender != "m";
    gC.m.brightLevel = st.brightness;
    gC.brightness = 0xFF;   // re-apply
    gC.m.accessory = st.accessory;
    gC.watchFaceEnabled = st.watchFace;
    gC.m.pixelArt = st.pixelArt;
  }
  gC.m.night = companion::night();
  {
    const events::Info ev = events::today();
    gC.m.eventKind = (uint8_t)ev.kind;
    gC.m.eventPeak = ev.peak;
    gC.m.eventHat = events::hat(ev.kind);
  }
  tm t;
  gC.m.timeValid = clk::localTime(t);
  if (gC.m.timeValid) {
    gC.m.hour = t.tm_hour;
    gC.m.minute = t.tm_min;
    gC.m.month = t.tm_mon + 1;
    gC.m.day = t.tm_mday;
    gC.m.wday = t.tm_wday;
  }
  // Motion: parallax tilt relative to how the watch is usually held, steps, walk.
  {
    const motion::State& ms = motion::state();
    gC.m.imu = ms.present;
    gC.m.dnd = gC.dnd;
    if (ms.present) {
      gC.parBaseX += (ms.rawTiltX - gC.parBaseX) * 0.01f;   // ~3 s at 30 fps
      gC.parBaseY += (ms.rawTiltY - gC.parBaseY) * 0.01f;
      const float tx = constrain((ms.rawTiltX - gC.parBaseX) * 2.5f, -1.0f, 1.0f);
      const float ty = constrain((ms.rawTiltY - gC.parBaseY) * 2.5f, -1.0f, 1.0f);
      gC.m.tiltX += (tx - gC.m.tiltX) * 0.25f;
      gC.m.tiltY += (ty - gC.m.tiltY) * 0.25f;
    }
    gC.m.stepsToday = motion::stepsToday();
    gC.m.stepsYesterday = motion::stepsYesterday();
    gC.m.stepGoal = motion::stepGoal();
    if (gC.m.overlay == Overlay::Walk) {
      const uint32_t today = motion::stepsToday();
      if (today < gC.walkSteps0) gC.walkSteps0 = 0;   // midnight during the walk
      const uint32_t w = today - gC.walkSteps0;
      if (w != gC.m.walkSteps) {
        gC.m.walkSteps = w;
        gC.m.walkLastStepMs = now;
      }
    }
    static uint32_t lastStepsMs = 0;
    if (ms.present && now - lastStepsMs > 5000) {
      lastStepsMs = now;
      progress::setSteps(gC.m.stepsToday);
    }
    if (s.activity == Activity::Bath) gC.lastBathSceneMs = now;
  }
  gC.m.watchFace = gC.dimmed && gC.watchFaceEnabled && !games::active() && !gC.m.setupMode;
  if (gC.m.page != Page::Tools && gC.m.tool != tools::Tool::None && gC.dimmed) gC.m.tool = tools::Tool::None;
  if (gC.lastBatteryMs == 0 || now - gC.lastBatteryMs > 10000) {
    gC.lastBatteryMs = now;
    gC.m.battery = M5.Power.getBatteryLevel();
    gC.m.charging = M5.Power.isCharging() == m5::Power_Class::is_charging;
  }
  gC.m.wifiOn = s.net == NetStatus::Online || s.net == NetStatus::Backoff;
  if (gC.m.overlay == Overlay::Settings && (gC.lastNetInfoMs == 0 || now - gC.lastNetInfoMs > 2000)) {
    gC.lastNetInfoMs = now;
    strlcpy(gC.m.wifiSsid, WiFi.SSID().c_str(), sizeof(gC.m.wifiSsid));
    strlcpy(gC.m.ip, WiFi.localIP().toString().c_str(), sizeof(gC.m.ip));
    String ss[kMaxWifi], pp[kMaxWifi];
    gC.m.wifiKnown = (uint8_t)settings::wifiList(settings::get(), ss, pp);
  }
  gC.m.muted = sfx::muted();
  gC.m.pomo = companion::pomoState();
  gC.m.pomoRemainS = companion::pomoRemainingS(now);
  gC.m.pomoTotalS = companion::pomoTotalS();
  gC.m.pomoDone = companion::pomoDoneToday();
  gC.m.setupMode = portal::apMode();
  if (gC.m.setupMode) {
    strlcpy(gC.m.apSsid, portal::apSsid().c_str(), sizeof(gC.m.apSsid));
    strlcpy(gC.m.apPass, portal::apPass().c_str(), sizeof(gC.m.apPass));
  }
  gC.m.ota = portal::otaProgress();

  // Wake the screen for notices and level-ups.
  if (s.notice.seq != gC.lastNoticeSeq) {
    gC.lastNoticeSeq = s.notice.seq;
    gC.noticeSinceMs = now;
    if (s.notice.kind != NoticeKind::None && !gC.dnd) wake(now);
  }
  // Unanswered notices go away by themselves (questions count as "no",
  // reminders are snoozed).
  if (s.notice.kind != NoticeKind::None) {
    const bool longLived = s.notice.kind == NoticeKind::Ask || s.notice.kind == NoticeKind::Reminder;
    const uint32_t ttl = longLived ? 10 * 60000UL : 3 * 60000UL;
    if (now - gC.noticeSinceMs > ttl) {
      if (s.notice.kind == NoticeKind::Reminder && !assist::snooze(s.notice.ref, 10, true)) {
        Serial.printf("[assist] reminder %u missed (no answer)\n", s.notice.ref);
      }
      gPet.clearNotice();
    }
  }
  // A long answer to a question, or the morning briefing: open its panel.
  if (s.answer_seq != gC.lastAnswerSeq) {
    if (gC.lastAnswerSeq != 0 || s.answer_seq > 0) {
      if (s.answer[0] && !games::active()) {
        openOverlay(Overlay::Answer, now);
        wake(now);
      }
    }
    gC.lastAnswerSeq = s.answer_seq;
  }
  if (s.briefing_seq != gC.lastBriefingSeq) {
    if (s.briefing_seq > gC.lastBriefingSeq && !games::active() && gC.m.overlay == Overlay::None) {
      openOverlay(Overlay::Briefing, now);
      wake(now);
    }
    gC.lastBriefingSeq = s.briefing_seq;
  }
  // Panels close by themselves after a while.
  if (gC.m.overlay != Overlay::None && gC.m.overlay != Overlay::Walk) {
    const uint32_t ttl = gC.m.overlay == Overlay::Answer || gC.m.overlay == Overlay::Briefing ? 120000UL : 60000UL;
    if (now - gC.lastInputMs > ttl && now - gC.m.overlaySinceMs > ttl) gC.m.overlay = Overlay::None;
  }
  if (s.levelup_seq != gC.lastLevelSeq) {
    if (gC.lastLevelSeq != 0 || s.levelup_seq > 1) {
      sfx::play(sfx::Id::LevelUp);
      if (!gC.dnd) wake(now);
    }
    gC.lastLevelSeq = s.levelup_seq;
  }
}

// ---- Gestures (motion sensor) -------------------------------------------------------------------
void enterDnd(uint32_t now) {
  if (gC.dnd) return;
  gC.dnd = true;
  gC.dndSinceMs = now;
  gC.dndPrevMuted = sfx::muted();
  sfx::setMuted(true);      // not saved: back as it was when turned up
  gC.dimmed = true;
  gC.m.menuOpen = false;
  Serial.println(F("[motion] face down: do not disturb"));
}

void leaveDnd(uint32_t now) {
  if (!gC.dnd) return;
  gC.dnd = false;
  sfx::setMuted(gC.dndPrevMuted);
  wake(now);
  if (now - gC.dndSinceMs > 60000) {
    gUi.yawn(now);
    toast(gC.m.italian ? "Uaaah... buongiorno!" : "Yawn... good morning!", now);
  }
  Serial.println(F("[motion] face up"));
}

void handleMotion(const PetState& s, uint32_t now) {
  const motion::State& ms = motion::state();
  const uint16_t ev = ms.events;
  if (!ev) return;
  const bool it = gC.m.italian;
  if (games::active() || gC.m.voiceRecording || gC.m.voiceWaiting || gC.m.setupMode) return;
  // (10) Face down = do not disturb; turned back up = awake.
  if (ev & motion::kFaceDown) enterDnd(now);
  if (ev & motion::kFaceUp) leaveDnd(now);
  if (gC.dnd) return;
  // (14) Raise to wake, a double tap also wakes.
  if (gC.dimmed && (ev & (motion::kRaise | motion::kDoubleTap))) {
    wake(now);
    companion::userActive(now, ai::postSimple);
    return;
  }
  if (gC.dimmed) return;
  const bool notice = s.notice.kind != NoticeKind::None;
  // (15) Twist: snooze the reminder 10 minutes.  Flick: dismiss a notification / panel.
  if ((ev & motion::kTwist) && notice && s.notice.kind == NoticeKind::Reminder) {
    answerNotice(s, false, now);
    wake(now);
    return;
  }
  if (ev & motion::kFlick) {
    if (notice && s.notice.kind != NoticeKind::Ask && s.notice.kind != NoticeKind::Reminder) {
      gPet.clearNotice();
      sfx::play(sfx::Id::Click);
      wake(now);
      return;
    }
    if (!notice && (gC.m.overlay == Overlay::Answer || gC.m.overlay == Overlay::Briefing ||
                    gC.m.overlay == Overlay::NoteView)) {
      gC.m.overlay = Overlay::None;
      sfx::play(sfx::Id::Click);
      wake(now);
      return;
    }
  }
  if (notice || gC.m.overlay != Overlay::None || gC.m.menuOpen) return;
  // (15) Shake on the dice tool rolls it.
  if ((ev & motion::kShake) && gC.m.page == Page::Tools && gC.m.tool == tools::Tool::Dice) {
    tools::roll(now, tools::coinMode());
    sfx::play(sfx::Id::Play);
    wake(now);
    return;
  }
  if (gC.m.page != Page::Home) return;
  // (9) Shaken after the bath: she shakes the water off.
  if ((ev & motion::kShake) && gC.lastBathSceneMs && now - gC.lastBathSceneMs < 120000) {
    gC.m.shakeOffMs = now;
    gC.lastBathSceneMs = 0;
    sfx::play(sfx::Id::Play);
    gPet.modify([](PetState& st) {
      st.happiness = min<int>(100, st.happiness + 3);
      st.hygiene = min<int>(100, st.hygiene + 2);
    });
    toast(it ? "Brrr! Asciutta!" : "Brrr! All dry!", now);
    wake(now);
    return;
  }
  // (9) Double tap on the glass: you call her.
  if (ev & motion::kDoubleTap) {
    if (s.asleep || gC.m.night) {
      toast(it ? "Shh... dorme" : "Shh... she's asleep", now);
      return;
    }
    gC.m.calledMs = now;
    sfx::play(sfx::Id::Bark);
    gPet.modify([](PetState& st) {
      st.happiness = min<int>(100, st.happiness + 1);
      st.last_interaction_ms = millis();
    });
    wake(now);
    return;
  }
  // (9) Rocked gently in the evening: she falls asleep with the lullaby.
  if (ev & motion::kRock) {
    const bool evening = gC.m.night || (gC.m.timeValid && (gC.m.hour >= 19 || gC.m.hour < 7));
    if (evening) {
      relax::start(relax::Sound::Lullaby, now);
      gPet.modify([](PetState& st) { st.mood = Mood::Sleepy; });
      toast(it ? "Ninna nanna, Pepita..." : "Lullaby time...", now);
    } else {
      gC.m.bounceMs = now;
      sfx::play(sfx::Id::Pet);
      toast(it ? "Che bello farsi cullare!" : "She loves being rocked!", now);
    }
    wake(now);
  }
}

void uiTaskMain(void*) {
  gC.lastInputMs = millis();
  TickType_t lastWake = xTaskGetTickCount();
  const TickType_t period = pdMS_TO_TICKS(1000 / UI_TARGET_FPS);
  uint32_t frames = 0, fpsT0 = millis();

  for (;;) {
    const uint32_t now = millis();
    M5.update();
    motion::poll(now);
    motion::frame(now);
    PetState s = gPet.snapshot();
    refreshModel(s, now);
    handleInput(s, now);
    handleMotion(s, now);
    serviceVoice(s, now);
    // Tilt games: the pose when the game starts is "level".
    if (games::active()) {
      const games::Phase ph = games::view().phase;
      if (ph == games::Phase::Running && gC.lastGamePhase == games::Phase::Intro &&
          games::tiltGame(games::view().kind)) {
        motion::setNeutral();
      }
      gC.lastGamePhase = ph;
    } else {
      gC.lastGamePhase = games::Phase::Result;
    }
    if (games::active() && !M5.Touch.isEnabled()) {
      games::Input none;
      const motion::State& ms = motion::state();
      none.imu = ms.present;
      none.tx = ms.tiltX;
      none.ty = ms.tiltY;
      none.gestures = ms.events;
      none.flick = ms.flickStrength;
      none.motionLevel = ms.motionLevel;
      games::update(now, none);
    }

    companion::tick(now, ai::postSimple);
    events::tick(now);
    if (gPet.tick(now, companion::night() || gC.dnd)) checkLowStats(gPet.snapshot(), now);
    applyBrightness(now);

    if (gReqTestPattern) {
      gReqTestPattern = false;
      wake(now);
      gUi.showTestPattern(now);
    }
    if (gReqSpriteMode >= 0) {
      gUi.setSpriteMode(gReqSpriteMode == 1);
      gReqSpriteMode = -1;
    }

    s = gPet.snapshot();
    // Watch face: redraw once a second only (saves power while dimmed).
    const bool slow = gC.m.watchFace && s.notice.kind == NoticeKind::None;
    if (!slow || now - gC.lastRenderMs >= 1000 || gC.m.minute != gC.lastRenderMinute) {
      gUi.render(s, gC.m, now);
      gC.lastRenderMs = now;
      gC.lastRenderMinute = gC.m.minute;
    }
    sfx::update(millis());
    relax::update(millis());

    if (++frames == 300) {
      const uint32_t t = millis();
      gUiFps = frames * 1000.0f / (t - fpsT0);
      frames = 0;
      fpsT0 = t;
    }
    // Wait for the next frame, sampling the motion sensor every ~10 ms meanwhile
    // (steps, taps and shakes need more than 30 samples a second).
    if (xTaskGetTickCount() - lastWake >= period) {
      lastWake = xTaskGetTickCount();
    } else {
      for (;;) {
        const TickType_t el = xTaskGetTickCount() - lastWake;
        if (el >= period) break;
        vTaskDelay(min<TickType_t>(period - el, pdMS_TO_TICKS(10)));
        motion::poll(millis());
      }
      lastWake += period;
    }
  }
}

// ---- Serial console ------------------------------------------------------------------------
void printHelp() {
  Serial.println(F(
      "commands:\n"
      "  status                  diagnostics (Wi-Fi, keys, clock, pet, memory)\n"
      "  wifi <ssid> [pass]      main Wi-Fi network\n"
      "  wifiadd <ssid> [pass]   add / update another known network (max 5)\n"
      "  wifidel <ssid>          forget a network      wifilist   known networks\n"
      "  key <sk-ant-...>        Anthropic API key\n"
      "  stt <key>               speech-to-text (Deepgram) key\n"
      "  admin <password>        web panel / OTA password (min 6 chars)\n"
      "  name <name>             rename the pet\n"
      "  setup                   open the phone setup access point\n"
      "  say <text>              talk to the pet as if by voice (no mic needed)\n"
      "  feed|play|pet|walk|bath|checkin|poke|morning   inject an event\n"
      "  ask <walk|play|food|bath>   show a yes/no notification\n"
      "  mood <idle|happy|curious|hungry|sleepy|alert>  force a mood\n"
      "  stats <hunger> <happiness> <energy> <hygiene>  set stats\n"
      "  xp <n>                  add experience (test growth / accessories)\n"
      "  coins <n>               add golden kibble (shop test)\n"
      "  sick | vet | gift | welcome   health / bond scenes\n"
      "  trick <sit|paw|roll|jump|bark|spin|dead>\n"
      "  note <text> | todo <text> | shop <items, comma separated>\n"
      "  remind <minutes> <text> reminder test     list   notebook dump\n"
      "  notify <text>           phone-notification test\n"
      "  relax <rain|waves|noise|fire|lullaby|breath|stop>  sleep / relax sounds\n"
      "  event <xmas|newyear|valentine|easter|halloween|bday|owner|off> [peak]  event test\n"
      "  imu [axes <0-15>]       motion sensor: tilt, steps, axis mapping\n"
      "  gesture <shake|flick|tap|rock|down|up|raise|twist>  inject a gesture\n"
      "  steps <n>               add steps (walk test)\n"
      "  weather | cal           refresh weather / calendar now\n"
      "  briefing                morning briefing\n"
      "  forget                  erase what the pet remembers about you\n"
      "  screen                  4 s colour-bar test pattern\n"
      "  render <direct|sprite>  rendering mode\n"
      "  mute | save | reset"));
}

void handleCommand(String line) {
  line.trim();
  if (line.isEmpty()) return;
  const int sp = line.indexOf(' ');
  String cmd = sp < 0 ? line : line.substring(0, sp);
  String arg = sp < 0 ? String() : line.substring(sp + 1);
  arg.trim();
  cmd.toLowerCase();
  const uint32_t now = millis();
  Settings st = settings::get();

  if (cmd == "help" || cmd == "?") {
    printHelp();
  } else if (cmd == "status") {
    ai::printStatus();
    Serial.printf("UI         : board %d, %dx%d, %s mode, %lu frames, %.1f fps, last frame %lu us\n",
                  (int)M5.getBoard(), gUi.width(), gUi.height(),
                  gUi.usingSprite() ? "sprite" : "direct", (unsigned long)gUi.frames(), gUiFps,
                  (unsigned long)gUi.lastFrameUs());
    {
      size_t used = 0, cap = 0;
      int slots = 0, decoded = 0;
      rnd::cacheStats(slots, decoded, used, cap);
      Serial.printf("Sprites    : %d/%d decoded in PSRAM, %u KB in buffers (%u KB for the pixels), PSRAM free %u KB\n",
                    decoded, slots, (unsigned)(cap / 1024), (unsigned)(used / 1024),
                    (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    }
    Serial.printf("UI task    : %s, stack %u bytes free, brightness %u\n",
                  gUiTask ? "running" : "NOT STARTED",
                  gUiTask ? (unsigned)uxTaskGetStackHighWaterMark(gUiTask) : 0u,
                  (unsigned)M5.Display.getBrightness());
  } else if (cmd == "wifi" || cmd == "wifiadd") {
    const int s2 = arg.indexOf(' ');
    const String id = s2 < 0 ? arg : arg.substring(0, s2);
    const String pw = s2 < 0 ? String() : arg.substring(s2 + 1);
    if (id.isEmpty()) { Serial.printf("usage: %s <ssid> [password]\n", cmd.c_str()); return; }
    if (cmd == "wifi") {   // main network: first in the list
      String ss[kMaxWifi], pp[kMaxWifi];
      const int n = settings::wifiList(st, ss, pp);
      String ns[kMaxWifi + 1], np[kMaxWifi + 1];
      ns[0] = id;
      np[0] = pw;
      for (int i = 0; i < n; ++i) { ns[i + 1] = ss[i]; np[i + 1] = pp[i]; }
      settings::setWifiList(st, ns, np, n + 1);
    } else if (!settings::addWifi(st, id, pw)) {
      Serial.println(F("list full (5 networks): wifidel one first"));
      return;
    }
    settings::save(st);
    Serial.printf("saved Wi-Fi '%s'\n", id.c_str());
  } else if (cmd == "wifidel") {
    if (!settings::removeWifi(st, arg)) { Serial.println(F("unknown network (see wifilist)")); return; }
    settings::save(st);
    Serial.printf("forgot Wi-Fi '%s'\n", arg.c_str());
  } else if (cmd == "wifilist") {
    String ss[kMaxWifi], pp[kMaxWifi];
    const int n = settings::wifiList(st, ss, pp);
    if (!n) Serial.println(F("no Wi-Fi network saved"));
    for (int i = 0; i < n; ++i)
      Serial.printf("%d. '%s' %s%s\n", i + 1, ss[i].c_str(), pp[i].length() ? "(password)" : "(open)",
                    i == 0 ? " - main" : "");
  } else if (cmd == "key") {
    if (!arg.startsWith("sk-ant-")) { Serial.println(F("key must start with sk-ant-")); return; }
    st.apiKey = arg;
    settings::save(st);
    Serial.println(F("Anthropic key saved"));
  } else if (cmd == "stt") {
    st.sttKey = arg;
    settings::save(st);
    Serial.println(F("speech-to-text key saved"));
  } else if (cmd == "admin") {
    if (arg.length() < 6) { Serial.println(F("min 6 characters")); return; }
    st.adminPass = arg;
    settings::save(st);
    Serial.println(F("admin password saved (reboot to apply it to ArduinoOTA)"));
  } else if (cmd == "name") {
    if (arg.isEmpty()) return;
    st.petName = arg.substring(0, 16);
    settings::save(st);
  } else if (cmd == "setup") {
    portal::requestSetupMode();
  } else if (cmd == "say") {
    if (arg.isEmpty()) return;
    ai::postText(arg.c_str());
  } else if (cmd == "feed") { post(PetEvent::Feed, now); }
  else if (cmd == "play") { post(PetEvent::Play, now); }
  else if (cmd == "pet") { post(PetEvent::Pet, now); }
  else if (cmd == "walk") { post(PetEvent::Walk, now); }
  else if (cmd == "bath") { post(PetEvent::Bath, now); }
  else if (cmd == "checkin") { post(PetEvent::CheckIn, now); }
  else if (cmd == "poke") { post(PetEvent::ButtonPress, now); }
  else if (cmd == "morning") { post(PetEvent::Morning, now); }
  else if (cmd == "ask") {
    const Wish w = wishFromString(arg.c_str());
    if (w == Wish::None) { Serial.println(F("usage: ask <walk|play|food|bath|sleep>")); return; }
    char text[PET_NOTICE_BYTES];
    snprintf(text, sizeof(text), "%s: %s?", st.petName.c_str(), wishToString(w));
    gPet.notify(NoticeKind::Ask, w, text);
    sfx::play(sfx::Id::Notify);
  } else if (cmd == "mood") {
    const Mood m = moodFromString(arg.c_str(), Mood::Count);
    if (m == Mood::Count) { Serial.println(F("unknown mood")); return; }
    gPet.modify([m](PetState& s) {
      s.mood = m;
      s.last_interaction_ms = millis();
    });
  } else if (cmd == "stats") {
    int h = 0, ha = 0, e = 0, hy = 80;
    if (sscanf(arg.c_str(), "%d %d %d %d", &h, &ha, &e, &hy) < 3) {
      Serial.println(F("usage: stats hunger happiness energy [hygiene]"));
      return;
    }
    gPet.modify([&](PetState& s) {
      s.hunger = constrain(h, 0, 100);
      s.happiness = constrain(ha, 0, 100);
      s.energy = constrain(e, 0, 100);
      s.hygiene = constrain(hy, 0, 100);
    });
  } else if (cmd == "xp") {
    gPet.addXp((uint32_t)max(0L, arg.toInt()));
  } else if (cmd == "coins") {
    progress::addCoins((int)arg.toInt());
  } else if (cmd == "sick") {
    gPet.modify([](PetState& s) { s.sick_minutes = 200; s.sick = false; s.hunger = 95; });
    Serial.println(F("sickness will start at the next pet minute"));
  } else if (cmd == "vet") { post(PetEvent::Vet, now); }
  else if (cmd == "gift") { post(PetEvent::Gift, now); }
  else if (cmd == "welcome") { post(PetEvent::Welcome, now); }
  else if (cmd == "trick") {
    static const char* const names[] = {"", "sit", "paw", "roll", "jump", "bark", "spin", "dead"};
    int t = 0;
    for (int i = 1; i < 8; ++i) if (arg == names[i]) t = i;
    if (!t) { Serial.println(F("usage: trick <sit|paw|roll|jump|bark|spin|dead>")); return; }
    ai::post(PetEvent::Trick, t);
  } else if (cmd == "note" || cmd == "todo") {
    const int id = assist::add(cmd == "note" ? assist::List::Notes : assist::List::Todo, arg.c_str());
    Serial.printf("added #%d\n", id);
  } else if (cmd == "shop") {
    int start = 0;
    while (start < (int)arg.length()) {
      int c = arg.indexOf(',', start);
      if (c < 0) c = arg.length();
      String item = arg.substring(start, c);
      item.trim();
      if (item.length()) assist::add(assist::List::Shopping, item.c_str());
      start = c + 1;
    }
  } else if (cmd == "remind") {
    const int sp2 = arg.indexOf(' ');
    if (sp2 < 0 || !clk::valid()) { Serial.println(F("usage: remind <minutes> <text> (needs the clock)")); return; }
    const int id = assist::add(assist::List::Reminders, arg.substring(sp2 + 1).c_str(),
                               time(nullptr) + arg.substring(0, sp2).toInt() * 60);
    Serial.printf("reminder #%d\n", id);
  } else if (cmd == "list") {
    Serial.println(assist::exportText());
  } else if (cmd == "notify") {
    gPet.notify(NoticeKind::Phone, Wish::None, arg.length() ? arg.c_str() : "Test");
    sfx::play(sfx::Id::Bark);
  } else if (cmd == "relax") {
    const relax::Sound snd = relax::parse(arg.c_str());
    relax::request(snd);
    Serial.printf("relax: %s\n", snd == relax::Sound::Count ? "stop" : relax::name(snd, false));
  } else if (cmd == "event") {
    static const char* const kNames[] = {"off", "xmas", "newyear", "valentine", "easter", "halloween", "bday", "owner"};
    int k = -1;
    for (int i = 0; i < 8; ++i) {
      if (arg.startsWith(kNames[i])) k = i;
    }
    if (k < 0) {
      Serial.println(F("event <xmas|newyear|valentine|easter|halloween|bday|owner|off> [peak]"));
    } else {
      events::setOverride(k == 0 ? events::Kind::Count : (events::Kind)k, arg.indexOf("peak") > 0);
      Serial.printf("event: %s\n", k == 0 ? "calendar" : events::name((events::Kind)k, false));
    }
  } else if (cmd == "imu") {
    if (arg.startsWith("axes")) motion::setAxes((uint8_t)arg.substring(4).toInt());
    motion::printDebug();
  } else if (cmd == "gesture") {
    static const char* const kG[] = {"shake", "flick", "tap", "rock", "down", "up", "raise", "twist"};
    int k = -1;
    for (int i = 0; i < 8; ++i) if (arg.startsWith(kG[i])) k = i;
    if (k < 0) Serial.println(F("gesture <shake|flick|tap|rock|down|up|raise|twist>"));
    else motion::inject((uint16_t)(1u << k));
  } else if (cmd == "steps") {
    motion::addSteps((uint32_t)max(0L, arg.toInt()));
  } else if (cmd == "weather") {
    weather::requestRefresh();
  } else if (cmd == "cal") {
    cal::requestRefresh();
    Serial.println(cal::status());
  } else if (cmd == "briefing") {
    post(PetEvent::Morning, now);
  } else if (cmd == "forget") {
    gPet.forgetFacts();
    Serial.println(F("memories erased"));
  } else if (cmd == "screen") {
    gReqTestPattern = true;
  } else if (cmd == "render") {
    if (arg == "sprite") gReqSpriteMode = 1;
    else if (arg == "direct") gReqSpriteMode = 0;
    else Serial.println(F("usage: render <direct|sprite>"));
  } else if (cmd == "mute") {
    sfx::setMuted(!sfx::muted());
    settings::setSound(!sfx::muted());
    Serial.printf("sound %s\n", sfx::muted() ? "muted" : "on");
  } else if (cmd == "save") {
    gPet.saveIfDue(now, true);
  } else if (cmd == "reset") {
    gPet.resetToDefaults();
    Serial.println(F("pet reset"));
  } else {
    Serial.println(F("unknown command - type 'help'"));
  }
}

void pollSerial() {
  static String buf;
  while (Serial.available()) {
    const char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      handleCommand(buf);
      buf = String();
    } else if (buf.length() < 200) {
      buf += c;
    }
  }
}

}  // namespace

// ---- Arduino entry points ---------------------------------------------------------------------
void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  cfg.internal_spk = true;   // ES8311 + speaker
  cfg.internal_mic = true;   // same codec; voice.cpp switches between the two
  cfg.clear_display = true;
  M5.begin(cfg);
  M5.Mic.end();              // speaker by default; the mic is opened on demand
  M5.Display.setBrightness(UI_BRIGHTNESS_ACTIVE);

  settings::begin();
  const Settings st = settings::get();

  // Boot splash drawn straight on the panel. If it stays and the home screen
  // never appears, the display works and the problem is the UI task (`status`).
  M5.Display.startWrite();
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setFont(&fonts::FreeSansBold18pt7b);
  M5.Display.setTextColor(TFT_WHITE);
  M5.Display.drawString(APP_NAME, M5.Display.width() / 2, M5.Display.height() / 2 - 20);
  M5.Display.setFont(&fonts::FreeSans12pt7b);
  M5.Display.setTextColor(TFT_PINK);
  M5.Display.drawString(st.petName.c_str(), M5.Display.width() / 2, M5.Display.height() / 2 + 24);
  M5.Display.endWrite();

  Serial.println();
  Serial.println(F("==== " APP_NAME " " FW_VERSION " - M5Stack StopWatch ===="));
  Serial.printf("board id %d | display %dx%d | PSRAM %s (%u KB) | flash %u MB\n",
                (int)M5.getBoard(), M5.Display.width(), M5.Display.height(),
                psramFound() ? "OK" : "MISSING", (unsigned)(ESP.getPsramSize() / 1024),
                (unsigned)(ESP.getFlashChipSize() / (1024 * 1024)));

  if (!LittleFS.begin(true, "/littlefs", 4, "spiffs")) {
    Serial.println(F("[fs] LittleFS mount failed (clips and diary disabled)"));
  } else {
    Serial.printf("[fs] LittleFS %u / %u KB used\n", (unsigned)(LittleFS.usedBytes() / 1024),
                  (unsigned)(LittleFS.totalBytes() / 1024));
  }

  clk::begin(st.tz.c_str());
  diary::begin();
  gPet.begin();
  sfx::begin();
  relax::begin();
  sfx::setMuted(!st.sound);
  voice::begin();
  companion::begin();
  motion::begin();
  progress::setStepsAvailable(motion::present());
  progress::begin();
  events::begin();
  assist::begin();
  tools::begin();
  weather::begin();
  cal::begin();
  gUi.begin();

  // First boot without Wi-Fi: open the phone setup portal straight away.
  const bool needSetup = st.ssid.isEmpty();   // the list is compacted: main = first known
  if (!portal::begin(needSetup)) Serial.println(F("[web] FATAL: could not start web task"));
  if (!ai::begin()) Serial.println(F("[ai] FATAL: could not start AI task"));
  if (xTaskCreatePinnedToCore(uiTaskMain, "ui", UI_TASK_STACK, nullptr, UI_TASK_PRIO, &gUiTask,
                              UI_TASK_CORE) != pdPASS) {
    gUiTask = nullptr;
    Serial.println(F("[ui] FATAL: could not start UI task"));
  }

  sfx::play(sfx::Id::Boot);
  printHelp();
}

void loop() {
  pollSerial();
  vTaskDelay(pdMS_TO_TICKS(20));
}
