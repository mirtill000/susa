// -----------------------------------------------------------------------------
//  Susa - AI virtual pet for the M5Stack StopWatch (C152)
//
//  Task layout
//    core 1  "ui"   : input, game clock, rendering (~30 fps), sound sequencer
//    core 0  "ai"   : Wi-Fi, Claude HTTPS calls, offline fallback, NVS writes
//    core 1  loop() : USB serial console (provisioning + debug commands)
//
//  The two tasks share only `gPet` (mutex-protected PetStore) and a FreeRTOS
//  queue of PetEvent, so rendering never waits for the network.
//
//  Controls
//    BtnA click  : FEED          BtnA hold : CHECK_IN (ask how it feels)
//    BtnB click  : PLAY          BtnB hold : mute / unmute
//    Touch tap   : centre = PET, left = FEED, right = PLAY,
//                  top = CHECK_IN, bottom = BUTTON_PRESS (poke)
//    The first input while the screen is dimmed only wakes the display.
// -----------------------------------------------------------------------------
#include <Arduino.h>
#include <LittleFS.h>
#include <M5Unified.h>

#include "ai_task.h"
#include "audio_sfx.h"
#include "config.h"
#include "pet_state.h"
#include "ui_renderer.h"

namespace {

UiRenderer gUi;
TaskHandle_t gUiTask = nullptr;

// Serial-console requests for the UI task (the renderer is only touched there).
volatile bool gReqTestPattern = false;
volatile int8_t gReqSpriteMode = -1;  // -1 none, 0 direct, 1 sprite
volatile float gUiFps = 0;

// ---- UI task ---------------------------------------------------------------------------
struct InputState {
  uint32_t lastInputMs = 0;
  bool dimmed = false;
};

void wakeDisplay(InputState& in, uint32_t now) {
  in.lastInputMs = now;
  if (in.dimmed) {
    in.dimmed = false;
    M5.Display.setBrightness(UI_BRIGHTNESS_ACTIVE);
  }
}

// `fromUi` = called on the UI task (renderer state may only be touched there).
void trigger(PetEvent ev, uint32_t now, bool fromUi = true) {
  switch (ev) {
    case PetEvent::Feed: sfx::play(sfx::Id::Feed); break;
    case PetEvent::Play: sfx::play(sfx::Id::Play); break;
    case PetEvent::Pet: sfx::play(sfx::Id::Pet); break;
    default: sfx::play(sfx::Id::Click); break;
  }
  if (fromUi) gUi.notifyEvent(ev, now);
  if (!ai::post(ev)) sfx::play(sfx::Id::LowStat);  // queue full: audible "busy"
}

// Returns true if an input was consumed.
bool handleInput(InputState& in, uint32_t now) {
  PetEvent ev = PetEvent::Count;
  bool any = false;

  if (M5.BtnA.wasClicked()) { ev = PetEvent::Feed; any = true; }
  else if (M5.BtnA.wasHold()) { ev = PetEvent::CheckIn; any = true; }
  if (M5.BtnB.wasClicked()) { ev = PetEvent::Play; any = true; }
  else if (M5.BtnB.wasHold()) {
    any = true;
    sfx::setMuted(!sfx::muted());
    if (!sfx::muted()) sfx::play(sfx::Id::Click);
    Serial.printf("[ui] sound %s\n", sfx::muted() ? "muted" : "on");
  }
  if (M5.BtnPWR.wasClicked()) { ev = PetEvent::ButtonPress; any = true; }

  if (M5.Touch.isEnabled()) {
    const auto t = M5.Touch.getDetail();
    if (t.wasClicked()) {
      any = true;
      switch (gUi.zoneAt(t.x, t.y)) {
        case UiRenderer::Zone::Center: ev = PetEvent::Pet; break;
        case UiRenderer::Zone::Left: ev = PetEvent::Feed; break;
        case UiRenderer::Zone::Right: ev = PetEvent::Play; break;
        case UiRenderer::Zone::Top: ev = PetEvent::CheckIn; break;
        case UiRenderer::Zone::Bottom: ev = PetEvent::ButtonPress; break;
      }
    } else if (t.isPressed()) {
      wakeDisplay(in, now);  // keep awake while a finger is down
    }
  }

  if (!any) return false;
  const bool wasDimmed = in.dimmed;
  wakeDisplay(in, now);
  if (wasDimmed) return true;  // first touch only wakes the screen
  if (ev != PetEvent::Count) trigger(ev, now);
  return true;
}

// Chime once when a stat crosses into the danger zone (with cooldown).
void checkLowStats(const PetState& s, uint32_t now) {
  static bool wasLow[3] = {false, false, false};
  static uint32_t lastAlertMs = 0;
  const bool low[3] = {s.hunger > 100 - LOW_STAT_THRESHOLD, s.happiness < LOW_STAT_THRESHOLD,
                       s.energy < LOW_STAT_THRESHOLD};
  bool newlyLow = false;
  for (int i = 0; i < 3; ++i) {
    if (low[i] && !wasLow[i]) newlyLow = true;
    wasLow[i] = low[i];
  }
  if (newlyLow && (lastAlertMs == 0 || now - lastAlertMs > LOW_STAT_ALERT_COOLDOWN_MS)) {
    lastAlertMs = now;
    sfx::play(sfx::Id::LowStat);
  }
}

void uiTaskMain(void*) {
  InputState in;
  in.lastInputMs = millis();
  TickType_t lastWake = xTaskGetTickCount();
  const TickType_t period = pdMS_TO_TICKS(1000 / UI_TARGET_FPS);
  uint32_t frames = 0, fpsT0 = millis();

  for (;;) {
    const uint32_t now = millis();
    M5.update();
    handleInput(in, now);

    if (gPet.tick(now)) checkLowStats(gPet.snapshot(), now);

    if (!in.dimmed && now - in.lastInputMs > UI_DIM_AFTER_MS) {
      in.dimmed = true;
      M5.Display.setBrightness(UI_BRIGHTNESS_DIM);
    }

    if (gReqTestPattern) {
      gReqTestPattern = false;
      wakeDisplay(in, now);
      gUi.showTestPattern(now);
    }
    if (gReqSpriteMode >= 0) {
      gUi.setSpriteMode(gReqSpriteMode == 1);
      gReqSpriteMode = -1;
    }

    const PetState s = gPet.snapshot();  // short lock, then render lock-free
    gUi.render(s, now);
    sfx::update(millis());

    if (++frames == 300) {
      const uint32_t t = millis();
      gUiFps = frames * 1000.0f / (t - fpsT0);
      frames = 0;
      fpsT0 = t;
    }
    // Fixed-rate pacing; if a frame overran, don't try to "catch up".
    if (xTaskGetTickCount() - lastWake >= period) lastWake = xTaskGetTickCount();
    else vTaskDelayUntil(&lastWake, period);
  }
}

// ---- Serial console ----------------------------------------------------------------------
void printHelp() {
  Serial.println(F(
      "commands:\n"
      "  status                 PSRAM / Wi-Fi / TLS / key / pet diagnostics\n"
      "  wifi <ssid> [pass]     store Wi-Fi credentials in NVS\n"
      "  key <sk-ant-...>       store the Anthropic API key in NVS\n"
      "  forget                 erase stored credentials (back to secrets.h)\n"
      "  feed|play|pet|checkin|poke   inject an event (goes to Claude)\n"
      "  mood <idle|happy|curious|hungry|sleepy|alert>   force a mood (UI test)\n"
      "  stats <hunger> <happiness> <energy>             set stats\n"
      "  screen                 4 s colour-bar test pattern (display check)\n"
      "  render <direct|sprite> switch rendering mode\n"
      "  mute                   toggle sound\n"
      "  save                   persist pet state now\n"
      "  reset                  reset the pet to defaults"));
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
    const String ssid = s2 < 0 ? arg : arg.substring(0, s2);
    const String pass = s2 < 0 ? String() : arg.substring(s2 + 1);
    if (ssid.isEmpty()) { Serial.println(F("usage: wifi <ssid> [password]")); return; }
    ai::setWifiCredentials(ssid, pass);
    Serial.printf("saved Wi-Fi '%s' - reconnecting\n", ssid.c_str());
  } else if (cmd == "key") {
    if (!arg.startsWith("sk-ant-")) { Serial.println(F("key must start with sk-ant-")); return; }
    ai::setApiKey(arg);
    Serial.println(F("API key saved to NVS"));
  } else if (cmd == "forget") {
    ai::clearStoredCredentials();
    Serial.println(F("stored credentials erased"));
  } else if (cmd == "feed") { trigger(PetEvent::Feed, now, false); }
  else if (cmd == "play") { trigger(PetEvent::Play, now, false); }
  else if (cmd == "pet") { trigger(PetEvent::Pet, now, false); }
  else if (cmd == "checkin") { trigger(PetEvent::CheckIn, now, false); }
  else if (cmd == "poke") { trigger(PetEvent::ButtonPress, now, false); }
  else if (cmd == "mood") {
    const Mood m = moodFromString(arg.c_str(), Mood::Count);
    if (m == Mood::Count) { Serial.println(F("unknown mood")); return; }
    gPet.modify([m](PetState& s) {
      s.mood = m;
      s.last_interaction_ms = millis();
    });
    Serial.printf("mood -> %s\n", moodToString(m));
  } else if (cmd == "stats") {
    int h = 0, ha = 0, e = 0;
    if (sscanf(arg.c_str(), "%d %d %d", &h, &ha, &e) != 3) { Serial.println(F("usage: stats h ha e")); return; }
    gPet.modify([&](PetState& s) {
      s.hunger = constrain(h, 0, 100);
      s.happiness = constrain(ha, 0, 100);
      s.energy = constrain(e, 0, 100);
    });
  } else if (cmd == "screen") {
    gReqTestPattern = true;
    Serial.println(F("test pattern for 4 s: colour bars, white ring = safe radius, red ring = panel edge"));
  } else if (cmd == "render") {
    if (arg == "sprite") gReqSpriteMode = 1;
    else if (arg == "direct") gReqSpriteMode = 0;
    else Serial.println(F("usage: render <direct|sprite>"));
  } else if (cmd == "mute") {
    sfx::setMuted(!sfx::muted());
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

// ---- Arduino entry points -------------------------------------------------------------
void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  cfg.internal_spk = true;   // ES8311 + 1 W speaker
  cfg.internal_mic = false;  // codec is shared; we only need playback
  cfg.clear_display = true;
  M5.begin(cfg);
  M5.Display.setBrightness(UI_BRIGHTNESS_ACTIVE);

  // Boot splash drawn straight on the panel. If it stays up and the face never
  // appears, the display works and the problem is in the UI task (see `status`).
  M5.Display.startWrite();
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.drawCircle(M5.Display.width() / 2, M5.Display.height() / 2, UI_SAFE_RADIUS, TFT_DARKGREY);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setFont(&fonts::FreeSansBold18pt7b);
  M5.Display.setTextColor(TFT_WHITE);
  M5.Display.drawString(PET_NAME, M5.Display.width() / 2, M5.Display.height() / 2);
  M5.Display.endWrite();

  Serial.println();
  Serial.println(F("==== " PET_NAME " virtual pet - M5Stack StopWatch ===="));
  Serial.printf("board id %d | display %dx%d | PSRAM %s (%u KB) | flash %u MB\n",
                (int)M5.getBoard(), M5.Display.width(), M5.Display.height(),
                psramFound() ? "OK" : "MISSING", (unsigned)(ESP.getPsramSize() / 1024),
                (unsigned)(ESP.getFlashChipSize() / (1024 * 1024)));

  if (!LittleFS.begin(true, "/littlefs", 4, "spiffs")) {
    Serial.println(F("[fs] LittleFS mount failed (clips disabled)"));
  } else {
    Serial.printf("[fs] LittleFS %u / %u KB used\n", (unsigned)(LittleFS.usedBytes() / 1024),
                  (unsigned)(LittleFS.totalBytes() / 1024));
  }

  gPet.begin();
  sfx::begin();
  gUi.begin();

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
  vTaskDelay(pdMS_TO_TICKS(20));  // yields; the real work runs in the tasks
}
