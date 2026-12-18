// -----------------------------------------------------------------------------
//  claude_client.cpp
//
//  POST https://api.anthropic.com/v1/messages
//    x-api-key: <key>
//    anthropic-version: 2023-06-01
//    content-type: application/json
//
//  The model must answer with exactly:
//    {"reply":"...","mood":"happy|curious|sleepy|hungry|alert",
//     "delta_hunger":int,"delta_happiness":int,"delta_energy":int}
// -----------------------------------------------------------------------------
#include "claude_client.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>

#include <new>

#include "config.h"

namespace {

// ArduinoJson v7 allocator that prefers PSRAM and falls back to internal RAM.
struct SpiRamAllocator : ArduinoJson::Allocator {
  void* allocate(size_t size) override {
    void* p = psramFound() ? heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : nullptr;
    return p ? p : malloc(size);
  }
  void deallocate(void* ptr) override { heap_caps_free(ptr); }
  void* reallocate(void* ptr, size_t newSize) override {
    void* p = psramFound() ? heap_caps_realloc(ptr, newSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
                           : nullptr;
    return p ? p : realloc(ptr, newSize);
  }
};
SpiRamAllocator gJsonAllocator;

// Compact system prompt: kept constant so it is byte-identical on every call.
const char kSystemPrompt[] =
    "You are " PET_NAME ", a tiny virtual pet living inside a round smartwatch screen. "
    "Each user message is a JSON snapshot of your stats plus the event that just happened. "
    "Stats are 0-100; hunger 0=full, 100=starving. "
    "Answer with ONLY one JSON object, no markdown, no code fences, no extra text: "
    "{\"reply\":string,\"mood\":\"happy|curious|sleepy|hungry|alert\","
    "\"delta_hunger\":int,\"delta_happiness\":int,\"delta_energy\":int}. "
    "reply: max 90 characters, plain ASCII, no emoji, cute and playful, "
    "language: " PET_LANGUAGE ". "
    "Deltas between -25 and 25. FEED lowers hunger (unless already full); "
    "PLAY raises happiness, costs energy, adds a bit of hunger (refuse if energy<15); "
    "PET raises happiness; CHECK_IN reflects your state with small deltas; "
    "BUTTON_PRESS is a poke, tiny reaction. "
    "Prefer mood sleepy if energy<20, hungry if hunger>70.";

constexpr int kDeltaLimit = 25;

}  // namespace

ClaudeClient::ClaudeClient() {
#if CLAUDE_HISTORY_TURNS > 0
  void* mem = psramFound() ? heap_caps_malloc(sizeof(Turn) * CLAUDE_HISTORY_TURNS, MALLOC_CAP_SPIRAM)
                           : malloc(sizeof(Turn) * CLAUDE_HISTORY_TURNS);
  if (mem) {
    history_ = static_cast<Turn*>(mem);
    for (int i = 0; i < CLAUDE_HISTORY_TURNS; ++i) new (&history_[i]) Turn();
  }
#endif
}

ClaudeClient::~ClaudeClient() {
  if (!history_) return;
  for (int i = 0; i < CLAUDE_HISTORY_TURNS; ++i) history_[i].~Turn();
  heap_caps_free(history_);
}

String ClaudeClient::maskedKey() const {
  if (apiKey_.isEmpty()) return "<none>";
  String m = apiKey_.substring(0, min<int>(7, apiKey_.length()));
  m += "...";
  if (apiKey_.length() > 11) m += apiKey_.substring(apiKey_.length() - 4);
  m += " (" + String(apiKey_.length()) + " chars)";
  return m;
}

void ClaudeClient::clearHistory() {
  for (uint8_t i = 0; history_ && i < CLAUDE_HISTORY_TURNS; ++i) {
    history_[i].user = String();
    history_[i].assistant = String();
  }
  historyCount_ = 0;
  historyHead_ = 0;
}

void ClaudeClient::pushHistory(const String& user, const String& assistant) {
#if CLAUDE_HISTORY_TURNS > 0
  if (!history_) return;
  uint8_t slot;
  if (historyCount_ < CLAUDE_HISTORY_TURNS) {
    slot = (historyHead_ + historyCount_) % CLAUDE_HISTORY_TURNS;
    historyCount_++;
  } else {
    slot = historyHead_;  // overwrite the oldest
    historyHead_ = (historyHead_ + 1) % CLAUDE_HISTORY_TURNS;
  }
  history_[slot].user = user;
  history_[slot].assistant = assistant;
#else
  (void)user;
  (void)assistant;
#endif
}

// Compact per-turn payload: the pet's state, the event, and nothing else.
String ClaudeClient::buildUserTurn(const PetState& s, PetEvent ev) const {
  JsonDocument doc(&gJsonAllocator);
  doc["event"] = eventToString(ev);
  doc["hunger"] = s.hunger;
  doc["happiness"] = s.happiness;
  doc["energy"] = s.energy;
  doc["mood"] = moodToString(s.mood);
  doc["age_minutes"] = s.age_minutes;
  String out;
  serializeJson(doc, out);
  return out;
}

bool ClaudeClient::buildRequestBody(const String& userTurn, String& out) const {
  JsonDocument doc(&gJsonAllocator);
  doc["model"] = CLAUDE_MODEL;
  doc["max_tokens"] = CLAUDE_MAX_TOKENS;
  doc["system"] = kSystemPrompt;

#if CLAUDE_DISABLE_THINKING
  doc["thinking"]["type"] = "disabled";
#endif

  JsonObject outputConfig;
  if (strlen(CLAUDE_EFFORT) > 0) {
    outputConfig = doc["output_config"].to<JsonObject>();
    outputConfig["effort"] = CLAUDE_EFFORT;
  }
#if CLAUDE_STRUCTURED_OUTPUT
  if (outputConfig.isNull()) outputConfig = doc["output_config"].to<JsonObject>();
  JsonObject format = outputConfig["format"].to<JsonObject>();
  format["type"] = "json_schema";
  JsonObject schema = format["schema"].to<JsonObject>();
  schema["type"] = "object";
  schema["additionalProperties"] = false;
  JsonObject props = schema["properties"].to<JsonObject>();
  props["reply"]["type"] = "string";
  props["mood"]["type"] = "string";
  JsonArray moods = props["mood"]["enum"].to<JsonArray>();
  for (const char* m : {"happy", "curious", "sleepy", "hungry", "alert"}) moods.add(m);
  props["delta_hunger"]["type"] = "integer";
  props["delta_happiness"]["type"] = "integer";
  props["delta_energy"]["type"] = "integer";
  JsonArray req = schema["required"].to<JsonArray>();
  for (const char* k : {"reply", "mood", "delta_hunger", "delta_happiness", "delta_energy"}) req.add(k);
#endif

  // messages[]: rolling history (oldest first) then the new user turn.
  JsonArray messages = doc["messages"].to<JsonArray>();
  for (uint8_t i = 0; history_ && i < historyCount_; ++i) {
    const Turn& t = history_[(historyHead_ + i) % CLAUDE_HISTORY_TURNS];
    JsonObject u = messages.add<JsonObject>();
    u["role"] = "user";
    u["content"] = t.user;
    JsonObject a = messages.add<JsonObject>();
    a["role"] = "assistant";
    a["content"] = t.assistant;
  }
  JsonObject u = messages.add<JsonObject>();
  u["role"] = "user";
  u["content"] = userTurn;

  if (doc.overflowed()) return false;
  out = String();
  out.reserve(measureJson(doc) + 1);
  serializeJson(doc, out);
  return true;
}

String ClaudeClient::stripCodeFences(const String& text) {
  String t = text;
  t.trim();
  if (t.startsWith("```")) {
    int nl = t.indexOf('\n');
    t = nl >= 0 ? t.substring(nl + 1) : t.substring(3);  // drop ``` or ```json
    int end = t.lastIndexOf("```");
    if (end >= 0) t = t.substring(0, end);
    t.trim();
  }
  // Be lenient with stray prose around the object.
  int a = t.indexOf('{');
  int b = t.lastIndexOf('}');
  if (a >= 0 && b > a) t = t.substring(a, b + 1);
  return t;
}

bool ClaudeClient::parsePetJson(const String& text, ClaudeResult& r) {
  JsonDocument doc(&gJsonAllocator);
  DeserializationError err = deserializeJson(doc, text);
  if (err) {
    r.error = String("pet JSON: ") + err.c_str();
    return false;
  }
  const char* reply = doc["reply"] | "";
  if (!*reply) {
    r.error = "pet JSON: missing reply";
    return false;
  }
  sanitizeReply(reply, r.reply, sizeof(r.reply));
  r.mood = moodFromString(doc["mood"] | "idle", Mood::Idle);
  r.delta_hunger = constrain((int)(doc["delta_hunger"] | 0), -kDeltaLimit, kDeltaLimit);
  r.delta_happiness = constrain((int)(doc["delta_happiness"] | 0), -kDeltaLimit, kDeltaLimit);
  r.delta_energy = constrain((int)(doc["delta_energy"] | 0), -kDeltaLimit, kDeltaLimit);
  return true;
}

bool ClaudeClient::parseResponse(const String& body, ClaudeResult& r, String& assistantJson) const {
  JsonDocument doc(&gJsonAllocator);
  DeserializationError err = deserializeJson(doc, body);
  if (err) {
    r.error = String("envelope JSON: ") + err.c_str();
    return false;
  }

  const char* stop = doc["stop_reason"] | "";
  r.input_tokens = doc["usage"]["input_tokens"] | 0;
  r.output_tokens = doc["usage"]["output_tokens"] | 0;
  if (strcmp(stop, "refusal") == 0) {
    r.error = "stop_reason=refusal";
    return false;
  }

  // Spec: content[0].text. Models that think may put a "thinking" block first,
  // so take the first block whose type is "text".
  String text;
  for (JsonObject block : doc["content"].as<JsonArray>()) {
    if (strcmp(block["type"] | "", "text") == 0) {
      text = block["text"] | "";
      break;
    }
  }
  if (text.isEmpty()) {
    r.error = String("no text block (stop_reason=") + stop + ")";
    return false;
  }

  assistantJson = stripCodeFences(text);
  if (!parsePetJson(assistantJson, r)) {
    if (strcmp(stop, "max_tokens") == 0) r.error += " (truncated by max_tokens)";
    return false;
  }
  return true;
}

ClaudeResult ClaudeClient::ask(const PetState& state, PetEvent event) {
  ClaudeResult r;
  if (!hasApiKey()) {
    r.fail = FallbackReason::NoApiKey;
    r.error = "no API key";
    return r;
  }
  if (WiFi.status() != WL_CONNECTED) {
    r.fail = FallbackReason::NoWifi;
    r.error = "wifi down";
    return r;
  }

  const String userTurn = buildUserTurn(state, event);
  String body;
  if (!buildRequestBody(userTurn, body)) {
    r.fail = FallbackReason::BadResponse;
    r.error = "request JSON overflow";
    return r;
  }

  WiFiClientSecure tls;
#ifdef ANTHROPIC_ROOT_CA_PEM
  // Production: verify api.anthropic.com against the pinned root CA.
  tls.setCACert(ANTHROPIC_ROOT_CA_PEM);
#else
  // DEVELOPMENT ONLY: encrypted but *unauthenticated* TLS (no MITM protection).
  // For production define ANTHROPIC_ROOT_CA_PEM in secrets.h (see
  // secrets.h.example) or attach the IDF certificate bundle with
  // tls.setCACertBundle(...) and remove this call.
  tls.setInsecure();
#endif
  tls.setHandshakeTimeout(CLAUDE_CONNECT_TIMEOUT_MS / 1000);

  HTTPClient http;
  http.setReuse(false);
  http.useHTTP10(true);  // no chunked transfer encoding -> simpler/faster parse
  http.setConnectTimeout(CLAUDE_CONNECT_TIMEOUT_MS);
  http.setTimeout(CLAUDE_HTTP_TIMEOUT_MS);

  const uint32_t t0 = millis();
  if (!http.begin(tls, CLAUDE_API_URL)) {
    r.fail = FallbackReason::HttpError;
    r.error = "http.begin failed";
    return r;
  }
  http.addHeader("x-api-key", apiKey_);
  http.addHeader("anthropic-version", CLAUDE_API_VERSION);
  http.addHeader("content-type", "application/json");
  const char* wanted[] = {"retry-after", "request-id"};
  http.collectHeaders(wanted, 2);

  log_d("POST %u bytes: %s", body.length(), body.c_str());
  const int code = http.POST(body);
  r.latency_ms = millis() - t0;
  r.http_status = code > 0 ? code : 0;

  if (code <= 0) {
    // Negative codes are HTTPClient transport errors (connect refused/timeout,
    // TLS handshake failure, read timeout ...).
    char tlsErr[96] = {0};
    int tlsCode = tls.lastError(tlsErr, sizeof(tlsErr));
    r.fail = FallbackReason::Timeout;
    r.error = String("transport: ") + HTTPClient::errorToString(code) +
              (tlsCode ? String(" / TLS ") + tlsCode + " " + tlsErr : String());
    http.end();
    return r;
  }

  const String resp = http.getString();
  const String requestId = http.header("request-id");
  const String retryAfter = http.header("retry-after");
  http.end();

  if (code != 200) {
    if (code == 429 || code == 529) {  // rate limited / overloaded
      r.fail = FallbackReason::RateLimited;
      r.retry_after_s = retryAfter.length() ? (uint32_t)retryAfter.toInt() : CLAUDE_DEFAULT_BACKOFF_S;
    } else {
      r.fail = FallbackReason::HttpError;
    }
    // Error envelope: {"type":"error","error":{"type":"...","message":"..."}}
    JsonDocument err(&gJsonAllocator);
    String msg;
    if (!deserializeJson(err, resp)) {
      msg = String(err["error"]["type"] | "") + ": " + String(err["error"]["message"] | "");
    } else {
      msg = resp.substring(0, 160);
    }
    if (code == 401) msg += "  -> check x-api-key";
    r.error = String("HTTP ") + code + " " + msg + " [" + requestId + "]";
    return r;
  }

  String assistantJson;
  if (!parseResponse(resp, r, assistantJson)) {
    r.fail = FallbackReason::BadResponse;
    log_w("raw response: %s", resp.c_str());
    return r;
  }

  r.ok = true;
  pushHistory(userTurn, assistantJson);
  return r;
}
