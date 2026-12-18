// -----------------------------------------------------------------------------
//  ai_task.cpp
// -----------------------------------------------------------------------------
#include "ai_task.h"

#include <WiFi.h>
#include <esp_heap_caps.h>

#include "audio_sfx.h"
#include "claude_client.h"
#include "clock_service.h"
#include "companion.h"
#include "config.h"
#include "diary.h"
#include "settings.h"
#include "voice.h"
#include "web_portal.h"

namespace ai {
namespace {

struct EventMsg {
  PetEvent ev;
  int value;
  char game[8];
};

constexpr uint32_t kWifiRetryMs = 15000;

QueueHandle_t gQueue = nullptr;
TaskHandle_t gTask = nullptr;
ClaudeClient* gClaude = nullptr;

uint32_t gSettingsRev = 0;
Settings gCfg;
uint32_t gLastCallMs = 0;
uint32_t gBackoffUntilMs = 0;
uint32_t gLastCheckInMs = 0;
uint32_t gLastWifiAttemptMs = 0;
uint32_t gLastStatsMs = 0;
uint32_t gCalls = 0, gFallbacks = 0, gSttCalls = 0;
int gLastHttp = 0;
String gLastError;
bool gWasConnected = false;
char gTyped[PET_SAID_BYTES] = {0};   // postText(); value == 1 marks it

void setNet(NetStatus n) {
  gPet.modify([n](PetState& s) { s.net = n; });
}

void reloadSettings() {
  gSettingsRev = settings::revision();
  const String oldSsid = gCfg.ssid, oldPass = gCfg.pass;
  gCfg = settings::get();
  gClaude->setApiKey(gCfg.apiKey);
  gClaude->setPersona({gCfg.petName, gCfg.gender, gCfg.language});
  setenv("TZ", gCfg.tz.c_str(), 1);
  tzset();
  Serial.printf("[ai] settings: ssid='%s' claude=%s stt=%s pet=%s lang=%s\n", gCfg.ssid.c_str(),
                settings::masked(gCfg.apiKey).c_str(), settings::masked(gCfg.sttKey).c_str(),
                gCfg.petName.c_str(), gCfg.language.c_str());
  if (oldSsid != gCfg.ssid || oldPass != gCfg.pass) {
    if (!portal::apMode()) WiFi.disconnect(false, false);
    gLastWifiAttemptMs = 0;
  }
}

void serviceWifi(uint32_t now) {
  if (portal::apMode()) {
    setNet(NetStatus::SetupAp);
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    const NetStatus want =
        (int32_t)(gBackoffUntilMs - now) > 0 ? NetStatus::Backoff : NetStatus::Online;
    if (!gWasConnected) {
      gWasConnected = true;
      Serial.printf("[ai] wifi up: %s RSSI %d dBm\n", WiFi.localIP().toString().c_str(),
                    WiFi.RSSI());
      clk::startNtp(gCfg.tz.c_str());
      portal::onStationUp();
    }
    if (gPet.snapshot().net != want) setNet(want);
    return;
  }
  gWasConnected = false;
  if (gCfg.ssid.isEmpty()) {
    setNet(NetStatus::Offline);
    return;
  }
  if (gLastWifiAttemptMs == 0 || now - gLastWifiAttemptMs > kWifiRetryMs) {
    gLastWifiAttemptMs = now;
    Serial.printf("[ai] wifi connecting to '%s'...\n", gCfg.ssid.c_str());
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    WiFi.setHostname(WEB_HOSTNAME);
    WiFi.begin(gCfg.ssid.c_str(), gCfg.pass.c_str());
    setNet(NetStatus::Connecting);
  }
}

// Events the pet refuses at night without bothering Claude.
bool nightRefuses(PetEvent ev) {
  return ev == PetEvent::Play || ev == PetEvent::Walk || ev == PetEvent::ButtonPress ||
         ev == PetEvent::CheckIn;
}

uint32_t xpFor(PetEvent ev) {
  switch (ev) {
    case PetEvent::Feed: return 5;
    case PetEvent::Play: return 8;
    case PetEvent::Pet: return 3;
    case PetEvent::Walk: return 12;
    case PetEvent::Bath: return 6;
    case PetEvent::Voice: return 4;
    default: return 0;
  }
}

Activity sceneFor(PetEvent ev, const ClaudeResult& r) {
  // Claude may refuse (e.g. too tired to play): no scene if it did not help.
  switch (ev) {
    case PetEvent::Feed: return r.delta_hunger < 0 ? Activity::Eat : Activity::None;
    case PetEvent::Play: return r.delta_happiness > 0 ? Activity::Play : Activity::None;
    case PetEvent::Walk: return r.delta_happiness > 0 ? Activity::Walk : Activity::None;
    case PetEvent::Bath: return r.delta_hygiene > 0 ? Activity::Bath : Activity::None;
    case PetEvent::Voice: return Activity::Talk;
    default: return Activity::None;
  }
}

void logDiary(PetEvent ev, const char* said, bool fromClaude) {
  const PetState s = gPet.snapshot();
  diary::logReply(eventToString(ev), said, s.last_reply, s, fromClaude);
}

void offline(PetEvent ev, FallbackReason why, int value, const char* said) {
  gFallbacks++;
  gPet.applyOfflineReaction(ev, why, value);
  logDiary(ev, said, false);
  sfx::play(sfx::Id::Reply);
}

void handleEvent(const EventMsg& m) {
  const uint32_t now = millis();
  PetEvent ev = m.ev;
  AskContext ctx;
  ctx.event = ev;
  ctx.value = m.value;
  ctx.game = m.game[0] ? m.game : nullptr;
  ctx.night = companion::night();
  ctx.evening = companion::evening();

  // ---- Voice: speech-to-text first ------------------------------------------------
  String said;
  if (ev == PetEvent::Voice && m.value == 1) {
    said = gTyped;
    gPet.modify([&](PetState& s) { strlcpy(s.last_said, gTyped, sizeof(s.last_said)); });
    ctx.said = said.c_str();
  } else if (ev == PetEvent::Voice) {
    if (WiFi.status() != WL_CONNECTED) {
      voice::release();
      offline(ev, FallbackReason::NoWifi, 0, nullptr);
      return;
    }
    gPet.modify([](PetState& s) { s.thinking = true; });
    String err;
    gSttCalls++;
    const bool ok = voice::transcribe(gCfg.sttKey, gCfg.language, said, err);
    if (!ok) {
      Serial.printf("[voice] failed: %s\n", err.c_str());
      gLastError = "STT: " + err;
      gPet.modify([](PetState& s) {
        s.thinking = false;
        s.last_said[0] = 0;
      });
      offline(ev, FallbackReason::BadResponse, 0, nullptr);
      return;
    }
    gPet.modify([&](PetState& s) {
      sanitizeText(said.c_str(), s.last_said, sizeof(s.last_said), PET_SAID_BYTES / 2);
    });
    ctx.said = said.c_str();
  }

  FallbackReason why = FallbackReason::None;
  if (ctx.night && nightRefuses(ev)) why = FallbackReason::Night;
  else if (!gClaude->hasApiKey()) why = FallbackReason::NoApiKey;
  else if (WiFi.status() != WL_CONNECTED) why = FallbackReason::NoWifi;
  else if ((int32_t)(gBackoffUntilMs - now) > 0) why = FallbackReason::RateLimited;
  else if (gLastCallMs && now - gLastCallMs < CLAUDE_MIN_INTERVAL_MS) why = FallbackReason::RateLimited;
  if (why != FallbackReason::None) {
    gPet.modify([](PetState& s) { s.thinking = false; });
    offline(ev, why, m.value, ctx.said);
    return;
  }

  gPet.modify([](PetState& s) { s.thinking = true; });
  const PetState snap = gPet.snapshot();
  gLastCallMs = now;
  gCalls++;
  ClaudeResult r = gClaude->ask(snap, ctx);
  gLastHttp = r.http_status;

  if (r.ok) {
    Serial.printf("[claude] %s 200 in %lu ms (%lu/%lu tok) %s dH=%d dHa=%d dE=%d dHy=%d wish=%s: %s\n",
                  eventToString(ev), (unsigned long)r.latency_ms, (unsigned long)r.input_tokens,
                  (unsigned long)r.output_tokens, moodToString(r.mood), r.delta_hunger,
                  r.delta_happiness, r.delta_energy, r.delta_hygiene, wishToString(r.wish), r.reply);
    gPet.applyReaction(r.delta_hunger, r.delta_happiness, r.delta_energy, r.delta_hygiene, r.mood,
                       r.reply, sceneFor(ev, r), xpFor(ev));
    if (r.remember[0]) {
      Serial.printf("[claude] remembering: %s\n", r.remember);
      gPet.remember(r.remember);
    }
    gPet.modify([&](PetState& s) {
      s.thinking = false;
      s.last_fallback = FallbackReason::None;
      s.wish = r.wish;
      if (ev == PetEvent::Walk && r.delta_happiness > 0) s.last_walk_age = s.age_minutes;
    });
    logDiary(ev, ctx.said, true);
    sfx::play(sfx::Id::Reply);
    return;
  }

  Serial.printf("[claude] FAILED (%s) after %lu ms: %s\n", fallbackToString(r.fail),
                (unsigned long)r.latency_ms, r.error.c_str());
  gLastError = r.error;
  if (r.fail == FallbackReason::RateLimited) {
    gBackoffUntilMs = millis() + r.retry_after_s * 1000UL;
    setNet(NetStatus::Backoff);
  }
  gPet.modify([](PetState& s) { s.thinking = false; });
  offline(ev, r.fail, m.value, ctx.said);
}

void taskMain(void*) {
  gClaude = new ClaudeClient();
  WiFi.persistent(false);  // credentials live in our own NVS namespace
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(true);
  reloadSettings();

  gLastCheckInMs = millis();
  gLastStatsMs = millis();
  for (;;) {
    EventMsg msg;
    const bool got = xQueueReceive(gQueue, &msg, pdMS_TO_TICKS(500)) == pdTRUE;
    const uint32_t now = millis();

    if (settings::revision() != gSettingsRev) reloadSettings();
    serviceWifi(now);
    clk::service();
    if (got) handleEvent(msg);

    // Spontaneous check-ins: daytime only, never while the user is busy.
    if (WiFi.status() == WL_CONNECTED && !companion::night() &&
        companion::pomoState() != companion::Pomo::Work &&
        now - gLastCheckInMs > CHECKIN_INTERVAL_MS) {
      gLastCheckInMs = now;
      EventMsg c{PetEvent::CheckIn, 0, {0}};
      handleEvent(c);
    }
    if (now - gLastStatsMs > STATS_SAMPLE_MS) {
      gLastStatsMs = now;
      diary::sampleStats(gPet.snapshot());
    }
    gPet.saveIfDue(millis());  // flash writes happen on core 0, never in the UI
  }
}

}  // namespace

bool begin() {
  gQueue = xQueueCreate(AI_QUEUE_LEN, sizeof(EventMsg));
  if (!gQueue) return false;
  return xTaskCreatePinnedToCore(taskMain, "ai", AI_TASK_STACK, nullptr, AI_TASK_PRIO, &gTask,
                                 AI_TASK_CORE) == pdPASS;
}

bool post(PetEvent ev, int value, const char* game) {
  if (!gQueue) return false;
  EventMsg m{ev, value, {0}};
  if (game) strlcpy(m.game, game, sizeof(m.game));
  if (xQueueSend(gQueue, &m, 0) != pdTRUE) {
    log_w("AI queue full, dropping %s", eventToString(ev));
    return false;
  }
  gPet.modify([](PetState& s) { s.last_interaction_ms = millis(); });
  return true;
}

bool postSimple(PetEvent ev, int value) { return post(ev, value, nullptr); }

bool postText(const char* said) {
  sanitizeText(said, gTyped, sizeof(gTyped), PET_SAID_BYTES / 2);
  return post(PetEvent::Voice, 1, nullptr);
}

void printStatus() {
  const PetState s = gPet.snapshot();
  const Settings c = settings::get();
  Serial.println(F("------------------------------ status ------------------------------"));
  Serial.printf("Firmware   : " APP_NAME " " FW_VERSION "\n");
  Serial.printf("PSRAM      : %s, %u KB total, %u KB free\n", psramFound() ? "OK" : "MISSING",
                (unsigned)(ESP.getPsramSize() / 1024), (unsigned)(ESP.getFreePsram() / 1024));
  Serial.printf("Heap (int) : %u KB free, largest block %u KB\n",
                (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
  if (portal::apMode()) {
    Serial.printf("Wi-Fi      : SETUP access point '%s' (password on screen) -> http://192.168.4.1\n",
                  portal::apSsid().c_str());
  } else {
    Serial.printf("Wi-Fi      : %s ssid='%s' ip=%s rssi=%d\n",
                  WiFi.status() == WL_CONNECTED ? "CONNECTED" : "down", c.ssid.c_str(),
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
  }
  Serial.printf("Web panel  : %s\n", portal::panelInfo().c_str());
  tm t;
  if (clk::localTime(t)) {
    Serial.printf("Clock      : %02d:%02d %s%s\n", t.tm_hour, t.tm_min,
                  companion::night() ? "(night)" : "(day)", companion::evening() ? " bedtime soon" : "");
  } else {
    Serial.println(F("Clock      : not set yet (needs NTP or RTC)"));
  }
  Serial.printf("Claude key : %s  model %s\n", settings::masked(c.apiKey).c_str(), CLAUDE_MODEL);
  Serial.printf("STT key    : %s  mic %s\n", settings::masked(c.sttKey).c_str(),
                voice::available() ? "buffer ok" : "unavailable");
  Serial.println(F("TLS        : verified, ESP-IDF certificate bundle (esp_http_client)"));
  Serial.printf("Calls      : %lu Claude, %lu STT, %lu offline replies, last HTTP %d\n",
                (unsigned long)gCalls, (unsigned long)gSttCalls, (unsigned long)gFallbacks, gLastHttp);
  if (gLastError.length()) Serial.printf("Last error : %s\n", gLastError.c_str());
  const uint8_t lvl = levelForXp(s.xp);
  Serial.printf("Pet        : %s Lv.%u (%s) xp=%lu  hunger=%u happy=%u energy=%u hygiene=%u mood=%s%s\n",
                c.petName.c_str(), lvl, stageName(stageForLevel(lvl)), (unsigned long)s.xp,
                s.hunger, s.happiness, s.energy, s.hygiene, moodToString(s.mood),
                s.asleep ? " (asleep)" : "");
  for (uint8_t i = 0; i < s.fact_count; ++i) Serial.printf("Memory %u   : %s\n", i + 1, s.facts[i]);
  Serial.printf("Last reply : \"%s\" (fallback: %s)\n", s.last_reply,
                fallbackToString(s.last_fallback));
  Serial.printf("AI stack   : %u bytes high-water free\n",
                gTask ? (unsigned)uxTaskGetStackHighWaterMark(gTask) : 0u);
}

}  // namespace ai
