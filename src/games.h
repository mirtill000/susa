// -----------------------------------------------------------------------------
//  games.h - two touch mini-games, pure logic (drawn by UiRenderer):
//    Catch  : tennis balls fall, drag the dog left/right to catch them (30 s).
//    Reflex : wait for the ball, tap as fast as you can (3 rounds, best ms).
//  Runs in the UI task only.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace games {

enum class Kind : uint8_t { None = 0, Catch, Reflex };
enum class Phase : uint8_t { Intro = 0, Running, Result };

constexpr int kMaxBalls = 4;
constexpr uint32_t kCatchMs = 30000;
constexpr int kReflexRounds = 3;

struct Ball {
  float x = 0, y = 0, vy = 0;
  bool active = false;
};

struct View {
  Kind kind = Kind::None;
  Phase phase = Phase::Intro;
  uint32_t phaseStartMs = 0;
  // Catch
  float dogX = 0;               // centre x of the dog (screen px)
  Ball balls[kMaxBalls];
  int caught = 0;
  int missed = 0;
  uint32_t lastHitMs = 0;
  // Reflex
  int round = 0;
  bool ballShown = false;
  uint32_t showAtMs = 0;
  uint32_t lastMs = 0;          // last reaction time
  uint32_t bestMs = 0;
  bool falseStart = false;
  // Result
  int score = 0;                // caught balls or best ms
  bool record = false;
};

struct Input {
  bool touching = false;
  int x = 0, y = 0;
  bool tapped = false;          // touch released quickly
  bool button = false;          // any button click
};

void start(Kind k, uint32_t nowMs, int screenW, int screenH);
// Returns true when the game has just finished (view().phase == Result).
bool update(uint32_t nowMs, const Input& in);
bool active();
void quit();
const View& view();
const char* name(Kind k);

}  // namespace games
