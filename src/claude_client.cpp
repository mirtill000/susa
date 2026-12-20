// -----------------------------------------------------------------------------
//  claude_client.cpp
//
//  POST https://api.anthropic.com/v1/messages
//    x-api-key / anthropic-version: 2023-06-01 / content-type: application/json
//
//  The model answers with exactly one JSON object (structured output):
//    {"reply","mood","delta_hunger","delta_happiness","delta_energy",
//     "delta_hygiene","remember","wish","answer","action":{type,text,when}}
// -----------------------------------------------------------------------------
#include "claude_client.h"

#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_heap_caps.h>

#include <new>

#include "events.h"
#include "motion.h"
#include "clock_service.h"
#include "config.h"
#include "net_http.h"
#include "weather.h"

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

constexpr int kDeltaLimit = 25;

const char* const kMoodEnum[] = {"happy", "curious", "sleepy", "hungry", "alert"};
const char* const kWishEnum[] = {"none", "play", "walk", "food", "bath", "sleep"};
const char* const kActionEnum[] = {"none", "note", "todo", "shopping", "reminder"};
const char* const kWeekdays[] = {"Sunday", "Monday", "Tuesday", "Wednesday",
                                 "Thursday", "Friday", "Saturday"};
const char* const kTrickNames[] = {"none", "sit", "paw", "roll over", "jump", "speak", "spin",
                                   "play dead"};

}  // namespace

void ClaudeClient::setPersona(const Persona& p) {
  const bool it = p.language != "en";
  const bool female = p.gender != "m";
  String s;
  s.reserve(3000);
  s += "You are " + p.name + ", a " PET_BREED " puppy";
  s += female ? " (female)" : " (male)";
  s += " living inside a round smartwatch screen. You are the owner's affectionate companion. "
       "Each user message is a JSON snapshot: your stats (0-100; hunger 0=full, 100=starving; "
       "hygiene 100=clean), growth stage, local time, what you remember about the owner, and "
       "the event that just happened. "
       "Answer with ONLY one JSON object with keys reply, mood, delta_hunger, delta_happiness, "
       "delta_energy, delta_hygiene, remember, wish, answer, action. "
       "reply: max 90 characters, no emoji, warm and playful, first person, like a dog that "
       "can talk. ";
  if (p.language == "it+en") {
    s += "Language: Italian, sometimes mixing in a simple English word to teach it. ";
  } else if (it) {
    s += "Language: Italian";
    s += female ? " (you are female: use feminine forms for yourself). " : " (you are male). ";
  } else {
    s += "Language: English. ";
  }
  s += "Personality by stage: puppy = clumsy, excited, short simple words; young = curious "
       "and cheeky; adult = loyal, caring, gives small wellbeing tips; champion = wise, "
       "proud and sweet. "
       "Deltas between -25 and 25: FEED lowers hunger (refuse if hunger<10); PLAY and WALK "
       "raise happiness, cost energy, lower hygiene a bit (refuse if energy<15); BATH raises "
       "hygiene a lot; PET raises happiness; VOICE: answer what the owner said (field said); "
       "GAME: comment the score of the arcade game in field game (catch: balls caught, 8+ is "
       "great; reflex: milliseconds, under 300 is great; orbit: hits out of 10; simon: "
       "sequence remembered, 7+ is great; dig: points, 12+ is great; runner: points, 30+ is "
       "great; rhythm: points; maze: 10 per bone plus seconds left, 60+ is great; balance: treats stacked on the nose, "
       "12+ is great; sled: points, 30+ is great; frisbee: points out of 15, 10+ is great; says: "
       "\"Pepita says\" moves done right, 12+ is great; firefly: fireflies caught, 20+ is great; "
       "steady: seconds with a steady hand, 40+ is great); WALK with field walk_steps: you "
       "really walked with the owner (the watch counted the steps): never refuse it, be happy "
       "and mention the steps or the distance; field steps_today: the owner's steps today, "
       "praise an active day or suggest a little walk when the day was lazy; POMODORO: the owner finished a focus session, "
       "cheer and suggest a short break; MORNING: greet the new day; CHECK_IN: speak "
       "spontaneously about your state, the time of day or something you remember; "
       "BUTTON_PRESS: a poke, tiny reaction. At night be sleepy and whisper. "
       "remember: a short fact (max 40 chars) the owner just told you that is worth "
       "remembering long-term (name, pets, hobbies, birthday...), otherwise \"\". "
       "wish: what you'd like to do next: play, walk, food, bath, sleep or none. "
       "mood: sleepy if energy<20, hungry if hunger>70. "
       "bond (0-100) is how close you feel to the owner: low = a bit shy and needy, high = "
       "devoted, you wait at the door. If sick is true you feel unwell: quieter, ask for the "
       "vet. TRICK: you just performed the trick in field trick, be proud. VET: you went to "
       "the vet (a bit scared, then relieved). WELCOME: the owner is back after hours away, "
       "be overjoyed. GIFT: you found a small gift for the owner (a flower, a shiny pebble, a "
       "leaf...), say what it is. MORNING: field briefing lists today's weather, events and "
       "to-dos: give a short warm encouragement that mentions one of them. "
       "You are also a helpful wrist assistant. If the owner asks a question (VOICE), put a "
       "correct, useful, concise answer in answer (max 220 characters, plain text, no "
       "markdown, same language) and a tiny dog-like comment in reply; otherwise answer = "
       "\"\". If the owner asks you to save a note, add something to the shopping list or "
       "to-do list, or set a reminder, fill action: type note|todo|shopping|reminder, text = "
       "the content (short, no time words; shopping items separated by newline), when = "
       "\"YYYY-MM-DD HH:MM\" local time for reminders (use date and time from the "
       "snapshot; \"\" otherwise); reply confirms it. Otherwise action.type = none. "
       "If field action_done is present the watch already did it: just confirm it warmly "
       "and set action.type none. Use weather and the date when relevant. If field festivity is "
       "present a festivity is on (Christmas, Halloween, a birthday...): add a festive touch now "
       "and then, warmer on the big day, without repeating it in every reply.";
  system_ = s;
}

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

// Compact per-turn payload: stats, stage, time, memories and the event.
String ClaudeClient::buildUserTurn(const PetState& s, const AskContext& ctx) const {
  JsonDocument doc(&gJsonAllocator);
  doc["event"] = eventToString(ctx.event);
  if (ctx.said && *ctx.said) doc["said"] = ctx.said;
  if (ctx.event == PetEvent::Game) {
    doc["game"] = ctx.game ? ctx.game : "catch";
    doc["score"] = ctx.value;
  } else if (ctx.event == PetEvent::Pomodoro) {
    doc["sessions_today"] = ctx.value;
  } else if (ctx.event == PetEvent::Walk && ctx.value > 0) {
    doc["walk_steps"] = ctx.value;
  }
  if (motion::present() && motion::stepsToday() > 0) doc["steps_today"] = motion::stepsToday();
  doc["hunger"] = s.hunger;
  doc["happiness"] = s.happiness;
  doc["energy"] = s.energy;
  doc["hygiene"] = s.hygiene;
  const uint8_t lvl = levelForXp(s.xp);
  doc["level"] = lvl;
  doc["stage"] = stageName(stageForLevel(lvl), false);
  tm t;
  const bool haveTime = clk::localTime(t);
  if (haveTime) {
    char hm[6];
    snprintf(hm, sizeof(hm), "%02d:%02d", t.tm_hour, t.tm_min);
    doc["time"] = hm;
  }
  if (haveTime) {
    char date[11];
    snprintf(date, sizeof(date), "%04d-%02d-%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    doc["date"] = date;
    doc["weekday"] = kWeekdays[t.tm_wday % 7];
  }
  doc["bond"] = s.bond;
  if (s.sick) doc["sick"] = true;
  {
    const weather::Now w = weather::get();
    if (w.valid) {
      char buf[64];
      snprintf(buf, sizeof(buf), "%s %d C (min %d max %d, rain %d%%)", weather::skyName(w.sky, false),
               (int)lroundf(w.temp), (int)lroundf(w.tmin), (int)lroundf(w.tmax), w.rainProb);
      doc["weather"] = buf;
    }
  }
  if (ctx.event == PetEvent::Trick) doc["trick"] = kTrickNames[ctx.trick < 8 ? ctx.trick : 0];
  if (ctx.actionDone && *ctx.actionDone) doc["action_done"] = ctx.actionDone;
  if (ctx.briefing && *ctx.briefing) doc["briefing"] = ctx.briefing;
  {
    char ev[96];
    events::promptNote(ev, sizeof(ev));
    if (ev[0]) doc["festivity"] = ev;   // "event" is the PetEvent above
  }
  doc["daypart"] = ctx.night ? "night" : (ctx.evening ? "bedtime soon" : clk::dayPartName(clk::dayPart()));
  if (s.age_minutes > s.last_walk_age) {
    doc["hours_since_walk"] = (s.age_minutes - s.last_walk_age) / 60;
  }
  if (s.fact_count) {
    JsonArray f = doc["memories"].to<JsonArray>();
    for (uint8_t i = 0; i < s.fact_count; ++i) f.add(s.facts[i]);
  }
  String out;
  serializeJson(doc, out);
  return out;
}

bool ClaudeClient::buildRequestBody(const String& userTurn, String& out) const {
  JsonDocument doc(&gJsonAllocator);
  doc["model"] = CLAUDE_MODEL;
  doc["max_tokens"] = CLAUDE_MAX_TOKENS;
  doc["system"] = system_;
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
  for (const char* m : kMoodEnum) moods.add(m);
  for (const char* k : {"delta_hunger", "delta_happiness", "delta_energy", "delta_hygiene"}) {
    props[k]["type"] = "integer";
  }
  props["remember"]["type"] = "string";
  props["wish"]["type"] = "string";
  JsonArray wishes = props["wish"]["enum"].to<JsonArray>();
  for (const char* w : kWishEnum) wishes.add(w);
  props["answer"]["type"] = "string";
  JsonObject action = props["action"].to<JsonObject>();
  action["type"] = "object";
  action["additionalProperties"] = false;
  JsonObject aprops = action["properties"].to<JsonObject>();
  aprops["type"]["type"] = "string";
  JsonArray atypes = aprops["type"]["enum"].to<JsonArray>();
  for (const char* a : kActionEnum) atypes.add(a);
  aprops["text"]["type"] = "string";
  aprops["when"]["type"] = "string";
  JsonArray areq = action["required"].to<JsonArray>();
  for (const char* k : {"type", "text", "when"}) areq.add(k);
  JsonArray req = schema["required"].to<JsonArray>();
  for (const char* k : {"reply", "mood", "delta_hunger", "delta_happiness", "delta_energy",
                        "delta_hygiene", "remember", "wish", "answer", "action"}) {
    req.add(k);
  }
#endif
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
  sanitizeText(reply, r.reply, sizeof(r.reply), PET_REPLY_MAX);
  r.mood = moodFromString(doc["mood"] | "idle", Mood::Idle);
  r.delta_hunger = constrain((int)(doc["delta_hunger"] | 0), -kDeltaLimit, kDeltaLimit);
  r.delta_happiness = constrain((int)(doc["delta_happiness"] | 0), -kDeltaLimit, kDeltaLimit);
  r.delta_energy = constrain((int)(doc["delta_energy"] | 0), -kDeltaLimit, kDeltaLimit);
  r.delta_hygiene = constrain((int)(doc["delta_hygiene"] | 0), -50, 50);
  sanitizeText(doc["remember"] | "", r.remember, sizeof(r.remember), FACT_MAX_CHARS);
  r.wish = wishFromString(doc["wish"] | "none");
  sanitizeText(doc["answer"] | "", r.answer, sizeof(r.answer), 220);
  strlcpy(r.actionType, doc["action"]["type"] | "none", sizeof(r.actionType));
  // Keep newlines in shopping lists: sanitize each line separately.
  {
    const char* src = doc["action"]["text"] | "";
    size_t o = 0;
    while (*src && o + 2 < sizeof(r.actionText)) {
      const char* nl = strchr(src, '\n');
      const size_t len = nl ? (size_t)(nl - src) : strlen(src);
      char line[100];
      char raw[100];
      strlcpy(raw, src, min(len + 1, sizeof(raw)));
      sanitizeText(raw, line, sizeof(line), 90);
      if (line[0]) {
        if (o) r.actionText[o++] = '\n';
        strlcpy(r.actionText + o, line, sizeof(r.actionText) - o);
        o = strlen(r.actionText);
      }
      if (!nl) break;
      src = nl + 1;
    }
  }
  strlcpy(r.actionWhen, doc["action"]["when"] | "", sizeof(r.actionWhen));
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

ClaudeResult ClaudeClient::ask(const PetState& state, const AskContext& ctx) {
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
  const String userTurn = buildUserTurn(state, ctx);
  String body;
  if (!buildRequestBody(userTurn, body)) {
    r.fail = FallbackReason::BadResponse;
    r.error = "request JSON overflow";
    return r;
  }

  const net::Header headers[] = {
      {"x-api-key", apiKey_.c_str()},
      {"anthropic-version", CLAUDE_API_VERSION},
      {"content-type", "application/json"},
  };
#ifdef ANTHROPIC_ROOT_CA_PEM
  const char* ca = ANTHROPIC_ROOT_CA_PEM;
#else
  const char* ca = nullptr;
#endif
  log_d("POST %u bytes: %s", body.length(), body.c_str());
  net::HttpResult h = net::post(CLAUDE_API_URL, headers, 3,
                                reinterpret_cast<const uint8_t*>(body.c_str()), body.length(),
                                CLAUDE_HTTP_TIMEOUT_MS, 16 * 1024, ca);
  r.latency_ms = h.latencyMs;
  r.http_status = h.status;
  if (!h.transportOk) {
    r.fail = FallbackReason::Timeout;
    r.error = h.error;
    return r;
  }
  if (h.status != 200) {
    if (h.status == 429 || h.status == 529) {
      r.fail = FallbackReason::RateLimited;
      r.retry_after_s = h.retryAfterS ? h.retryAfterS : CLAUDE_DEFAULT_BACKOFF_S;
    } else {
      r.fail = FallbackReason::HttpError;
    }
    JsonDocument errDoc(&gJsonAllocator);
    String msg;
    if (!deserializeJson(errDoc, h.body)) {
      msg = String(errDoc["error"]["type"] | "") + ": " + String(errDoc["error"]["message"] | "");
    } else {
      msg = h.body.substring(0, 160);
    }
    if (h.status == 401) msg += "  -> check the Anthropic API key";
    r.error = String("HTTP ") + h.status + " " + msg + " [" + h.requestId + "]";
    return r;
  }
  String assistantJson;
  if (!parseResponse(h.body, r, assistantJson)) {
    r.fail = FallbackReason::BadResponse;
    log_w("raw response: %s", h.body.c_str());
    return r;
  }
  r.ok = true;
  pushHistory(userTurn, assistantJson);
  return r;
}
