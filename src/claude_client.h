// -----------------------------------------------------------------------------
//  claude_client.h - minimal Anthropic Messages API client (HTTPS + JSON).
//  Blocking by design: only ever call it from the AI task on core 0.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

#include "pet_state.h"

// Everything the pet should know about the moment besides its stats.
struct AskContext {
  PetEvent event = PetEvent::CheckIn;
  const char* said = nullptr;      // transcript (VOICE)
  const char* game = nullptr;      // "catch" | "reflex" (GAME)
  int value = 0;                   // game score / reflex ms / pomodoro count
  bool night = false;
  bool evening = false;
  uint8_t trick = 0;               // intents::Trick (TRICK)
  const char* actionDone = nullptr;  // what the watch just did ("reminder 18:00: ...")
  const char* briefing = nullptr;    // morning briefing facts (MORNING)
};

// Per-call persona; rebuilt only when the settings change.
struct Persona {
  String name;
  String gender;    // "f" | "m"
  String language;  // "it" | "en" | "it+en"
};

struct ClaudeResult {
  bool ok = false;
  int http_status = 0;
  FallbackReason fail = FallbackReason::None;
  uint32_t retry_after_s = 0;
  String error;

  char reply[PET_REPLY_BYTES] = {0};
  Mood mood = Mood::Idle;
  int delta_hunger = 0;
  int delta_happiness = 0;
  int delta_energy = 0;
  int delta_hygiene = 0;
  char remember[PET_FACT_BYTES] = {0};
  Wish wish = Wish::None;
  // Long answer to a question (shown in its own scrollable view), "" if none.
  char answer[PET_ANSWER_BYTES] = {0};
  // Assistant action requested by the owner: none|note|todo|shopping|reminder
  char actionType[12] = {0};
  char actionText[100] = {0};
  char actionWhen[20] = {0};     // "YYYY-MM-DD HH:MM" (reminder)
  uint32_t latency_ms = 0;
  uint32_t input_tokens = 0;
  uint32_t output_tokens = 0;
};

class ClaudeClient {
 public:
  ClaudeClient();
  ~ClaudeClient();

  void setApiKey(const String& key) { apiKey_ = key; }
  bool hasApiKey() const { return apiKey_.length() > 20; }
  void setPersona(const Persona& p);

  ClaudeResult ask(const PetState& state, const AskContext& ctx);
  void clearHistory();

 private:
  String buildUserTurn(const PetState& s, const AskContext& ctx) const;
  bool buildRequestBody(const String& userTurn, String& out) const;
  bool parseResponse(const String& body, ClaudeResult& r, String& assistantJson) const;
  static bool parsePetJson(const String& text, ClaudeResult& r);
  static String stripCodeFences(const String& text);
  void pushHistory(const String& user, const String& assistant);

  String apiKey_;
  String system_;

  struct Turn {
    String user;
    String assistant;
  };
  Turn* history_ = nullptr;
  uint8_t historyCount_ = 0;
  uint8_t historyHead_ = 0;
};
