// -----------------------------------------------------------------------------
//  pet_state.cpp
// -----------------------------------------------------------------------------
#include "pet_state.h"

#include <Preferences.h>

#include "config.h"

PetStore gPet;

namespace {

constexpr const char* kNvsNamespace = "pet";
constexpr uint8_t kSchemaVersion = 1;
// AI-chosen mood is kept this long after an interaction before the game loop
// goes back to the stat-derived mood.
constexpr uint32_t kMoodHoldMs = 180000UL;

const char* const kMoodNames[] = {"idle", "happy", "curious", "hungry", "sleepy", "alert"};
const char* const kEventNames[] = {"FEED", "PLAY", "PET", "CHECK_IN", "BUTTON_PRESS"};

uint8_t clampStat(int v) { return (uint8_t)constrain(v, 0, 100); }

// ---- Offline reply banks (ASCII only, <= 90 chars) ---------------------------
const char* const kFeedReplies[] = {
    "Gnam gnam! Delizioso, grazie!",
    "Yum! My tummy is happy now.",
    "Che buono! Ne vorrei ancora... forse.",
    "Crunch crunch! Best snack ever.",
};
const char* const kFeedFullReplies[] = {
    "Sono pieno! Magari piu tardi :)",
    "No more, I'm stuffed!",
};
const char* const kPlayReplies[] = {
    "Evviva! Giochiamo ancora!",
    "Wheee! That was fun!",
    "Ti ho preso! Tocca a te!",
    "Again, again, again!",
};
const char* const kPlayTiredReplies[] = {
    "Troppo stanco... facciamo un pisolino?",
    "Zzz... too sleepy to play now.",
};
const char* const kPetReplies[] = {
    "Purr... che coccole!",
    "Aww, I love head pats.",
    "Ancora, ancora! Mi piace!",
    "You're my favourite human.",
};
const char* const kCheckInReplies[] = {
    "Tutto ok qui. Ti penso!",
    "Just chilling in my little circle.",
    "Hai un minuto per me?",
    "I counted the pixels. Still 466!",
};
const char* const kHungryCheckIn[] = {
    "Ho fame... un biscottino?",
    "My tummy is rumbling!",
};
const char* const kSleepyCheckIn[] = {
    "Sbadiglio... che sonno.",
    "Low battery... I mean, sleepy.",
};
const char* const kPokeReplies[] = {
    "Ehi! Mi hai chiamato?",
    "Boop! Hello there.",
    "Si? Dimmi tutto!",
};

template <size_t N>
const char* pick(const char* const (&bank)[N], uint32_t salt) {
  return bank[salt % N];
}

}  // namespace

// ---- String helpers ------------------------------------------------------------
const char* moodToString(Mood m) {
  uint8_t i = (uint8_t)m;
  return i < (uint8_t)Mood::Count ? kMoodNames[i] : "idle";
}

Mood moodFromString(const char* s, Mood fallback) {
  if (!s) return fallback;
  for (uint8_t i = 0; i < (uint8_t)Mood::Count; ++i) {
    if (strcasecmp(s, kMoodNames[i]) == 0) return (Mood)i;
  }
  return fallback;
}

const char* eventToString(PetEvent e) {
  uint8_t i = (uint8_t)e;
  return i < (uint8_t)PetEvent::Count ? kEventNames[i] : "UNKNOWN";
}

const char* fallbackToString(FallbackReason r) {
  switch (r) {
    case FallbackReason::None: return "none";
    case FallbackReason::NoWifi: return "no-wifi";
    case FallbackReason::NoApiKey: return "no-api-key";
    case FallbackReason::RateLimited: return "rate-limited";
    case FallbackReason::Timeout: return "timeout";
    case FallbackReason::HttpError: return "http-error";
    case FallbackReason::BadResponse: return "bad-response";
  }
  return "?";
}

void sanitizeReply(const char* src, char* dst, size_t dstSize) {
  if (!dst || dstSize == 0) return;
  size_t limit = min(dstSize - 1, PET_REPLY_MAX);
  size_t o = 0;
  const uint8_t* p = (const uint8_t*)(src ? src : "");
  while (*p && o < limit) {
    uint8_t c = *p;
    if (c < 0x80) {
      dst[o++] = (c == '\n' || c == '\r' || c == '\t') ? ' ' : (char)c;
      ++p;
      continue;
    }
    // Two-byte UTF-8 Latin-1 range (C3 xx): map accented vowels to ASCII.
    if (c == 0xC3 && p[1]) {
      uint8_t d = p[1] | 0x20;  // fold upper-case (C3 80..9F) onto lower (C3 A0..BF)
      char r = 0;
      if (d >= 0xA0 && d <= 0xA5) r = 'a';
      else if (d >= 0xA8 && d <= 0xAB) r = 'e';
      else if (d >= 0xAC && d <= 0xAF) r = 'i';
      else if (d >= 0xB2 && d <= 0xB6) r = 'o';
      else if (d >= 0xB9 && d <= 0xBC) r = 'u';
      else if (d == 0xA7) r = 'c';
      else if (d == 0xB1) r = 'n';
      if (r) {
        if (p[1] < 0xA0) r = (char)toupper(r);  // original was upper case
        dst[o++] = r;
        // Italian convention: final accented vowel -> add apostrophe (perche')
        if (o < limit && (p[2] == 0 || p[2] == ' ' || ispunct(p[2]))) dst[o++] = '\'';
      }
      p += 2;
      continue;
    }
    // Typographic quotes / dashes (E2 80 xx) -> ASCII equivalents.
    if (c == 0xE2 && p[1] == 0x80 && p[2]) {
      uint8_t d = p[2];
      char r = 0;
      if (d == 0x98 || d == 0x99) r = '\'';
      else if (d == 0x9C || d == 0x9D) r = '"';
      else if (d == 0x93 || d == 0x94) r = '-';
      else if (d == 0xA6) r = '.';
      if (r) dst[o++] = r;
      p += 3;
      continue;
    }
    // Any other multi-byte sequence (emoji, ...): skip the whole code point.
    ++p;
    while ((*p & 0xC0) == 0x80) ++p;
  }
  dst[o] = '\0';
}

// ---- PetStore ------------------------------------------------------------------------
bool PetStore::begin() {
  mutex_ = xSemaphoreCreateMutex();
  if (!mutex_) return false;
  loadFromNvs();
  lastTickMs_ = millis();
  lastSaveMs_ = millis();
  return true;
}

PetState PetStore::snapshot() {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  PetState copy = state_;
  xSemaphoreGive(mutex_);
  return copy;
}

void PetStore::applyReaction(int dHunger, int dHappiness, int dEnergy, Mood mood,
                             const char* reply) {
  modify([&](PetState& s) {
    s.hunger = clampStat((int)s.hunger + dHunger);
    s.happiness = clampStat((int)s.happiness + dHappiness);
    s.energy = clampStat((int)s.energy + dEnergy);
    s.mood = mood;
    if (reply && *reply) sanitizeReply(reply, s.last_reply, sizeof(s.last_reply));
    s.reply_seq++;
    s.last_interaction_ms = millis();
  });
}

void PetStore::applyOfflineReaction(PetEvent ev, FallbackReason why) {
  PetState s = snapshot();
  const uint32_t salt = s.age_minutes + s.reply_seq * 7u;  // deterministic variety
  int dh = 0, dha = 0, de = 0;
  Mood mood = Mood::Idle;
  const char* reply = nullptr;

  switch (ev) {
    case PetEvent::Feed:
      if (s.hunger < 10) {
        dha = -3; mood = Mood::Curious; reply = pick(kFeedFullReplies, salt);
      } else {
        dh = -25; dha = +5; de = +5; mood = Mood::Happy; reply = pick(kFeedReplies, salt);
      }
      break;
    case PetEvent::Play:
      if (s.energy < 15) {
        dha = -2; mood = Mood::Sleepy; reply = pick(kPlayTiredReplies, salt);
      } else {
        dh = +5; dha = +15; de = -10; mood = Mood::Happy; reply = pick(kPlayReplies, salt);
      }
      break;
    case PetEvent::Pet:
      dha = +8; mood = Mood::Happy; reply = pick(kPetReplies, salt);
      break;
    case PetEvent::CheckIn:
      mood = deriveMood(s);
      if (mood == Mood::Hungry) reply = pick(kHungryCheckIn, salt);
      else if (mood == Mood::Sleepy) reply = pick(kSleepyCheckIn, salt);
      else reply = pick(kCheckInReplies, salt);
      break;
    case PetEvent::ButtonPress:
    default:
      dha = +2; mood = Mood::Curious; reply = pick(kPokeReplies, salt);
      break;
  }

  applyReaction(dh, dha, de, mood, reply);
  modify([&](PetState& st) { st.last_fallback = why; });
  log_i("offline reaction %s (%s): %s", eventToString(ev), fallbackToString(why), reply);
}

Mood PetStore::deriveMood(const PetState& s) {
  if (s.energy < LOW_STAT_THRESHOLD) return Mood::Sleepy;
  if (s.hunger > 100 - LOW_STAT_THRESHOLD - 10) return Mood::Hungry;
  if (s.happiness < LOW_STAT_THRESHOLD + 5) return Mood::Alert;  // needs attention
  if (s.happiness > 75) return Mood::Happy;
  return Mood::Idle;
}

bool PetStore::tick(uint32_t nowMs) {
  if (nowMs - lastTickMs_ < DECAY_INTERVAL_MS) return false;
  lastTickMs_ += DECAY_INTERVAL_MS;
  modify([&](PetState& s) {
    s.age_minutes++;
    s.hunger = clampStat((int)s.hunger + DECAY_HUNGER);
    s.happiness = clampStat((int)s.happiness - DECAY_HAPPINESS);
    const bool idleLong = (nowMs - s.last_interaction_ms) > kMoodHoldMs;
    if (s.mood == Mood::Sleepy && idleLong) {
      s.energy = clampStat((int)s.energy + SLEEP_ENERGY_REGEN);  // napping
    } else {
      s.energy = clampStat((int)s.energy - DECAY_ENERGY);
    }
    if (idleLong && !s.thinking) {
      // Stay asleep until fully rested, otherwise follow the stats.
      if (!(s.mood == Mood::Sleepy && s.energy < 90)) s.mood = deriveMood(s);
    }
  });
  return true;
}

bool PetStore::saveIfDue(uint32_t nowMs, bool force) {
  if (!force && (!dirty_ || nowMs - lastSaveMs_ < PERSIST_INTERVAL_MS)) return false;
  // Copy + clear the dirty flag atomically so a concurrent modify() is not lost.
  xSemaphoreTake(mutex_, portMAX_DELAY);
  PetState s = state_;
  dirty_ = false;
  xSemaphoreGive(mutex_);
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    log_e("NVS open failed");
    modify([](PetState&) {});  // keep it dirty, retry next time
    return false;
  }
  prefs.putUChar("ver", kSchemaVersion);
  prefs.putUChar("hun", s.hunger);
  prefs.putUChar("hap", s.happiness);
  prefs.putUChar("ene", s.energy);
  prefs.putUChar("mood", (uint8_t)s.mood);
  prefs.putULong("age", s.age_minutes);
  prefs.putString("rep", s.last_reply);
  prefs.end();
  lastSaveMs_ = nowMs;
  log_i("pet state saved (age %lu min)", (unsigned long)s.age_minutes);
  return true;
}

void PetStore::loadFromNvs() {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, true)) return;  // first boot: namespace absent
  if (prefs.getUChar("ver", 0) == kSchemaVersion) {
    state_.hunger = clampStat(prefs.getUChar("hun", state_.hunger));
    state_.happiness = clampStat(prefs.getUChar("hap", state_.happiness));
    state_.energy = clampStat(prefs.getUChar("ene", state_.energy));
    uint8_t m = prefs.getUChar("mood", 0);
    state_.mood = m < (uint8_t)Mood::Count ? (Mood)m : Mood::Idle;
    state_.age_minutes = prefs.getULong("age", 0);
    String rep = prefs.getString("rep", state_.last_reply);
    sanitizeReply(rep.c_str(), state_.last_reply, sizeof(state_.last_reply));
  }
  prefs.end();
}

void PetStore::resetToDefaults() {
  modify([](PetState& s) {
    PetState fresh;
    fresh.net = s.net;
    s = fresh;
  });
  saveIfDue(millis(), true);
}
