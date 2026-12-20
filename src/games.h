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
//  v3.3 - motion games (tilt the watch; touch fallback without an IMU):
//    Maze     : roll the ball through the maze to the bone (3 levels, holes).
//    Balance  : Pepita balances a tower of treats on her nose.
//    Sled     : steer the sled downhill, dodge trees, grab kibble and gifts.
//    Frisbee  : flick the wrist to throw, land it in the zone (hold/release).
//    Says     : "Pepita says": do the move only when she says so.
//    Fireflies: move the net and catch the fireflies while they glow.
//    Steady   : keep the bubble inside the shrinking ring.
//  Finished games give XP, golden kibble and count for the daily challenges.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace games {

enum class Kind : uint8_t {
  None = 0, Catch, Reflex, Orbit, Simon, Dig, Runner, Rhythm,
  Maze, Balance, Sled, Frisbee, Says, Fireflies, Steady, Count
};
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
constexpr int kMazeMax = 7;
constexpr int kMazeLevels = 3;
constexpr uint32_t kMazeMs = 120000;
constexpr int kBalanceMax = 30;
constexpr uint32_t kSledMs = 45000;
constexpr int kSledThings = 10;
constexpr int kFrisbeeThrows = 5;
constexpr uint32_t kFrisbeeFlightMs = 1500;
constexpr int kSaysRounds = 20;
constexpr int kSaysErrors = 3;
constexpr int kFlies = 6;
constexpr uint32_t kFliesMs = 45000;
constexpr uint32_t kSteadyMaxMs = 60000;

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

struct Thing {            // sled: 0 tree, 1 kibble, 2 gift, 3 snowman
  float x = 0, y = 0;
  uint8_t type = 0;
  bool active = false;
};

struct Fly {
  float x = 0, y = 0, vx = 0, vy = 0;
  uint16_t phase = 0;
  bool gold = false;
  bool active = false;
  uint32_t caughtMs = 0;    // respawn delay / sparkle
  float hold = 0;           // seconds inside the net while glowing
};

enum class Move : uint8_t { Left = 0, Right, Forward, Shake, Twist, Count, None = 255 };

struct View {
  Kind kind = Kind::None;
  Phase phase = Phase::Intro;
  uint32_t phaseStartMs = 0;
  int score = 0;                // final score (meaning depends on the game)
  bool record = false;
  int coins = 0;                // golden kibble won
  int xp = 0;                   // XP earned (result screen)
  bool great = false;           // a great round (result screen)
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

  // ---- motion games ----
  float px = 0, py = 0, vx = 0, vy = 0;   // the ball / sled / net / bubble
  int lives = 0;
  // Maze
  uint8_t maze[kMazeMax][kMazeMax] = {};  // wall bits: N 1, E 2, S 4, W 8
  int mazeN = 5, mazeCell = 56, mazeX0 = 0, mazeY0 = 0;
  int mazeLevel = 0;
  int goalC = 0, goalR = 0;
  int8_t holes[4][2] = {};
  int holeCount = 0;
  uint32_t fellMs = 0, levelDoneMs = 0;
  // Balance
  float angle = 0, angVel = 0, wind = 0;
  uint32_t windUntilMs = 0, nextTreatMs = 0, droppedMs = 0;
  int stack = 0;
  // Sled
  Thing things[kSledThings];
  uint32_t stunUntilMs = 0;
  float sledScroll = 0;
  // Frisbee
  int discs = 0;
  float zoneMin = 0, zoneMax = 0;         // metres
  float discDist = 0, power = 0, windM = 0;
  uint32_t discMs = 0;                    // flight start (0 = aiming)
  bool charging = false, btnCharge = false;
  int lastPoints = -1;
  // Says
  Move cmd = Move::None;
  bool says = true;
  uint8_t saysState = 0;                  // 0 back to neutral, 1 command live, 2 feedback
  uint32_t cmdUntilMs = 0, holdSinceMs = 0;
  Move heldMove = Move::None;
  Move done = Move::None;
  int errors = 0, saysRound = 0;
  bool lastOk = false;
  // Fireflies
  Fly flies[kFlies];
  // Steady
  float ringR = 130, driftX = 0, driftY = 0;
  uint32_t outSinceMs = 0;
};

struct Input {
  bool touching = false;
  int x = 0, y = 0;
  bool tapped = false;          // touch went down this frame (x, y valid)
  bool button = false;          // any button click
  // Motion (v3.3)
  bool imu = false;             // a real accelerometer is present
  float tx = 0, ty = 0;         // tilt -1..1 (right side down = +x, bottom edge down = +y)
  uint16_t gestures = 0;        // motion::Gesture bits this frame
  float flick = 0;              // strength of this frame's flick (0..1)
  float motionLevel = 0;        // 0..1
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
bool needsMotion(Kind k);             // cannot be played without an IMU
bool tiltGame(Kind k);                // uses tilt (neutral pose captured at start)
// Geometry shared with the renderer.
constexpr int kRingR = 176;           // Orbit/Rhythm ring radius
constexpr int kDigCell = 56;
constexpr int kRunnerGround = 330;
constexpr int kRunnerDogX = 130;
constexpr int kSledY = 150;
constexpr int kFrisbeeGround = 330;
constexpr float kFrisbeeMaxM = 50;     // field length shown
constexpr int kFrisbeeX0 = 70, kFrisbeeX1 = 410;

}  // namespace games
