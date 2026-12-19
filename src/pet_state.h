// -----------------------------------------------------------------------------
//  pet_state.h - pet model, thread-safe store, decay, growth, persistence and
//  the deterministic offline "brain" used whenever Claude is unavailable.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "config.h"

static constexpr size_t PET_REPLY_MAX = 90;      // characters (accented = 1)
static constexpr size_t PET_REPLY_BYTES = 140;   // UTF-8 buffer
static constexpr size_t PET_SAID_BYTES = 100;    // last transcribed sentence
static constexpr size_t PET_FACT_BYTES = FACT_MAX_CHARS * 2 + 1;
static constexpr size_t PET_NOTICE_BYTES = 112;
static constexpr size_t PET_ANSWER_BYTES = 300;   // answer to a question

enum class Mood : uint8_t { Idle = 0, Happy, Curious, Hungry, Sleepy, Alert, Count };

// Short animated scenes that override the mood for ACTIVITY_SCENE_MS.
// Trick scenes use PetState::trick (intents::Trick value).
enum class Activity : uint8_t { None = 0, Eat, Play, Walk, Bath, Talk, Trick, Vet, Welcome, Gift, Count };

// Interaction events consumed by the AI task.
enum class PetEvent : uint8_t {
  Feed = 0, Play, Pet, CheckIn, ButtonPress, Walk, Bath, Voice, Game, Pomodoro, Morning, Trick,
  Vet, Welcome, Gift, Count
};

// What the pet would like to do next (from Claude or the local rules).
enum class Wish : uint8_t { None = 0, Play, Walk, Food, Bath, Sleep, Vet, Count };

enum class Stage : uint8_t { Puppy = 0, Young, Adult, Champion };

enum class NoticeKind : uint8_t {
  None = 0,
  Info,   // text only (tap to dismiss)
  Bell,   // reminder with bell icon
  Ask,    // yes / no question tied to a Wish
  Reminder,  // assistant reminder: done / snooze 10 min (ref = item id)
  Alarm,     // kitchen timer finished
  Event,     // calendar event soon
  Phone,     // phone notification (webhook)
};

// Why the offline brain answered instead of Claude.
enum class FallbackReason : uint8_t {
  None = 0, NoWifi, NoApiKey, RateLimited, Timeout, HttpError, BadResponse, Night,
};

enum class NetStatus : uint8_t { Offline = 0, Connecting, Online, Backoff, SetupAp };

struct Notice {
  NoticeKind kind = NoticeKind::None;
  Wish wish = Wish::None;
  char text[PET_NOTICE_BYTES] = {0};
  uint16_t ref = 0;   // reminder id / timer slot
  uint32_t seq = 0;   // increments on every new notice
};

struct PetState {
  // Stats 0..100.  hunger: 0 = full, 100 = starving. Others: 100 = best.
  uint8_t hunger = 30;
  uint8_t happiness = 70;
  uint8_t energy = 80;
  uint8_t hygiene = 80;
  Mood mood = Mood::Idle;
  Activity activity = Activity::None;
  uint32_t activity_until_ms = 0;

  char last_reply[PET_REPLY_BYTES] = "Ciao! Sono qui :)";
  char last_said[PET_SAID_BYTES] = {0};   // what you told the pet (voice)
  uint32_t age_minutes = 0;
  uint32_t xp = 0;
  uint32_t last_walk_age = 0;             // age_minutes of the last walk
  uint16_t best_catch = 0;                // mini-game records
  uint16_t best_reflex_ms = 0;

  char facts[MAX_FACTS][PET_FACT_BYTES] = {};  // newest first
  uint8_t fact_count = 0;

  uint8_t bond = 40;              // 0..100: how attached Pepita is to you
  uint32_t last_seen = 0;         // epoch of the last interaction (0 = unknown)
  bool sick = false;
  uint16_t sick_minutes = 0;      // pet-minutes spent in bad shape
  uint32_t last_gift_day = 0;     // clk::dayNumber() of the last gift
  uint16_t tricks_done = 0;

  // Runtime-only (not persisted)
  bool asleep = false;
  bool thinking = false;          // Claude / STT request in flight
  NetStatus net = NetStatus::Offline;
  FallbackReason last_fallback = FallbackReason::None;
  Wish wish = Wish::None;
  Notice notice;
  Notice pending[4];              // notices waiting for the screen (highest priority first)
  uint8_t pending_count = 0;
  uint32_t reply_seq = 0;         // increments on every new reply
  uint32_t levelup_seq = 0;       // increments on every level-up
  uint32_t last_interaction_ms = 0;
  uint8_t trick = 0;              // intents::Trick of the current Trick scene
  char answer[PET_ANSWER_BYTES] = {0};  // long answer to a question (Claude)
  uint32_t answer_seq = 0;
  uint32_t briefing_seq = 0;      // morning briefing ready (UI opens the card)
};

// ---- Growth -------------------------------------------------------------------------
uint8_t levelForXp(uint32_t xp);
uint32_t xpForLevel(uint8_t level);         // XP needed to reach `level`
Stage stageForLevel(uint8_t level);
const char* stageName(Stage s, bool italian = true);
// Accessories unlock with the level: 0 none, 1 red collar, 2 blue bow tie,
// 3 green bandana, 4 beanie + sunglasses. 5..8 come from the shop: party hat,
// flower crown, red scarf, yellow raincoat.
constexpr uint8_t kAccessoryCount = 9;
constexpr uint8_t kFirstShopAccessory = 5;
uint8_t accessoryUnlockLevel(uint8_t accessory);
const char* accessoryName(uint8_t accessory);
uint8_t wellbeing(const PetState& s);       // 0..100, drives the 5 hearts

// ---- Strings -------------------------------------------------------------------------
const char* moodToString(Mood m);
Mood moodFromString(const char* s, Mood fallback = Mood::Idle);
const char* eventToString(PetEvent e);
const char* wishToString(Wish w);
Wish wishFromString(const char* s);
const char* fallbackToString(FallbackReason r);

// Copies `src` into `dst` keeping ASCII and Italian accented vowels (UTF-8),
// mapping typographic quotes/dashes to ASCII and dropping emoji/other code
// points. At most `maxChars` characters.
void sanitizeText(const char* src, char* dst, size_t dstSize, size_t maxChars);

class PetStore {
 public:
  bool begin();                       // creates mutex, loads NVS
  PetState snapshot();                // thread-safe copy

  template <typename F>
  void modify(F&& fn) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    fn(state_);
    dirty_ = true;
    xSemaphoreGive(mutex_);
  }

  // Applies deltas (clamped), mood, reply, scene and XP in one locked step.
  void applyReaction(int dHunger, int dHappiness, int dEnergy, int dHygiene, Mood mood,
                     const char* reply, Activity scene, uint32_t xpGain);

  // Deterministic local reaction for `ev` (offline fallback / at night).
  void applyOfflineReaction(PetEvent ev, FallbackReason why, int value = 0);

  // Stores a new fact about the human (dedup, newest first, max MAX_FACTS).
  void remember(const char* fact);
  void forgetFacts();

  void notify(NoticeKind kind, Wish wish, const char* text, uint16_t ref = 0);
  void setAnswer(const char* text);
  // Care actions strengthen the bond; long absences weaken it.
  void addBond(int delta);
  void markSeen(uint32_t epoch);
  void cure();
  void clearNotice();
  void setWish(Wish w);

  // Game clock; call from the game loop. `night` slows decay and sleeps.
  bool tick(uint32_t nowMs, bool night);

  // Persist to NVS if dirty and PERSIST_INTERVAL_MS elapsed (or force).
  bool saveIfDue(uint32_t nowMs, bool force = false);

  void resetToDefaults();

  // XP for actions decided locally (games, pomodoro, reminders).
  void addXp(uint32_t xp);

 private:
  static Mood deriveMood(const PetState& s);
  void addXpLocked(PetState& s, uint32_t xp);
  void loadFromNvs();

  PetState state_;
  SemaphoreHandle_t mutex_ = nullptr;
  bool dirty_ = false;
  uint32_t lastTickMs_ = 0;
  uint32_t lastSaveMs_ = 0;
  uint8_t minuteCounter_ = 0;
};

extern PetStore gPet;
