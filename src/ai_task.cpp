// -----------------------------------------------------------------------------
//  ai_task.cpp
// -----------------------------------------------------------------------------
#include "ai_task.h"

#include <Preferences.h>
#include <WiFi.h>
#include <esp_heap_caps.h>

#include "audio_sfx.h"
#include "claude_client.h"
#include "config.h"

namespace ai {
namespace {

struct EventMsg {
  PetEvent ev;
  uint32_t ts;
};

constexpr const char* kCredsNs = "creds";
constexpr uint32_t kWifiRetryMs = 15000;

QueueHandle_t gQueue = nullptr;
TaskHandle_t gTask = nullptr;
ClaudeClient* gClaude = nullptr;  // created inside the task (core 0)

volatile bool gReloadCreds = true;
String gSsid, gPass;
uint32_t gLastCallMs = 0;
uint32_t gBackoffUntilMs = 0;
uint32_t gLastCheckInMs = 0;
uint32_t gLastWifiAttemptMs = 0;
uint32_t gCalls = 0, gFallbacks = 0;
int gLastHttp = 0;

void setNet(NetStatus n) {
  gPet.modify([n](PetState& s) { s.net = n; });
}

void loadCredentials() {
  Preferences p;
  String ssid = WIFI_SSID, pass = WIFI_PASSWORD, key = ANTHROPIC_API_KEY;
  if (p.begin(kCredsNs, true)) {
    ssid = p.getString("ssid", ssid);
    pass = p.getString("pass", pass);
    key = p.getString("key", key);
    p.end();
  }
  gSsid = ssid;
  gPass = pass;
  gClaude->setApiKey(key);
  Serial.printf("[ai] credentials: ssid='%s' key=%s\n", gSsid.c_str(), gClaude->maskedKey().c_str());
}

void serviceWifi(uint32_t now) {
  if (gReloadCreds) {
    gReloadCreds = false;
    loadCredentials();
    WiFi.disconnect(false, false);
    gLastWifiAttemptMs = 0;
  }
  if (WiFi.status() == WL_CONNECTED) {
    PetState s = gPet.snapshot();
    NetStatus want = (int32_t)(gBackoffUntilMs - now) > 0 ? NetStatus::Backoff : NetStatus::Online;
    if (s.net != want) {
      if (s.net != NetStatus::Backoff) {
        Serial.printf("[ai] wifi up: %s RSSI %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
      }
      setNet(want);
    }
    return;
  }
  if (gSsid.isEmpty()) {
    setNet(NetStatus::Offline);
    return;
  }
  if (gLastWifiAttemptMs == 0 || now - gLastWifiAttemptMs > kWifiRetryMs) {
    gLastWifiAttemptMs = now;
    Serial.printf("[ai] wifi connecting to '%s'...\n", gSsid.c_str());
    WiFi.disconnect(false, false);
    WiFi.begin(gSsid.c_str(), gPass.c_str());  // async; status polled above
    setNet(NetStatus::Connecting);
  }
}

void handleEvent(PetEvent ev) {
  const uint32_t now = millis();
  FallbackReason why = FallbackReason::None;

  if (!gClaude->hasApiKey()) why = FallbackReason::NoApiKey;
  else if (WiFi.status() != WL_CONNECTED) why = FallbackReason::NoWifi;
  else if ((int32_t)(gBackoffUntilMs - now) > 0) why = FallbackReason::RateLimited;
  else if (gLastCallMs && now - gLastCallMs < CLAUDE_MIN_INTERVAL_MS) why = FallbackReason::RateLimited;

  if (why != FallbackReason::None) {
    gFallbacks++;
    gPet.applyOfflineReaction(ev, why);
    sfx::play(sfx::Id::Reply);
    return;
  }

  gPet.modify([](PetState& s) { s.thinking = true; });
  const PetState snap = gPet.snapshot();
  gLastCallMs = now;
  gCalls++;

  ClaudeResult r = gClaude->ask(snap, ev);
  gLastHttp = r.http_status;

  if (r.ok) {
    Serial.printf("[claude] HTTP 200 in %lu ms (in %lu / out %lu tok) mood=%s dH=%d dHa=%d dE=%d: %s\n",
                  (unsigned long)r.latency_ms, (unsigned long)r.input_tokens,
                  (unsigned long)r.output_tokens, moodToString(r.mood), r.delta_hunger,
                  r.delta_happiness, r.delta_energy, r.reply);
    gPet.applyReaction(r.delta_hunger, r.delta_happiness, r.delta_energy, r.mood, r.reply);
    gPet.modify([](PetState& s) {
      s.thinking = false;
      s.last_fallback = FallbackReason::None;
    });
  } else {
    Serial.printf("[claude] FAILED (%s) after %lu ms: %s\n", fallbackToString(r.fail),
                  (unsigned long)r.latency_ms, r.error.c_str());
    if (r.fail == FallbackReason::RateLimited) {
      gBackoffUntilMs = millis() + r.retry_after_s * 1000UL;
      setNet(NetStatus::Backoff);
      Serial.printf("[claude] backing off for %lu s\n", (unsigned long)r.retry_after_s);
    }
    gPet.modify([](PetState& s) { s.thinking = false; });
    gFallbacks++;
    gPet.applyOfflineReaction(ev, r.fail);
  }
  sfx::play(sfx::Id::Reply);
}

void taskMain(void*) {
  gClaude = new ClaudeClient();
  WiFi.persistent(false);  // credentials live in our own NVS namespace
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(true);     // modem sleep between calls saves power

  gLastCheckInMs = millis();
  for (;;) {
    EventMsg msg;
    const bool got = xQueueReceive(gQueue, &msg, pdMS_TO_TICKS(500)) == pdTRUE;
    const uint32_t now = millis();

    serviceWifi(now);
    if (got) handleEvent(msg.ev);

    if (WiFi.status() == WL_CONNECTED && now - gLastCheckInMs > CHECKIN_INTERVAL_MS) {
      gLastCheckInMs = now;
      handleEvent(PetEvent::CheckIn);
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

bool post(PetEvent ev) {
  if (!gQueue) return false;
  EventMsg m{ev, millis()};
  if (xQueueSend(gQueue, &m, 0) != pdTRUE) {
    log_w("AI queue full, dropping %s", eventToString(ev));
    return false;
  }
  gPet.modify([](PetState& s) { s.last_interaction_ms = millis(); });
  return true;
}

void setWifiCredentials(const String& ssid, const String& password) {
  Preferences p;
  if (p.begin(kCredsNs, false)) {
    p.putString("ssid", ssid);
    p.putString("pass", password);
    p.end();
  }
  gReloadCreds = true;
}

void setApiKey(const String& key) {
  Preferences p;
  if (p.begin(kCredsNs, false)) {
    p.putString("key", key);
    p.end();
  }
  gReloadCreds = true;
}

void clearStoredCredentials() {
  Preferences p;
  if (p.begin(kCredsNs, false)) {
    p.clear();
    p.end();
  }
  gReloadCreds = true;
}

void printStatus() {
  PetState s = gPet.snapshot();
  Serial.println(F("------------------------------ status ------------------------------"));
  Serial.printf("PSRAM      : %s, %u KB total, %u KB free\n", psramFound() ? "OK" : "MISSING",
                (unsigned)(ESP.getPsramSize() / 1024), (unsigned)(ESP.getFreePsram() / 1024));
  Serial.printf("Heap (int) : %u KB free, largest block %u KB\n",
                (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
  Serial.printf("Wi-Fi      : %s ssid='%s' ip=%s rssi=%d\n",
                WiFi.status() == WL_CONNECTED ? "CONNECTED" : "down", gSsid.c_str(),
                WiFi.localIP().toString().c_str(), WiFi.RSSI());
  Serial.printf("API key    : %s\n", gClaude ? gClaude->maskedKey().c_str() : "<task not started>");
#ifdef ANTHROPIC_ROOT_CA_PEM
  Serial.println(F("TLS        : verified, pinned root CA (ANTHROPIC_ROOT_CA_PEM)"));
#else
  Serial.println(F("TLS        : verified, ESP-IDF certificate bundle (esp_http_client)"));
#endif
  Serial.printf("Model      : %s  max_tokens=%d\n", CLAUDE_MODEL, CLAUDE_MAX_TOKENS);
  Serial.printf("Claude     : %lu calls, %lu offline replies, last HTTP %d\n",
                (unsigned long)gCalls, (unsigned long)gFallbacks, gLastHttp);
  Serial.printf("Pet        : hunger=%u happy=%u energy=%u mood=%s age=%lu min\n", s.hunger,
                s.happiness, s.energy, moodToString(s.mood), (unsigned long)s.age_minutes);
  Serial.printf("Last reply : \"%s\" (fallback: %s)\n", s.last_reply,
                fallbackToString(s.last_fallback));
  Serial.printf("AI stack   : %u bytes high-water free\n",
                gTask ? (unsigned)uxTaskGetStackHighWaterMark(gTask) : 0u);
}

}  // namespace ai
