// -----------------------------------------------------------------------------
//  claude_client.h - minimal Anthropic Messages API client (raw HTTPS + JSON).
//  Blocking by design: only ever call it from the AI task on core 0.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

#include "pet_state.h"

struct ClaudeResult {
  bool ok = false;
  int http_status = 0;              // 0 = no HTTP response (connect/timeout)
  FallbackReason fail = FallbackReason::None;
  uint32_t retry_after_s = 0;       // from retry-after header on 429/529
  String error;                     // short diagnostic for the serial log

  // Parsed pet reaction (valid when ok == true)
  char reply[PET_REPLY_MAX + 1] = {0};
  Mood mood = Mood::Idle;
  int delta_hunger = 0;
  int delta_happiness = 0;
  int delta_energy = 0;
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
  // "sk-ant-…ABCD (108 chars)" - safe to print.
  String maskedKey() const;

  // Sends the current pet state + event, returns the parsed reaction.
  ClaudeResult ask(const PetState& state, PetEvent event);

  void clearHistory();

 private:
  String buildUserTurn(const PetState& s, PetEvent ev) const;
  bool buildRequestBody(const String& userTurn, String& out) const;
  bool parseResponse(const String& body, ClaudeResult& r, String& assistantJson) const;
  static bool parsePetJson(const String& text, ClaudeResult& r);
  static String stripCodeFences(const String& text);
  void pushHistory(const String& user, const String& assistant);

  String apiKey_;

  // Rolling memory of the last CLAUDE_HISTORY_TURNS exchanges (PSRAM-backed
  // Strings are small; each entry is ~120-250 bytes).
  struct Turn {
    String user;
    String assistant;
  };
  Turn* history_ = nullptr;
  uint8_t historyCount_ = 0;
  uint8_t historyHead_ = 0;  // index of the oldest entry
};
