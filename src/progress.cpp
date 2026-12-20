// -----------------------------------------------------------------------------
//  progress.cpp
// -----------------------------------------------------------------------------
#include "progress.h"

#include <Preferences.h>

#include "audio_sfx.h"
#include "clock_service.h"
#include "pet_state.h"
#include "settings.h"

namespace progress {
namespace {

SemaphoreHandle_t gMutex = nullptr;
State gS;

const Item kItems[] = {
    {"Cappellino da festa", "Party hat", 30, 5, 0},
    {"Coroncina di fiori", "Flower crown", 40, 6, 0},
    {"Sciarpa rossa", "Red scarf", 35, 7, 0},
    {"Impermeabile giallo", "Yellow raincoat", 50, 8, 0},
    {"Cuscino blu", "Blue cushion", 20, 0, 1},
    {"Cuscino rosa", "Pink cushion", 20, 0, 2},
    {"Tappeto", "Rug", 25, 0, 3},
    {"Osso giocattolo", "Toy bone", 15, 0, 4},
    {"Cuccia", "Kennel", 60, 0, 5},
};
constexpr int kItemCount = sizeof(kItems) / sizeof(kItems[0]);

struct Def {
  Metric m;
  uint8_t target;
};
const Def kPool[] = {
    {Metric::Games, 2}, {Metric::Pomodoro, 1}, {Metric::Walk, 1}, {Metric::Bath, 1},
    {Metric::Pet, 3},   {Metric::Water, 4},    {Metric::Note, 1}, {Metric::Trick, 2},
    {Metric::CatchScore, 8}, {Metric::Feed, 2}, {Metric::Steps, 40},
};
bool gStepsOk = false;
constexpr int kPoolN = sizeof(kPool) / sizeof(kPool[0]);

// dayNumber() = year * 400 + day of year: handle the new-year step.
bool isYesterday(int prev, int day) {
  return prev == day - 1 || (day % 400 == 0 && prev / 400 == day / 400 - 1 && prev % 400 >= 364);
}

void lock() { xSemaphoreTake(gMutex, portMAX_DELAY); }
void unlock() { xSemaphoreGive(gMutex); }

void saveLocked() {
  Preferences p;
  if (!p.begin("prog", false)) return;
  p.putULong("coins", gS.coins);
  p.putULong("life", gS.lifetimeCoins);
  p.putUShort("streak", gS.streak);
  p.putInt("day", gS.day);
  p.putInt("alld", gS.lastAllDoneDay);
  p.putBool("all", gS.allDone);
  p.putBytes("ch", gS.ch, sizeof(gS.ch));
  p.putULong("owned", gS.owned);
  p.putUChar("cush", gS.cushion);
  p.putBool("rug", gS.rug);
  p.putBool("bone", gS.bone);
  p.putBool("kenn", gS.kennel);
  p.end();
}

void notifyLocked(const char* it, const char* en, int n) {
  char buf[PET_NOTICE_BYTES];
  snprintf(buf, sizeof(buf), settings::get().language == "en" ? en : it, n);
  gPet.notify(NoticeKind::Info, Wish::None, buf);
}

void pickChallenges(int day) {
  gS.day = day;
  gS.allDone = false;
  uint32_t h = (uint32_t)day * 2654435761u;
  int used[3] = {-1, -1, -1};
  for (int i = 0; i < 3; ++i) {
    int k;
    do {
      h = h * 1103515245u + 12345u;
      k = (h >> 8) % kPoolN;
    } while (k == used[0] || k == used[1] || (!gStepsOk && kPool[k].m == Metric::Steps));
    used[i] = k;
    gS.ch[i] = Challenge{kPool[k].m, kPool[k].target, 0, false};
  }
  // Streak breaks if yesterday's set wasn't completed.
  if (gS.lastAllDoneDay >= 0 && gS.lastAllDoneDay != day && !isYesterday(gS.lastAllDoneDay, day)) {
    gS.streak = 0;
  }
}

}  // namespace

void begin() {
  gMutex = xSemaphoreCreateMutex();
  Preferences p;
  if (p.begin("prog", true)) {
    gS.coins = p.getULong("coins", 0);
    gS.lifetimeCoins = p.getULong("life", 0);
    gS.streak = p.getUShort("streak", 0);
    gS.day = p.getInt("day", -1);
    gS.lastAllDoneDay = p.getInt("alld", -1);
    gS.allDone = p.getBool("all", false);
    if (p.getBytesLength("ch") == sizeof(gS.ch)) p.getBytes("ch", gS.ch, sizeof(gS.ch));
    gS.owned = p.getULong("owned", 0);
    gS.cushion = p.getUChar("cush", 0);
    gS.rug = p.getBool("rug", false);
    gS.bone = p.getBool("bone", false);
    gS.kennel = p.getBool("kenn", false);
    p.end();
  }
}

State get() {
  lock();
  State s = gS;
  unlock();
  return s;
}

void addCoins(int n) {
  if (n <= 0) return;
  lock();
  gS.coins += n;
  gS.lifetimeCoins += n;
  saveLocked();
  unlock();
  sfx::play(sfx::Id::Coin);
}

bool spend(int n) {
  lock();
  const bool ok = gS.coins >= (uint32_t)n;
  if (ok) {
    gS.coins -= n;
    saveLocked();
  }
  unlock();
  return ok;
}

void newDayIfNeeded() {
  const int day = clk::dayNumber();
  if (day < 0) return;
  lock();
  if (gS.day != day) {
    pickChallenges(day);
    saveLocked();
  }
  unlock();
}

static void advance(Metric m, int amount, bool absolute) {
  int completed = 0;
  bool all = false;
  lock();
  if (gS.day < 0) {
    unlock();
    return;
  }
  for (Challenge& c : gS.ch) {
    if (c.done || c.type != m) continue;
    const int v = absolute ? max<int>(c.progress, amount) : c.progress + amount;
    c.progress = (uint8_t)min(255, v);
    if (c.progress >= c.target) {
      c.done = true;
      completed++;
    }
  }
  if (completed) {
    gS.coins += 10 * completed;
    gS.lifetimeCoins += 10 * completed;
    if (!gS.allDone && gS.ch[0].done && gS.ch[1].done && gS.ch[2].done) {
      gS.allDone = true;
      all = true;
      gS.streak = isYesterday(gS.lastAllDoneDay, gS.day) ? gS.streak + 1 : 1;
      gS.lastAllDoneDay = gS.day;
      gS.coins += 20 + 5 * min<int>(gS.streak, 10);
      gS.lifetimeCoins += 20 + 5 * min<int>(gS.streak, 10);
    }
    saveLocked();
  }
  const uint16_t streak = gS.streak;
  unlock();
  if (all) {
    notifyLocked("Tutte le sfide! Serie: %d giorni", "All challenges! Streak: %d days", streak);
    gPet.addXp(25);
    sfx::play(sfx::Id::GameWin);
  } else if (completed) {
    notifyLocked("Sfida completata! +%d monete", "Challenge done! +%d coins", 10 * completed);
    gPet.addXp(10);
    sfx::play(sfx::Id::Coin);
  }
}

void track(Metric m, int amount) { advance(m, amount, false); }

void setStepsAvailable(bool on) { gStepsOk = on; }

void setSteps(uint32_t steps) {
  static uint32_t last = UINT32_MAX;
  if (steps / 100 == last / 100) return;
  last = steps;
  advance(Metric::Steps, (int)min<uint32_t>(255, steps / 100), true);
}

void trackScore(const char* game, int score) {
  advance(Metric::Games, 1, false);
  if (game && !strcmp(game, "catch")) advance(Metric::CatchScore, score, true);
}

void challengeText(const Challenge& c, bool it, char* buf, size_t n) {
  const int t = c.target;
  switch (c.type) {
    case Metric::Games: snprintf(buf, n, it ? "Gioca %d partite" : "Play %d games", t); break;
    case Metric::Pomodoro: snprintf(buf, n, it ? "Completa %d Pomodoro" : "Finish %d Pomodoro", t); break;
    case Metric::Walk: snprintf(buf, n, it ? "Portami a passeggio" : "Take me for a walk"); break;
    case Metric::Bath: snprintf(buf, n, it ? "Fammi il bagnetto" : "Give me a bath"); break;
    case Metric::Pet: snprintf(buf, n, it ? "%d coccole" : "%d cuddles", t); break;
    case Metric::Water: snprintf(buf, n, it ? "Bevi %d bicchieri" : "Drink %d glasses", t); break;
    case Metric::Note: snprintf(buf, n, it ? "Detta una nota" : "Dictate a note"); break;
    case Metric::Trick: snprintf(buf, n, it ? "%d comandi a voce" : "%d voice tricks", t); break;
    case Metric::CatchScore: snprintf(buf, n, it ? "%d palline in Acchiappa" : "%d balls in Catch", t); break;
    case Metric::Feed: snprintf(buf, n, it ? "%d pappe" : "%d meals", t); break;
    case Metric::Steps: snprintf(buf, n, it ? "Cammina %d passi" : "Walk %d steps", t * 100); break;
    default: snprintf(buf, n, "?"); break;
  }
}

int shopCount() { return kItemCount; }
const Item& item(int i) { return kItems[constrain(i, 0, kItemCount - 1)]; }

bool owned(int i) {
  lock();
  const bool o = gS.owned & (1u << i);
  unlock();
  return o;
}

bool ownsAccessory(uint8_t acc) {
  for (int i = 0; i < kItemCount; ++i) {
    if (kItems[i].wear == acc) return owned(i);
  }
  return false;
}

bool decorActive(int i) {
  const State s = get();
  switch (kItems[i].decor) {
    case 1: return s.cushion == 1;
    case 2: return s.cushion == 2;
    case 3: return s.rug;
    case 4: return s.bone;
    case 5: return s.kennel;
    default: return false;
  }
}

static void applyDecorLocked(uint8_t d, bool toggle) {
  switch (d) {
    case 1: gS.cushion = (toggle && gS.cushion == 1) ? 0 : 1; break;
    case 2: gS.cushion = (toggle && gS.cushion == 2) ? 0 : 2; break;
    case 3: gS.rug = toggle ? !gS.rug : true; break;
    case 4: gS.bone = toggle ? !gS.bone : true; break;
    case 5: gS.kennel = toggle ? !gS.kennel : true; break;
    default: break;
  }
}

int buyOrToggle(int i) {
  if (i < 0 || i >= kItemCount) return 0;
  const Item& it = kItems[i];
  lock();
  if (gS.owned & (1u << i)) {
    applyDecorLocked(it.decor, true);
    saveLocked();
    unlock();
    if (it.wear) settings::setAccessory(settings::get().accessory == it.wear ? 0 : it.wear);
    return 2;
  }
  if (gS.coins < it.price) {
    unlock();
    return 0;
  }
  gS.coins -= it.price;
  gS.owned |= 1u << i;
  applyDecorLocked(it.decor, false);
  saveLocked();
  unlock();
  if (it.wear) settings::setAccessory(it.wear);
  sfx::play(sfx::Id::Coin);
  return 1;
}

}  // namespace progress
