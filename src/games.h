// -----------------------------------------------------------------------------
//  games.h - the arcade room: seven touch mini-games, pure logic (drawn by
//  UiRenderer). Runs in the UI task only.
//    Catch  : tennis balls fall, drag Pepita left/right to catch them (30 s).
//    Reflex : wait for the ball, tap as fast as you can (3 rounds, best ms).
//    Orbit  : Pepita's aim spins round the dial, tap to throw at the bone.
//    Simon  : remember and repeat the sequence of the four coloured paws.
//    Dig    : find the buried bone, each hole tells how far it is (3 bones).
//    Runner : run in the park, tap to jump puddles and fences (60 s).
//    Rhythm : tap when the paw notes reach the ring, keep the combo.
//  Finished games give XP, golden kibble and count for the daily challenges.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace games {

enum class Kind : uint8_t { None = 0, Catch, Reflex, Orbit, Simon, Dig, Runner, Rhythm, Count };
enum class Phase : uint8_t { Intro = 0, Running, Result };

constexpr int kGameCount = (int)Kind::Count - 1;   // playable games
constexpr int kMaxBalls = 4;
constexpr uint32_t kCatchMs = 30000;
constexpr int kReflexRounds = 3;
constexpr int kOrbitThrows = 10;
constexpr int kSimonMax = 24;
constexpr int kDigN = 5;                 // 5x5 field
constexpr int kDigRounds = 3;
constexpr int kDigTries = 6;
constexpr uint32_t kRunnerMs = 60000;
constexpr int kRunnerObstacles = 4;
constexpr int kRhythmNotes = 24;
constexpr int kRhythmLive = 6;

struct Ball {
  float x = 0, y = 0, vy = 0;
  bool active = false;
};

struct Obstacle {
  float x = 0;
  uint8_t type = 0;     // 0 puddle, 1 fence, 2 bone (bonus, in the air)
  bool active = false;
  bool scored = false;
};

struct Note {
  float angle = 0;      // degrees, 0 = up
  uint32_t hitAtMs = 0; // when it reaches the ring
  uint8_t state = 0;    // 0 flying, 1 hit perfect, 2 hit good, 3 missed
  uint32_t resolvedMs = 0;
};

struct View {
  Kind kind = Kind::None;
  Phase phase = Phase::Intro;
  uint32_t phaseStartMs = 0;
  int score = 0;                // final score (meaning depends on the game)
  bool record = false;
  int coins = 0;                // golden kibble won
  uint32_t flashMs = 0;         // last hit / miss feedback
  bool flashGood = false;

  // Catch
  float dogX = 0;
  Ball balls[kMaxBalls];
  int caught = 0;
  int missed = 0;
  uint32_t lastHitMs = 0;
  // Reflex
  int round = 0;
  bool ballShown = false;
  uint32_t showAtMs = 0;
  uint32_t lastMs = 0;
  uint32_t bestMs = 0;
  bool falseStart = false;
  // Orbit
  float aim = 0;                // degrees, 0 = up, clockwise
  float aimSpeed = 120;         // deg/s
  float target = 90;
  float targetSize = 34;        // degrees of tolerance (full width)
  int throws = 0, hits = 0;
  float thrownAngle = 0;
  uint32_t thrownMs = 0;
  // Simon
  uint8_t seq[kSimonMax] = {0};
  int seqLen = 0;
  int seqPos = 0;               // playback / input position
  bool showing = false;         // playing back the sequence
  int lit = -1;                 // paw currently lit (0..3)
  uint32_t litUntilMs = 0;
  uint32_t nextStepMs = 0;
  // Dig
  int8_t dug[kDigN][kDigN] = {};  // -1 untouched, otherwise distance (0 = bone)
  int boneX = 0, boneY = 0;
  int digRound = 0;
  int digsLeft = kDigTries;
  bool digFound = false;
  uint32_t digNextMs = 0;
  // Runner
  float runnerY = 0;            // height above ground (px)
  float runnerVy = 0;
  float scroll = 0;             // ground scroll (px)
  float speed = 170;            // px/s
  Obstacle obs[kRunnerObstacles];
  int bones = 0;
  int passed = 0;
  bool crashed = false;
  // Rhythm
  Note notes[kRhythmLive];
  int notesSpawned = 0;
  int combo = 0, bestCombo = 0;
  int perfect = 0, good = 0, miss = 0;
  uint32_t beatMs = 620;
  uint32_t nextNoteMs = 0;
};

struct Input {
  bool touching = false;
  int x = 0, y = 0;
  bool tapped = false;          // touch went down this frame (x, y valid)
  bool button = false;          // any button click
};

void start(Kind k, uint32_t nowMs, int screenW, int screenH);
// Returns true when the game has just finished (view().phase == Result).
bool update(uint32_t nowMs, const Input& in);
bool active();
void quit();
const View& view();
const char* name(Kind k, bool italian = true);
const char* help(Kind k, bool italian = true);
const char* tag(Kind k);              // short id for Claude / stats ("catch"...)
uint8_t unlockLevel(Kind k);
int best(Kind k);                     // record (0 = none)
bool lowerIsBetter(Kind k);
// Geometry shared with the renderer.
constexpr int kRingR = 176;           // Orbit/Rhythm ring radius
constexpr int kDigCell = 56;
constexpr int kRunnerGround = 330;
constexpr int kRunnerDogX = 130;

}  // namespace games
