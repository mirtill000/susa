// -----------------------------------------------------------------------------
//  pet_state.cpp
// -----------------------------------------------------------------------------
#include "pet_state.h"

#include <Preferences.h>
#include <math.h>

#include "settings.h"

PetStore gPet;

namespace {

constexpr const char* kNvsNamespace = "pet";
constexpr uint8_t kSchemaVersion = 3;
constexpr uint32_t kMoodHoldMs = 180000UL;  // AI mood kept 3 min after a reply

const char* const kMoodNames[] = {"idle", "happy", "curious", "hungry", "sleepy", "alert"};
const char* const kEventNames[] = {"FEED", "PLAY", "PET", "CHECK_IN", "BUTTON_PRESS", "WALK",
                                   "BATH", "VOICE", "GAME", "POMODORO", "MORNING", "TRICK",
                                   "VET", "WELCOME", "GIFT"};
const char* const kWishNames[] = {"none", "play", "walk", "food", "bath", "sleep", "vet"};

uint8_t clampStat(int v) { return (uint8_t)constrain(v, 0, 100); }

// ---- Offline reply banks: {italian, english} ------------------------------------
struct Line {
  const char* it;
  const char* en;
};
const Line kFeed[] = {{"Gnam gnam! Che buono, grazie!", "Yum! My tummy is happy now."},
                      {"Crocchette! Il mio piatto preferito!", "Crunch crunch! Best snack ever."},
                      {"Mmm... ancora un bocconcino?", "Delicious! One more bite?"}};
const Line kFeedFull[] = {{"Pancia piena! Magari più tardi :)", "I'm stuffed! Maybe later :)"}};
const Line kPlay[] = {{"Evviva! Lanciala ancora!", "Wheee! Throw it again!"},
                      {"Presa! Che velocità!", "Got it! I'm super fast!"},
                      {"Ancora, ancora, ancora!", "Again, again, again!"}};
const Line kTired[] = {{"Che fatica... facciamo un pisolino?", "Too tired... nap time?"}};
const Line kPet[] = {{"Che coccole! Scodinzolo tutto!", "Head pats! My tail is wagging!"},
                     {"Ti voglio bene, sai?", "I love you, you know?"},
                     {"Ancora grattini dietro l'orecchio!", "More ear scratches please!"}};
const Line kWalk[] = {{"Che bello il parco! Quanti odori!", "The park! So many smells!"},
                      {"Guarda, un piccione! Bau!", "Look, a pigeon! Woof!"},
                      {"Passeggiata perfetta, grazie!", "Perfect walk, thank you!"}};
const Line kBath[] = {{"Brrr... però ora profumo!", "Brrr... but now I smell nice!"},
                      {"Bolle di sapone! Che solletico!", "Soap bubbles! It tickles!"}};
const Line kCheck[] = {{"Tutto ok qui. Ti penso!", "All good here. Thinking of you!"},
                       {"Hai un minuto per me?", "Got a minute for me?"},
                       {"Sto sorvegliando il tuo polso!", "Guarding your wrist!"}};
const Line kHungryCheck[] = {{"Ho un languorino... un biscotto?", "My tummy is rumbling!"}};
const Line kSleepyCheck[] = {{"Sbadiglio... che sonno.", "Yawn... so sleepy."}};
const Line kDirtyCheck[] = {{"Ho proprio bisogno di un bagnetto...", "I feel a bit muddy..."}};
const Line kPoke[] = {{"Ehi! Mi hai chiamato?", "Boop! Hello there."}, {"Bau! Dimmi tutto!", "Woof! Tell me!"}};
const Line kVoice[] = {{"Bau? Non ti ho capito bene...", "Woof? I didn't quite get that..."}};
const Line kGameGood[] = {{"Che partita! Che talento!", "What a game! I'm a champion!"}};
const Line kGameBad[] = {{"Riproviamo? La prossima vinco!", "Rematch? I'll win next time!"}};
const Line kPomo[] = {{"Ottimo lavoro! Ora una pausa insieme?", "Great focus! Break time together?"}};
const Line kMorning[] = {{"Buongiorno! Ho dormito benissimo!", "Good morning! I slept so well!"}};
const Line kNight[] = {{"Zzz... è notte, dormiamo...", "Zzz... it's night, let's sleep..."}};
const Line kTrick[] = {{"Ta-daa! Sono bravissima, vero?", "Ta-daa! Am I good or what?"},
                       {"Fatto! Mi merito un biscotto?", "Done! Do I get a treat?"},
                       {"Visto? Ho imparato!", "See? I learned it!"}};
const Line kTrickTired[] = {{"Uff, sono stanca... dopo, ok?", "Too sleepy for tricks..."}};
const Line kVet[] = {{"Il dottore è gentile! Mi sento meglio.", "The vet was nice! I feel better."},
                     {"Medicina presa! Che coraggio, eh?", "Medicine taken! Brave pup!"}};
const Line kVetOk[] = {{"Il dottore dice che sto benissimo!", "The vet says I'm perfectly fine!"}};
const Line kWelcome[] = {{"Sei tornato! Ti aspettavo alla porta!", "You're back! I waited at the door!"},
                         {"Finalmente! Mi sei mancato tanto!", "Finally! I missed you so much!"}};
const Line kGift[] = {{"Ho un regalo per te! L'ho trovato io!", "I have a gift for you! I found it!"}};
const Line kSick[] = {{"Non mi sento tanto bene...", "I don't feel very well..."}};

template <size_t N>
const char* pick(const Line (&bank)[N], uint32_t salt) {
  const Line& l = bank[salt % N];
  const String lang = settings::get().language;
  if (lang == "en") return l.en;
  if (lang == "it+en") return (salt & 1) ? l.en : l.it;
  return l.it;
}

}  // namespace

// ---- Growth ----------------------------------------------------------------------------
uint8_t levelForXp(uint32_t xp) {
  // level = 1 + floor(sqrt(xp / 8)) -> L5 @ 128 XP, L10 @ 648, L20 @ 2888
  return (uint8_t)min<uint32_t>(99, 1 + (uint32_t)sqrtf(xp / 8.0f));
}

uint32_t xpForLevel(uint8_t level) {
  if (level <= 1) return 0;
  const uint32_t n = level - 1;
  return n * n * 8;
}

Stage stageForLevel(uint8_t level) {
  if (level >= 20) return Stage::Champion;
  if (level >= 10) return Stage::Adult;
  if (level >= 5) return Stage::Young;
  return Stage::Puppy;
}

const char* stageName(Stage s, bool it) {
  switch (s) {
    case Stage::Puppy: return it ? "Cucciolo" : "Puppy";
    case Stage::Young: return it ? "Giovane" : "Young";
    case Stage::Adult: return it ? "Adulto" : "Adult";
    case Stage::Champion: return it ? "Campione" : "Champion";
  }
  return "";
}

uint8_t accessoryUnlockLevel(uint8_t a) {
  // Shop accessories (5..8) are available once bought (progress::ownsAccessory).
  static constexpr uint8_t kLevels[kAccessoryCount] = {1, 1, 5, 8, 12, 1, 1, 1, 1};
  return a < kAccessoryCount ? kLevels[a] : 255;
}

const char* accessoryName(uint8_t a) {
  static const char* const kNames[kAccessoryCount] = {
      "Nessuno",           "Collare rosso",      "Papillon blu",
      "Bandana verde",     "Berretto e occhiali", "Cappellino da festa",
      "Coroncina di fiori", "Sciarpa rossa",      "Impermeabile giallo"};
  return a < kAccessoryCount ? kNames[a] : "?";
}

uint8_t wellbeing(const PetState& s) {
  return (uint8_t)((s.happiness + (100 - s.hunger) + s.energy + s.hygiene) / 4);
}

// ---- String helpers ---------------------------------------------------------------------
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

const char* wishToString(Wish w) {
  uint8_t i = (uint8_t)w;
  return i < (uint8_t)Wish::Count ? kWishNames[i] : "none";
}

Wish wishFromString(const char* s) {
  if (!s) return Wish::None;
  for (uint8_t i = 0; i < (uint8_t)Wish::Count; ++i) {
    if (strcasecmp(s, kWishNames[i]) == 0) return (Wish)i;
  }
  return Wish::None;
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
    case FallbackReason::Night: return "night";
  }
  return "?";
}

void sanitizeText(const char* src, char* dst, size_t dstSize, size_t maxChars) {
  if (!dst || dstSize == 0) return;
  size_t o = 0, chars = 0;
  const uint8_t* p = (const uint8_t*)(src ? src : "");
  while (*p && chars < maxChars) {
    const uint8_t c = *p;
    if (c < 0x80) {
      if (o + 1 >= dstSize) break;
      dst[o++] = (c == '\n' || c == '\r' || c == '\t') ? ' ' : (char)c;
      ++p;
      ++chars;
      continue;
    }
    if (c == 0xC3 && p[1]) {
      // Keep Latin-1 vowels the UI can draw with an accent mark (à è é ì ò ù,
      // also upper case); map other Latin-1 letters to ASCII.
      const uint8_t d = p[1] | 0x20;  // fold C3 80..9F onto C3 A0..BF
      const bool keep = d == 0xA0 || d == 0xA8 || d == 0xA9 || d == 0xAC || d == 0xB2 ||
                        d == 0xB3 || d == 0xB9;
      if (keep) {
        if (o + 2 >= dstSize) break;
        dst[o++] = (char)p[0];
        dst[o++] = (char)p[1];
        ++chars;
      } else {
        char r = 0;
        if (d >= 0xA1 && d <= 0xA5) r = 'a';
        else if (d >= 0xAA && d <= 0xAB) r = 'e';
        else if (d >= 0xAD && d <= 0xAF) r = 'i';
        else if (d >= 0xB4 && d <= 0xB6) r = 'o';
        else if (d >= 0xBA && d <= 0xBC) r = 'u';
        else if (d == 0xA7) r = 'c';
        else if (d == 0xB1) r = 'n';
        if (r && o + 1 < dstSize) {
          dst[o++] = p[1] < 0xA0 ? (char)toupper(r) : r;
          ++chars;
        }
      }
      p += 2;
      continue;
    }
    if (c == 0xE2 && p[1] == 0x80 && p[2]) {  // typographic punctuation
      const uint8_t d = p[2];
      char r = 0;
      if (d == 0x98 || d == 0x99) r = '\'';
      else if (d == 0x9C || d == 0x9D) r = '"';
      else if (d == 0x93 || d == 0x94) r = '-';
      else if (d == 0xA6) r = '.';
      if (r && o + 1 < dstSize) {
        dst[o++] = r;
        ++chars;
      }
      p += 3;
      continue;
    }
    ++p;  // emoji / other code points: skip the whole sequence
    while ((*p & 0xC0) == 0x80) ++p;
  }
  dst[o] = '\0';
}

// ---- PetStore --------------------------------------------------------------------------------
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

// ---- Notice queue ----------------------------------------------------------------------
// One notice is on screen; the others wait in `pending`, by priority. A more
// important notice (timer, reminder) pushes the current one back in the queue
// instead of replacing it, so nothing is lost.
static int noticePriority(NoticeKind k) {
  switch (k) {
    case NoticeKind::Alarm: return 5;
    case NoticeKind::Reminder: return 4;
    case NoticeKind::Event: return 3;
    case NoticeKind::Phone: return 2;
    case NoticeKind::None: return 0;
    default: return 1;  // questions, info, bells
  }
}

static void queueNotice(PetState& s, const Notice& n) {
  // Same question already waiting: nothing to add.
  for (int i = 0; i < s.pending_count; ++i) {
    const Notice& q = s.pending[i];
    if (q.kind == n.kind && q.wish == n.wish && q.ref == n.ref && !strcmp(q.text, n.text)) return;
  }
  const int cap = (int)(sizeof(s.pending) / sizeof(s.pending[0]));
  if (s.pending_count >= cap) {  // full: drop the least important (maybe the new one)
    if (noticePriority(s.pending[s.pending_count - 1].kind) > noticePriority(n.kind)) return;
    s.pending_count--;
  }
  int at = s.pending_count;  // after every notice of the same or higher priority
  while (at > 0 && noticePriority(s.pending[at - 1].kind) < noticePriority(n.kind)) {
    s.pending[at] = s.pending[at - 1];
    --at;
  }
  s.pending[at] = n;
  s.pending_count++;
}

static void showNotice(PetState& s, const Notice& n) {
  const uint32_t seq = s.notice.seq + 1;
  s.notice = n;
  s.notice.seq = seq;
}

static void postNotice(PetState& s, NoticeKind kind, Wish wish, const char* text, uint16_t ref) {
  Notice n;
  n.kind = kind;
  n.wish = wish;
  n.ref = ref;
  sanitizeText(text, n.text, sizeof(n.text), 80);
  if (s.notice.kind == NoticeKind::None) {
    showNotice(s, n);
  } else if (noticePriority(kind) > noticePriority(s.notice.kind)) {
    queueNotice(s, s.notice);  // back in line, shown again afterwards
    showNotice(s, n);
  } else {
    queueNotice(s, n);
  }
}

void PetStore::addXpLocked(PetState& s, uint32_t xp) {
  const uint8_t before = levelForXp(s.xp);
  s.xp += xp;
  const uint8_t after = levelForXp(s.xp);
  if (after > before) {
    s.levelup_seq++;
    char t[PET_NOTICE_BYTES];
    if (stageForLevel(after) != stageForLevel(before)) {
      snprintf(t, sizeof(t), "Livello %u! Ora: %s", after, stageName(stageForLevel(after)));
    } else {
      snprintf(t, sizeof(t), "Livello %u! Evviva!", after);
    }
    postNotice(s, NoticeKind::Info, Wish::None, t, 0);
  }
}

void PetStore::addXp(uint32_t xp) {
  modify([&](PetState& s) { addXpLocked(s, xp); });
}

void PetStore::applyReaction(int dHunger, int dHappiness, int dEnergy, int dHygiene, Mood mood,
                             const char* reply, Activity scene, uint32_t xpGain) {
  modify([&](PetState& s) {
    s.hunger = clampStat((int)s.hunger + dHunger);
    s.happiness = clampStat((int)s.happiness + dHappiness);
    s.energy = clampStat((int)s.energy + dEnergy);
    s.hygiene = clampStat((int)s.hygiene + dHygiene);
    s.mood = mood;
    if (reply && *reply) sanitizeText(reply, s.last_reply, sizeof(s.last_reply), PET_REPLY_MAX);
    if (scene != Activity::None) {
      s.activity = scene;
      s.activity_until_ms = millis() + ACTIVITY_SCENE_MS;
    }
    s.reply_seq++;
    s.last_interaction_ms = millis();
    if (xpGain) {
      addXpLocked(s, xpGain);
      if (s.bond < 100) s.bond++;  // every care action brings you closer
    }
  });
}

void PetStore::applyOfflineReaction(PetEvent ev, FallbackReason why, int value) {
  PetState s = snapshot();
  const uint32_t salt = s.age_minutes + s.reply_seq * 7u;
  int dh = 0, dha = 0, de = 0, dhy = 0;
  uint32_t xp = 0;
  Mood mood = Mood::Idle;
  Activity scene = Activity::None;
  const char* reply = nullptr;

  if (why == FallbackReason::Night && ev != PetEvent::Voice && ev != PetEvent::Vet) {
    applyReaction(0, 0, 0, 0, Mood::Sleepy, pick(kNight, salt), Activity::None, 0);
    return;
  }

  switch (ev) {
    case PetEvent::Feed:
      if (s.hunger < 10) {
        dha = -3; mood = Mood::Curious; reply = pick(kFeedFull, salt);
      } else {
        dh = -30; dha = +5; de = +5; mood = Mood::Happy; reply = pick(kFeed, salt);
        scene = Activity::Eat; xp = 5;
      }
      break;
    case PetEvent::Play:
      if (s.energy < 15) {
        dha = -2; mood = Mood::Sleepy; reply = pick(kTired, salt);
      } else {
        dh = +5; dha = +15; de = -10; dhy = -3; mood = Mood::Happy; reply = pick(kPlay, salt);
        scene = Activity::Play; xp = 8;
      }
      break;
    case PetEvent::Pet:
      dha = +8; mood = Mood::Happy; reply = pick(kPet, salt); xp = 3;
      break;
    case PetEvent::Walk:
      if (s.energy < 15 && value <= 0) {   // a real walk (value = steps) already happened
        dha = -2; mood = Mood::Sleepy; reply = pick(kTired, salt);
      } else {
        dh = +6; dha = +15; de = -12; dhy = -8; mood = Mood::Happy; reply = pick(kWalk, salt);
        scene = Activity::Walk; xp = 12;
      }
      break;
    case PetEvent::Bath:
      dhy = +45; dha = -2; mood = Mood::Happy; reply = pick(kBath, salt);
      scene = Activity::Bath; xp = 6;
      break;
    case PetEvent::Voice:
      mood = Mood::Curious; reply = pick(kVoice, salt); scene = Activity::Talk;
      break;
    case PetEvent::Game:
      mood = value >= 5 ? Mood::Happy : Mood::Curious;
      reply = value >= 5 ? pick(kGameGood, salt) : pick(kGameBad, salt);
      break;
    case PetEvent::Pomodoro:
      dha = +5; mood = Mood::Happy; reply = pick(kPomo, salt);
      break;
    case PetEvent::Morning:
      mood = Mood::Happy; reply = pick(kMorning, salt);
      break;
    case PetEvent::Trick:
      if (s.energy < 10) {
        mood = Mood::Sleepy; reply = pick(kTrickTired, salt);
      } else {
        dha = +6; de = -3; mood = Mood::Happy; reply = pick(kTrick, salt);
        scene = Activity::Trick; xp = 4;
      }
      break;
    case PetEvent::Vet:
      mood = Mood::Happy; scene = Activity::Vet; xp = 5;
      reply = s.sick ? pick(kVet, salt) : pick(kVetOk, salt);
      dha = +5;
      break;
    case PetEvent::Welcome:
      dha = +12; mood = Mood::Happy; reply = pick(kWelcome, salt); scene = Activity::Welcome;
      break;
    case PetEvent::Gift:
      dha = +5; mood = Mood::Happy; reply = pick(kGift, salt); scene = Activity::Gift;
      break;
    case PetEvent::CheckIn:
      mood = deriveMood(s);
      if (s.sick) { reply = pick(kSick, salt); break; }
      if (mood == Mood::Hungry) reply = pick(kHungryCheck, salt);
      else if (mood == Mood::Sleepy) reply = pick(kSleepyCheck, salt);
      else if (s.hygiene < 30) reply = pick(kDirtyCheck, salt);
      else reply = pick(kCheck, salt);
      break;
    case PetEvent::ButtonPress:
    default:
      dha = +2; mood = Mood::Curious; reply = pick(kPoke, salt);
      break;
  }

  applyReaction(dh, dha, de, dhy, mood, reply, scene, xp);
  modify([&](PetState& st) {
    st.last_fallback = why;
    if (ev == PetEvent::Walk && scene == Activity::Walk) st.last_walk_age = st.age_minutes;
    if (ev == PetEvent::Vet) {
      st.sick = false;
      st.sick_minutes = 0;
    }
    if (ev == PetEvent::Trick && scene == Activity::Trick) {
      st.trick = (uint8_t)value;
      st.tricks_done++;
    }
  });
  log_i("offline reaction %s (%s): %s", eventToString(ev), fallbackToString(why), reply);
}

void PetStore::remember(const char* fact) {
  char clean[PET_FACT_BYTES];
  sanitizeText(fact, clean, sizeof(clean), FACT_MAX_CHARS);
  if (strlen(clean) < 3) return;
  modify([&](PetState& s) {
    for (uint8_t i = 0; i < s.fact_count; ++i) {
      if (strcasecmp(s.facts[i], clean) == 0) return;  // already known
    }
    for (int i = MAX_FACTS - 1; i > 0; --i) memcpy(s.facts[i], s.facts[i - 1], PET_FACT_BYTES);
    strlcpy(s.facts[0], clean, PET_FACT_BYTES);
    if (s.fact_count < MAX_FACTS) s.fact_count++;
  });
}

void PetStore::forgetFacts() {
  modify([](PetState& s) {
    memset(s.facts, 0, sizeof(s.facts));
    s.fact_count = 0;
  });
}

void PetStore::notify(NoticeKind kind, Wish wish, const char* text, uint16_t ref) {
  modify([&](PetState& s) { postNotice(s, kind, wish, text, ref); });
}

void PetStore::setAnswer(const char* text) {
  modify([&](PetState& s) {
    sanitizeText(text, s.answer, sizeof(s.answer), sizeof(s.answer) - 4);
    s.answer_seq++;
  });
}

void PetStore::addBond(int delta) {
  modify([&](PetState& s) { s.bond = clampStat((int)s.bond + delta); });
}

void PetStore::markSeen(uint32_t epoch) {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  // Only mark dirty when it moves by > 10 min: avoids NVS writes on every tap.
  if (epoch > state_.last_seen + 600) {
    state_.last_seen = epoch;
    dirty_ = true;
  } else if (epoch > state_.last_seen) {
    state_.last_seen = epoch;
  }
  xSemaphoreGive(mutex_);
}

void PetStore::cure() {
  modify([](PetState& s) {
    s.sick = false;
    s.sick_minutes = 0;
  });
}

void PetStore::clearNotice() {
  modify([](PetState& s) {
    if (s.pending_count > 0) {  // next one in line
      const Notice next = s.pending[0];
      for (int i = 1; i < s.pending_count; ++i) s.pending[i - 1] = s.pending[i];
      s.pending_count--;
      showNotice(s, next);
    } else {
      s.notice.kind = NoticeKind::None;
    }
  });
}

void PetStore::setWish(Wish w) {
  modify([w](PetState& s) { s.wish = w; });
}

Mood PetStore::deriveMood(const PetState& s) {
  if (s.sick) return Mood::Alert;
  if (s.energy < LOW_STAT_THRESHOLD) return Mood::Sleepy;
  if (s.hunger > 100 - LOW_STAT_THRESHOLD - 10) return Mood::Hungry;
  if (s.happiness < LOW_STAT_THRESHOLD + 5 || s.hygiene < LOW_STAT_THRESHOLD) return Mood::Alert;
  if (s.happiness > 75) return Mood::Happy;
  return Mood::Idle;
}

bool PetStore::tick(uint32_t nowMs, bool night) {
  // Read settings before taking our mutex (never hold two locks at once).
  const bool english = settings::get().language == "en";
  // Activity scenes expire independently of the minute clock.
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (state_.activity != Activity::None && (int32_t)(nowMs - state_.activity_until_ms) >= 0) {
    state_.activity = Activity::None;
  }
  xSemaphoreGive(mutex_);

  if (nowMs - lastTickMs_ < DECAY_INTERVAL_MS) return false;
  lastTickMs_ += DECAY_INTERVAL_MS;
  const bool odd = (++minuteCounter_ & 1);
  modify([&](PetState& s) {
    s.age_minutes++;
    const bool idleLong = (nowMs - s.last_interaction_ms) > kMoodHoldMs;
    if (night && idleLong) {
      // Sleeping: slow hunger, recharge energy, nothing else changes.
      s.asleep = true;
      if (odd) s.hunger = clampStat((int)s.hunger + 1);
      s.energy = clampStat((int)s.energy + 2);
      s.mood = Mood::Sleepy;
      return;
    }
    s.asleep = false;
    s.hunger = clampStat((int)s.hunger + 2);
    s.happiness = clampStat((int)s.happiness - (s.sick ? 2 : 1));
    // Health: two hours in bad shape make Pepita sick (vet cures it).
    const bool bad = s.hunger >= 90 || s.hygiene <= 10 || s.energy <= 5;
    if (bad) {
      if (s.sick_minutes < 1000) s.sick_minutes++;
    } else if (s.sick_minutes > 0 && odd) {
      s.sick_minutes--;
    }
    if (!s.sick && s.sick_minutes >= 120) {
      s.sick = true;
      postNotice(s, NoticeKind::Ask, Wish::Vet,
                 english ? "I don't feel well... vet?" : "Non mi sento bene... veterinario?", 0);
    }
    if (s.sick && s.energy > 60) s.energy = 60;
    // Bond fades slowly when you are away for hours (8 points a day).
    if (idleLong && nowMs - s.last_interaction_ms > 6UL * 3600000UL && s.age_minutes % 180 == 0 &&
        s.bond > 0) {
      s.bond--;
    }
    if (odd) s.hygiene = clampStat((int)s.hygiene - 1);
    if (s.mood == Mood::Sleepy && idleLong) {
      s.energy = clampStat((int)s.energy + 3);  // daytime nap
    } else {
      s.energy = clampStat((int)s.energy - 1);
    }
    if (idleLong && !s.thinking) {
      if (!(s.mood == Mood::Sleepy && s.energy < 90)) s.mood = deriveMood(s);
    }
  });
  return true;
}

bool PetStore::saveIfDue(uint32_t nowMs, bool force) {
  if (!force && (!dirty_ || nowMs - lastSaveMs_ < PERSIST_INTERVAL_MS)) return false;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  PetState s = state_;
  dirty_ = false;
  xSemaphoreGive(mutex_);

  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    log_e("NVS open failed");
    modify([](PetState&) {});
    return false;
  }
  prefs.putUChar("ver", kSchemaVersion);
  prefs.putUChar("hun", s.hunger);
  prefs.putUChar("hap", s.happiness);
  prefs.putUChar("ene", s.energy);
  prefs.putUChar("hyg", s.hygiene);
  prefs.putUChar("mood", (uint8_t)s.mood);
  prefs.putULong("age", s.age_minutes);
  prefs.putULong("xp", s.xp);
  prefs.putULong("walk", s.last_walk_age);
  prefs.putUShort("bcatch", s.best_catch);
  prefs.putUShort("breflex", s.best_reflex_ms);
  prefs.putString("rep", s.last_reply);
  prefs.putUChar("bond", s.bond);
  prefs.putULong("seen", s.last_seen);
  prefs.putBool("sick", s.sick);
  prefs.putUShort("sickm", s.sick_minutes);
  prefs.putULong("gift", s.last_gift_day);
  prefs.putUShort("tricks", s.tricks_done);
  String facts;
  for (uint8_t i = 0; i < s.fact_count; ++i) {
    if (i) facts += '\n';
    facts += s.facts[i];
  }
  prefs.putString("facts", facts);
  prefs.end();
  lastSaveMs_ = nowMs;
  log_i("pet state saved (age %lu min, xp %lu)", (unsigned long)s.age_minutes, (unsigned long)s.xp);
  return true;
}

void PetStore::loadFromNvs() {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, true)) return;  // first boot
  const uint8_t ver = prefs.getUChar("ver", 0);
  if (ver >= 1 && ver <= kSchemaVersion) {       // v1 = firmware 1.x
    state_.hunger = clampStat(prefs.getUChar("hun", state_.hunger));
    state_.happiness = clampStat(prefs.getUChar("hap", state_.happiness));
    state_.energy = clampStat(prefs.getUChar("ene", state_.energy));
    uint8_t m = prefs.getUChar("mood", 0);
    state_.mood = m < (uint8_t)Mood::Count ? (Mood)m : Mood::Idle;
    state_.age_minutes = prefs.getULong("age", 0);
    String rep = prefs.getString("rep", state_.last_reply);
    sanitizeText(rep.c_str(), state_.last_reply, sizeof(state_.last_reply), PET_REPLY_MAX);
  }
  if (ver == kSchemaVersion) {
    state_.bond = clampStat(prefs.getUChar("bond", state_.bond));
    state_.last_seen = prefs.getULong("seen", 0);
    state_.sick = prefs.getBool("sick", false);
    state_.sick_minutes = prefs.getUShort("sickm", 0);
    state_.last_gift_day = prefs.getULong("gift", 0);
    state_.tricks_done = prefs.getUShort("tricks", 0);
  }
  if (ver == 2 || ver == kSchemaVersion) {
    state_.hygiene = clampStat(prefs.getUChar("hyg", state_.hygiene));
    state_.xp = prefs.getULong("xp", 0);
    state_.last_walk_age = prefs.getULong("walk", 0);
    state_.best_catch = prefs.getUShort("bcatch", 0);
    state_.best_reflex_ms = prefs.getUShort("breflex", 0);
    String facts = prefs.getString("facts", "");
    int start = 0;
    while (start < (int)facts.length() && state_.fact_count < MAX_FACTS) {
      int nl = facts.indexOf('\n', start);
      if (nl < 0) nl = facts.length();
      String f = facts.substring(start, nl);
      if (f.length()) strlcpy(state_.facts[state_.fact_count++], f.c_str(), PET_FACT_BYTES);
      start = nl + 1;
    }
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
