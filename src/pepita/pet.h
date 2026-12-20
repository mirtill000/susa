// -----------------------------------------------------------------------------
//  pet.h - Pepita's needs and what changes them (firmware "pepita")
//
//  Four needs, 0..100, higher is better: pappa (fed), gioia (happy), energia,
//  igiene (clean). They drop with time, also while the watch is off (the
//  elapsed time comes from the RTC), slower while she sleeps, when energy
//  comes back. No hardware here: main_pepita.cpp saves and loads the state.
// -----------------------------------------------------------------------------
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <time.h>

namespace pet {

enum Need { PAPPA, GIOIA, ENERGIA, IGIENE, NEEDS };
const char* needName(int n);       // "Pappa", "Gioia", ...

struct State {
  float need[NEEDS];
  bool sleeping;
  time_t born;                     // first start (0 = clock unknown then)
  time_t last;                     // time of the last advance (0 = unknown)
  int8_t bgFixed;                  // -1 automatic, else the background chosen
  uint32_t cuddles, meals, baths, games, walks, tricks;
};

void reset(time_t now);            // a new puppy, everything at 80
State& state();
// Brings the needs to `now` (real time). Unknown clock or a jump back: only
// stamps the time. Gaps are capped at 3 days.
void advance(time_t now);
// While running without a valid clock: advance by elapsed seconds.
void advanceSeconds(float s);

// Actions. Each returns false (and a reason in `why`) when she does not want
// to: too full to eat, too tired to play, too sad for tricks...
bool feed(const char*& why);
bool bath(const char*& why);
bool play(const char*& why);
bool walk(const char*& why);
bool trick(const char*& why);
void cuddle(uint32_t nowMs);       // small joy, at most once every 20 s
void sleep();
void wake();

// What she needs most, for the speech bubble: -1 when all is fine.
int mostUrgent();
const char* bubble();               // "Ho fame!", ... or nullptr
int ageDays(time_t now);

// Persistence: a fixed blob (magic + version), checked on load.
size_t save(uint8_t* buf, size_t cap);
bool load(const uint8_t* buf, size_t len);

}  // namespace pet
