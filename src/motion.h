// -----------------------------------------------------------------------------
//  motion.h - the watch's accelerometer + gyroscope (M5.Imu, auto-detected by
//  M5Unified). Runs in the UI task only: poll() is called between frames
//  (~100 Hz), frame() once per UI frame.
//    - tilt      : low-passed gravity in screen coordinates (x right, y down),
//                  relative to a "neutral" pose captured by setNeutral()
//    - gestures  : shake, flick (with strength), double tap, gentle rocking,
//                  face down / face up, raise to look, wrist twist
//    - steps     : software pedometer (today / yesterday, saved in NVS)
//  Without an IMU present() is false: every feature that needs it hides itself
//  and the games fall back to touch.
//  Axis mapping (the sensor may be mounted rotated): setAxes(bits)
//    bit0 swap x/y, bit1 negate x, bit2 negate y, bit3 negate z  (serial "imu axes N")
// -----------------------------------------------------------------------------
#pragma once

#include <stdint.h>

namespace motion {

enum Gesture : uint16_t {
  kNone = 0,
  kShake = 1 << 0,       // 3+ strong jolts within a second
  kFlick = 1 << 1,       // quick wrist snap (strength in flickStrength)
  kDoubleTap = 1 << 2,   // two knocks on the glass
  kRock = 1 << 3,        // slow cradle-like rocking for a few seconds
  kFaceDown = 1 << 4,    // laid face down (and still)
  kFaceUp = 1 << 5,      // turned back up
  kRaise = 1 << 6,       // wrist raised to look at the screen
  kTwist = 1 << 7,       // wrist twisted and back
};

struct State {
  bool present = false;
  // Screen frame: x right, y down (towards the 6 o'clock), z out of the glass.
  float ax = 0, ay = 0, az = 1;      // specific force, g (flat face up = 0,0,+1)
  float gx = 0, gy = 0, gz = 0;      // deg/s
  float tiltX = 0, tiltY = 0;        // -1..1: right side down = +x, bottom edge down = +y
  float rawTiltX = 0, rawTiltY = 0;  // same, without the neutral offset
  float motionLevel = 0;             // 0..1 how much the watch is being moved
  bool faceDown = false;
  uint16_t events = 0;               // gestures detected since the previous frame()
  float flickStrength = 0;           // 0..1 of the last flick
  int flickDir = 0;                  // -1 left / +1 right (screen x) of the last flick
  uint32_t steps = 0;                // today
};

void begin();                          // after M5.begin()
void poll(uint32_t nowMs);             // sample the sensor (call often, UI task)
void frame(uint32_t nowMs);            // latch this frame's gestures into state().events
const State& state();
bool present();
const char* chipName();
inline bool has(uint16_t g) { return (state().events & g) != 0; }

void setNeutral();                     // current pose = tilt (0, 0)
void clearNeutral();

uint32_t stepsToday();                 // thread-safe reads (AI task)
uint32_t stepsYesterday();
uint32_t stepGoal();
void saveSteps();                      // flush to NVS (also done periodically)

void setAxes(uint8_t bits);
uint8_t axes();
void printDebug();                     // serial "imu"

// Feed one sample directly (host tests and the preview); units g and deg/s,
// already in the sensor frame (setAxes is applied).
void feed(uint32_t nowMs, float ax, float ay, float az, float gx, float gy, float gz);
void fakePresent(bool on);
// Serial tests: a gesture for the next frame, extra steps.
void inject(uint16_t gestures);
void addSteps(uint32_t n);

}  // namespace motion
