// -----------------------------------------------------------------------------
//  progress.h - the "arcade" economy: golden kibble coins, three daily
//  challenges with a streak, and the shop (wearables + home decor).
//  Persisted in NVS namespace "prog". Thread-safe.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace progress {

enum class Metric : uint8_t {
  Games = 0, Pomodoro, Walk, Bath, Pet, Water, Note, Trick, CatchScore, Feed,
  Steps,          // real steps (x100), only with a motion sensor
  Count
};

struct Challenge {
  Metric type = Metric::Games;
  uint8_t target = 1;
  uint8_t progress = 0;
  bool done = false;
};

struct State {
  uint32_t coins = 0;
  uint16_t streak = 0;
  int day = -1;               // clk::dayNumber() of the challenges
  Challenge ch[3];
  bool allDone = false;
  int lastAllDoneDay = -1;
  uint32_t owned = 0;         // shop items bitmask
  uint8_t cushion = 0;        // 0 grey, 1 blue, 2 pink
  bool rug = false, bone = false, kennel = false;
  uint32_t lifetimeCoins = 0;
};

void begin();
State get();
void addCoins(int n);
bool spend(int n);
void track(Metric m, int amount = 1);
void trackScore(const char* game, int score);
void setStepsAvailable(bool on);  // before begin(): step challenges only with an IMU
void setSteps(uint32_t stepsToday);  // UI task, every few seconds
void newDayIfNeeded();        // UI task, once a second
void challengeText(const Challenge& c, bool italian, char* buf, size_t size);

// ---- Shop --------------------------------------------------------------------------
struct Item {
  const char* it;
  const char* en;
  uint16_t price;
  uint8_t wear;    // accessory id (5..8) or 0
  uint8_t decor;   // 1 blue cushion, 2 pink cushion, 3 rug, 4 bone, 5 kennel, or 0
};
int shopCount();
const Item& item(int i);
bool owned(int i);
// Buys (if affordable) or, if already owned, toggles/equips a decor item.
// Returns: 1 bought, 2 toggled, 0 not enough coins.
int buyOrToggle(int i);
bool decorActive(int i);
bool ownsAccessory(uint8_t acc);   // shop wearables (5..8)

}  // namespace progress
