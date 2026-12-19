// -----------------------------------------------------------------------------
//  tools.cpp
// -----------------------------------------------------------------------------
#include "tools.h"

#include <Preferences.h>

#include "clock_service.h"

namespace tools {
namespace {

bool gSwRun = false;
uint32_t gSwStart = 0, gSwAcc = 0;
uint32_t gLaps[5] = {0};
int gLapN = 0;
Timer gTimers[kTimers];
volatile uint8_t gWater = 0;
int gWaterDay = -1;
uint8_t gDice[2] = {1, 1};
bool gCoin = false;
uint32_t gRolledMs = 0;

void saveWater() {
  Preferences p;
  if (!p.begin("tools", false)) return;
  p.putUChar("water", gWater);
  p.putInt("wday", gWaterDay);
  p.end();
}

}  // namespace

void begin() {
  Preferences p;
  if (p.begin("tools", true)) {
    gWater = p.getUChar("water", 0);
    gWaterDay = p.getInt("wday", -1);
    p.end();
  }
}

void swToggle(uint32_t now) {
  if (gSwRun) gSwAcc += now - gSwStart;
  else gSwStart = now;
  gSwRun = !gSwRun;
}
void swLap(uint32_t now) {
  if (!gSwRun) return;
  for (int i = 4; i > 0; --i) gLaps[i] = gLaps[i - 1];
  gLaps[0] = swMs(now);
  gLapN = min(5, gLapN + 1);
}
void swReset() {
  gSwRun = false;
  gSwAcc = 0;
  gLapN = 0;
}
bool swRunning() { return gSwRun; }
uint32_t swMs(uint32_t now) { return gSwAcc + (gSwRun ? now - gSwStart : 0); }
int swLaps(uint32_t* out, int max) {
  const int n = min(max, gLapN);
  for (int i = 0; i < n; ++i) out[i] = gLaps[i];
  return n;
}

int timerStart(uint32_t s, uint32_t now) {
  for (int i = 0; i < kTimers; ++i) {
    if (gTimers[i].active) continue;
    gTimers[i] = Timer{true, now + s * 1000UL, s};
    return i;
  }
  return -1;
}
void timerCancel(int i) {
  if (i >= 0 && i < kTimers) gTimers[i].active = false;
}
Timer timer(int i) { return gTimers[constrain(i, 0, kTimers - 1)]; }
int takeFinished(uint32_t now, uint32_t& totalS) {
  for (int i = 0; i < kTimers; ++i) {
    if (gTimers[i].active && (int32_t)(now - gTimers[i].endMs) >= 0) {
      gTimers[i].active = false;
      totalS = gTimers[i].totalS;
      return i;
    }
  }
  return -1;
}

void waterAdd(int d) {
  const int day = clk::dayNumber();
  if (day != gWaterDay) {
    gWaterDay = day;
    gWater = 0;
  }
  gWater = (uint8_t)constrain((int)gWater + d, 0, 30);
  saveWater();
}
uint8_t water() {
  const int day = clk::dayNumber();
  if (day >= 0 && day != gWaterDay) return 0;
  return gWater;
}

void roll(uint32_t now, bool coin) {
  gCoin = coin;
  gDice[0] = 1 + esp_random() % (coin ? 2 : 6);
  gDice[1] = 1 + esp_random() % 6;
  gRolledMs = now;
}
uint8_t die(int i) { return gDice[i & 1]; }
bool coinMode() { return gCoin; }
uint32_t rolledMs() { return gRolledMs; }

}  // namespace tools
