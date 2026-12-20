// -----------------------------------------------------------------------------
//  pet.cpp - needs, decay, actions, persistence
// -----------------------------------------------------------------------------
#include "pet.h"

#include <string.h>

namespace pet {
namespace {

State gS;
uint32_t gLastCuddle = 0;
bool gCuddled = false;

// Change per hour, awake / asleep.
constexpr float kAwake[NEEDS] = {-6.0f, -4.0f, -5.0f, -2.5f};
constexpr float kAsleep[NEEDS] = {-2.5f, -1.0f, +20.0f, -1.0f};

void add(int n, float v) {
  float& x = gS.need[n];
  x += v;
  if (x < 0) x = 0;
  if (x > 100) x = 100;
}

struct Blob {
  uint32_t magic, version;
  float need[NEEDS];
  uint8_t sleeping;
  int8_t bgFixed;
  uint8_t pad[2];
  int64_t born, last;
  uint32_t cuddles, meals, baths, games, walks, tricks;
};
constexpr uint32_t kMagic = 0x50455031;   // "PEP1"

}  // namespace

const char* needName(int n) {
  static const char* k[NEEDS] = {"Pappa", "Gioia", "Energia", "Igiene"};
  return n >= 0 && n < NEEDS ? k[n] : "";
}

void reset(time_t now) {
  memset(&gS, 0, sizeof(gS));
  for (float& v : gS.need) v = 80;
  gS.born = now;
  gS.last = now;
  gS.bgFixed = -1;
}

State& state() { return gS; }

void advanceSeconds(float s) {
  if (s <= 0) return;
  const float h = s / 3600.0f;
  for (int n = 0; n < NEEDS; ++n) add(n, (gS.sleeping ? kAsleep : kAwake)[n] * h);
}

void advance(time_t now) {
  if (now <= 0) return;
  if (gS.born <= 0) gS.born = now;   // the clock became known
  if (gS.last <= 0 || now < gS.last) {
    gS.last = now;
    return;
  }
  float s = (float)(now - gS.last);
  if (s > 3 * 86400.0f) s = 3 * 86400.0f;
  advanceSeconds(s);
  gS.last = now;
}

bool feed(const char*& why) {
  if (gS.need[PAPPA] > 90) return why = "Non ho fame!", false;
  add(PAPPA, 35);
  add(GIOIA, 3);
  add(IGIENE, -3);
  ++gS.meals;
  return true;
}

bool bath(const char*& why) {
  if (gS.need[IGIENE] > 95) return why = "Sono gi\xC3\xA0 pulita!", false;
  gS.need[IGIENE] = 100;
  add(GIOIA, 2);
  add(ENERGIA, -3);
  ++gS.baths;
  return true;
}

bool play(const char*& why) {
  if (gS.need[ENERGIA] < 15) return why = "Sono troppo stanca...", false;
  if (gS.need[PAPPA] < 10) return why = "Prima la pappa!", false;
  add(GIOIA, 25);
  add(ENERGIA, -12);
  add(PAPPA, -6);
  add(IGIENE, -6);
  ++gS.games;
  return true;
}

bool walk(const char*& why) {
  if (gS.need[ENERGIA] < 15) return why = "Sono troppo stanca...", false;
  add(GIOIA, 20);
  add(ENERGIA, -15);
  add(PAPPA, -8);
  add(IGIENE, -10);
  ++gS.walks;
  return true;
}

bool trick(const char*& why) {
  if (gS.need[GIOIA] < 15) return why = "Non mi va...", false;
  if (gS.need[ENERGIA] < 8) return why = "Sono troppo stanca...", false;
  add(GIOIA, 6);
  add(ENERGIA, -3);
  ++gS.tricks;
  return true;
}

void cuddle(uint32_t nowMs) {
  if (gCuddled && nowMs - gLastCuddle < 20000) return;
  gCuddled = true;
  gLastCuddle = nowMs;
  add(GIOIA, 4);
  ++gS.cuddles;
}

void sleep() { gS.sleeping = true; }
void wake() { gS.sleeping = false; }

int mostUrgent() {
  // feeding first, then sadness, sleepiness, a bath
  static const int order[NEEDS] = {PAPPA, GIOIA, ENERGIA, IGIENE};
  for (int n : order)
    if (gS.need[n] < 25) return n;
  return -1;
}

const char* bubble() {
  switch (mostUrgent()) {
    case PAPPA: return "Ho fame!";
    case GIOIA: return "Giochi con me?";
    case ENERGIA: return "Ho sonno...";
    case IGIENE: return "Mi fai il bagnetto?";
    default: return nullptr;
  }
}

int ageDays(time_t now) {
  if (gS.born <= 0 || now <= gS.born) return 0;
  return (int)((now - gS.born) / 86400);
}

size_t save(uint8_t* buf, size_t cap) {
  if (cap < sizeof(Blob)) return 0;
  Blob b = {};
  b.magic = kMagic;
  b.version = 1;
  memcpy(b.need, gS.need, sizeof(b.need));
  b.sleeping = gS.sleeping;
  b.bgFixed = gS.bgFixed;
  b.born = gS.born;
  b.last = gS.last;
  b.cuddles = gS.cuddles, b.meals = gS.meals, b.baths = gS.baths;
  b.games = gS.games, b.walks = gS.walks, b.tricks = gS.tricks;
  memcpy(buf, &b, sizeof(b));
  return sizeof(b);
}

bool load(const uint8_t* buf, size_t len) {
  if (len != sizeof(Blob)) return false;
  Blob b;
  memcpy(&b, buf, sizeof(b));
  if (b.magic != kMagic || b.version != 1) return false;
  for (int n = 0; n < NEEDS; ++n)
    if (!(b.need[n] >= 0 && b.need[n] <= 100)) return false;   // also rejects NaN
  memcpy(gS.need, b.need, sizeof(gS.need));
  gS.sleeping = b.sleeping != 0;
  gS.bgFixed = b.bgFixed;
  gS.born = (time_t)b.born;
  gS.last = (time_t)b.last;
  gS.cuddles = b.cuddles, gS.meals = b.meals, gS.baths = b.baths;
  gS.games = b.games, gS.walks = b.walks, gS.tricks = b.tricks;
  return true;
}

}  // namespace pet
