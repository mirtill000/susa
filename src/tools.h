// -----------------------------------------------------------------------------
//  tools.h - wrist tools: stopwatch, three kitchen timers, water counter
//  (per day, saved in NVS) and dice / coin. UI task only, except water().
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace tools {

enum class Tool : uint8_t { None = 0, Stopwatch, Timers, Water, Dice };

// Stopwatch
void swToggle(uint32_t nowMs);
void swLap(uint32_t nowMs);
void swReset();
bool swRunning();
uint32_t swMs(uint32_t nowMs);
int swLaps(uint32_t* out, int max);   // newest first

// Kitchen timers
constexpr int kTimers = 3;
struct Timer {
  bool active = false;
  uint32_t endMs = 0;
  uint32_t totalS = 0;
};
int timerStart(uint32_t seconds, uint32_t nowMs);   // slot or -1 if all busy
void timerCancel(int i);
Timer timer(int i);
int takeFinished(uint32_t nowMs, uint32_t& totalS); // slot that just rang, or -1

// Water
void begin();
void waterAdd(int delta);
uint8_t water();
constexpr uint8_t kWaterGoal = 8;

// Dice
void roll(uint32_t nowMs, bool coin);
uint8_t die(int i);          // 1..6 (coin: 1 = heads, 2 = tails in die(0))
bool coinMode();
uint32_t rolledMs();

}  // namespace tools
