// -----------------------------------------------------------------------------
//  pet_state.h - pet model, thread-safe store, decay, persistence and the
//  deterministic offline "brain" used whenever Claude is unavailable.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

static constexpr size_t PET_REPLY_MAX = 90;

enum class Mood : uint8_t { Idle = 0, Happy, Curious, Hungry, Sleepy, Alert, Count };

// Interaction events consumed by the AI task.
enum class PetEvent : uint8_t { Feed = 0, Play, Pet, CheckIn, ButtonPress, Count };

// Why the offline brain answered instead of Claude.
enum class FallbackReason : uint8_t {
  None = 0,
  NoWifi,
  NoApiKey,
  RateLimited,   // HTTP 429/529 or local min-interval throttle
  Timeout,       // connect/read timeout
  HttpError,     // other 4xx / 5xx
  BadResponse,   // unparsable / refusal / truncated
};

enum class NetStatus : uint8_t { Offline = 0, Connecting, Online, Backoff };

struct PetState {
  // Stats, all 0..100.  hunger: 0 = full, 100 = starving.
  uint8_t hunger = 30;
  uint8_t happiness = 70;
  uint8_t energy = 80;
  Mood mood = Mood::Idle;
  char last_reply[PET_REPLY_MAX + 1] = "Ciao! Sono qui :)";
  uint32_t age_minutes = 0;

  // Runtime-only (not persisted)
  bool thinking = false;          // Claude request in flight
  NetStatus net = NetStatus::Offline;
  FallbackReason last_fallback = FallbackReason::None;
  uint32_t reply_seq = 0;         // increments on every new reply (UI anim)
  uint32_t last_interaction_ms = 0;
};

const char* moodToString(Mood m);
Mood moodFromString(const char* s, Mood fallback = Mood::Idle);
const char* eventToString(PetEvent e);
const char* fallbackToString(FallbackReason r);

// Copy `src` into the reply buffer: transliterates common accented letters to
// ASCII (the bitmap fonts are ASCII), drops other non-ASCII bytes and limits to
// PET_REPLY_MAX characters.
void sanitizeReply(const char* src, char* dst, size_t dstSize);

class PetStore {
 public:
  bool begin();                       // creates mutex, loads NVS
  PetState snapshot();                // thread-safe copy

  // Run `fn(PetState&)` under the lock; marks state dirty.
  template <typename F>
  void modify(F&& fn) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    fn(state_);
    dirty_ = true;
    xSemaphoreGive(mutex_);
  }

  // Applies AI/offline deltas (clamped) + mood + reply in one locked step.
  void applyReaction(int dHunger, int dHappiness, int dEnergy, Mood mood, const char* reply);

  // Deterministic local reaction for `ev` (used as offline fallback).
  void applyOfflineReaction(PetEvent ev, FallbackReason why);

  // Game clock; call often from the game loop. Returns true when a minute ticked.
  bool tick(uint32_t nowMs);

  // Persist to NVS if dirty and PERSIST_INTERVAL_MS elapsed (or force).
  // Call from the AI task (core 0) so flash writes never stall rendering.
  bool saveIfDue(uint32_t nowMs, bool force = false);

  void resetToDefaults();

 private:
  static Mood deriveMood(const PetState& s);
  void loadFromNvs();

  PetState state_;
  SemaphoreHandle_t mutex_ = nullptr;
  bool dirty_ = false;
  uint32_t lastTickMs_ = 0;
  uint32_t lastSaveMs_ = 0;
};

extern PetStore gPet;
