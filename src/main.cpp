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
//    BtnA click : next page (Home > Needs > Memory > Timer > Style)
//    BtnA hold  : push-to-talk (speak, release to send)
//    BtnB click : action menu (open / close)     BtnB hold : mute / unmute
//    Notices    : BtnB = yes (✓), BtnA = no (✗), or tap the buttons
//    Touch      : swipe left/right = pages, tap the dog = cuddles,
//                 Timer page tap = start/stop Pomodoro,
//                 Style page arrows = accessory, tap dog = wear it
//    The first input while the screen is dimmed only wakes the display.
// -----------------------------------------------------------------------------
#include <Arduino.h>
#include <LittleFS.h>
#include <M5Unified.h>

#include "ai_task.h"
#include "audio_sfx.h"
#include "clock_service.h"
#include "companion.h"
#include "config.h"
#include "diary.h"
#include "games.h"
#include "pet_state.h"
#include "settings.h"
#include "ui_renderer.h"
#include "voice.h"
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
  uint32_t lastNoticeSeq = 0;
  uint32_t noticeSinceMs = 0;
  uint32_t lastLevelSeq = 0;
};
UiCtl gC;

void toast(const char* text, uint32_t now) {
  strlcpy(gC.m.toast, text, sizeof(gC.m.toast));
  gC.m.toastUntilMs = now + 2500;
}

void wake(uint32_t now) {
  gC.lastInputMs = now;
  gC.dimmed = false;
}

void applyBrightness(uint32_t now) {
  uint8_t want = UI_BRIGHTNESS_ACTIVE;
  if (gC.dimmed) want = gC.m.night ? UI_BRIGHTNESS_NIGHT : UI_BRIGHTNESS_DIM;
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
    case 2: post(PetEvent::Walk, now); break;
    case 3: post(PetEvent::Bath, now); break;
    case 4: post(PetEvent::Pet, now); break;
    case 5:
      if (gC.m.night) { toast(gC.m.italian ? "Shh... ora si dorme" : "Shh... sleeping time", now); break; }
      games::start(games::Kind::Catch, now, gUi.width(), gUi.height());
      break;
    case 6:
      if (gC.m.night) { toast(gC.m.italian ? "Shh... ora si dorme" : "Shh... sleeping time", now); break; }
      games::start(games::Kind::Reflex, now, gUi.width(), gUi.height());
      break;
    case 7: portal::requestSetupMode(); break;
    default: break;
  }
}

void answerNotice(const PetState& s, bool yes, uint32_t now) {
  const PetEvent ev = companion::answer(s.notice.wish, yes);
  sfx::play(sfx::Id::Click);
  if (ev != PetEvent::Count) post(ev, now);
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
    if (M5.BtnPWR.wasClicked()) games::quit();
    if (games::update(now, in)) {
      const games::View& v = games::view();
      ai::post(PetEvent::Game, v.score, v.kind == games::Kind::Catch ? "catch" : "reflex");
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

  // ---- Notice on top ----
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

  if (M5.BtnPWR.wasClicked()) {
    gC.m.menuOpen = false;
    gC.m.page = Page::Home;
    return;
  }
  if (M5.BtnB.wasClicked()) {
    gC.m.menuOpen = !gC.m.menuOpen;
    sfx::play(sfx::Id::Click);
    return;
  }

  // ---- Menu ----
  if (gC.m.menuOpen) {
    if (M5.BtnA.wasClicked()) gC.m.menuOpen = false;
    if (t.wasClicked()) {
      const int i = gUi.menuItemAt(t.x, t.y);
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
  if (!t.wasClicked()) return;

  switch (gC.m.page) {
    case Page::Home:
      if (gUi.dogAt(t.x, t.y, s)) post(PetEvent::Pet, now);
      else if (t.y < 110) post(PetEvent::ButtonPress, now);
      break;
    case Page::Timer:
      if (gUi.timerCenterAt(t.x, t.y)) {
        companion::pomoToggle(now);
        sfx::play(sfx::Id::Click);
      }
      break;
    case Page::Style: {
      const int dir = gUi.styleArrowAt(t.x, t.y);
      if (dir) {
        gC.m.styleSel = (gC.m.styleSel + kAccessoryCount + dir) % kAccessoryCount;
        sfx::play(sfx::Id::Click);
      } else if (gUi.dogAt(t.x, 265, s) && abs(t.y - 265) < 90) {
        if (levelForXp(s.xp) >= accessoryUnlockLevel(gC.m.styleSel)) {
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
    gC.m.accessory = st.accessory;
  }
  gC.m.night = companion::night();
  tm t;
  gC.m.timeValid = clk::localTime(t);
  if (gC.m.timeValid) {
    gC.m.hour = t.tm_hour;
    gC.m.minute = t.tm_min;
  }
  if (gC.lastBatteryMs == 0 || now - gC.lastBatteryMs > 10000) {
    gC.lastBatteryMs = now;
    gC.m.battery = M5.Power.getBatteryLevel();
    gC.m.charging = M5.Power.isCharging() == m5::Power_Class::is_charging;
  }
  gC.m.wifiOn = s.net == NetStatus::Online || s.net == NetStatus::Backoff;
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
    if (s.notice.kind != NoticeKind::None) wake(now);
  }
  // Unanswered notices go away by themselves (questions count as "no").
  if (s.notice.kind != NoticeKind::None) {
    const uint32_t ttl = s.notice.kind == NoticeKind::Ask ? 10 * 60000UL : 3 * 60000UL;
    if (now - gC.noticeSinceMs > ttl) gPet.clearNotice();
  }
  if (s.levelup_seq != gC.lastLevelSeq) {
    if (gC.lastLevelSeq != 0 || s.levelup_seq > 1) {
      sfx::play(sfx::Id::LevelUp);
      wake(now);
    }
    gC.lastLevelSeq = s.levelup_seq;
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
    PetState s = gPet.snapshot();
    refreshModel(s, now);
    handleInput(s, now);
    serviceVoice(s, now);
    if (games::active() && !M5.Touch.isEnabled()) {
      games::Input none;
      games::update(now, none);
    }

    companion::tick(now, ai::postSimple);
    if (gPet.tick(now, companion::night())) checkLowStats(gPet.snapshot(), now);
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
    gUi.render(s, gC.m, now);
    sfx::update(millis());

    if (++frames == 300) {
      const uint32_t t = millis();
      gUiFps = frames * 1000.0f / (t - fpsT0);
      frames = 0;
      fpsT0 = t;
    }
    if (xTaskGetTickCount() - lastWake >= period) lastWake = xTaskGetTickCount();
    else vTaskDelayUntil(&lastWake, period);
  }
}

// ---- Serial console ------------------------------------------------------------------------
void printHelp() {
  Serial.println(F(
      "commands:\n"
      "  status                  diagnostics (Wi-Fi, keys, clock, pet, memory)\n"
      "  wifi <ssid> [pass]      Wi-Fi credentials\n"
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
    Serial.printf("UI task    : %s, stack %u bytes free, brightness %u\n",
                  gUiTask ? "running" : "NOT STARTED",
                  gUiTask ? (unsigned)uxTaskGetStackHighWaterMark(gUiTask) : 0u,
                  (unsigned)M5.Display.getBrightness());
  } else if (cmd == "wifi") {
    const int s2 = arg.indexOf(' ');
    st.ssid = s2 < 0 ? arg : arg.substring(0, s2);
    st.pass = s2 < 0 ? String() : arg.substring(s2 + 1);
    if (st.ssid.isEmpty()) { Serial.println(F("usage: wifi <ssid> [password]")); return; }
    settings::save(st);
    Serial.printf("saved Wi-Fi '%s' - reconnecting\n", st.ssid.c_str());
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
  sfx::setMuted(!st.sound);
  voice::begin();
  companion::begin();
  gUi.begin();

  // First boot without Wi-Fi: open the phone setup portal straight away.
  const bool needSetup = st.ssid.isEmpty();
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
