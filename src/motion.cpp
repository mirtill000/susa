// -----------------------------------------------------------------------------
//  motion.cpp - IMU service: tilt, gestures, pedometer (see motion.h)
// -----------------------------------------------------------------------------
#include "motion.h"

#include <math.h>
#include <string.h>

#ifndef MOTION_HOST
#include <M5Unified.h>
#include <Preferences.h>

#include "clock_service.h"
#endif

namespace motion {
namespace {

constexpr uint32_t kStepGoal = 6000;

State gS;
uint8_t gAxes = 0;
bool gFake = false;
uint16_t gPending = 0;
volatile uint16_t gInject = 0;
volatile uint32_t gInjectSteps = 0;
uint32_t gLastSampleMs = 0;
uint32_t gBootMs = 0;
bool gStarted = false;

// Low-passed gravity and neutral pose.
float gLx = 0, gLy = 0, gLz = 1;
float gNx = 0, gNy = 0;
float gPrevAx = 0, gPrevAy = 0, gPrevAz = 1;
float gMotion = 0;

// Shake
uint32_t gShakePeaks[4] = {0};
int gShakeIdx = 0;
bool gShakeArmed = true;
uint32_t gLastShakeMs = 0;
// Flick
bool gFlickOn = false;
float gFlickPeak = 0, gFlickPeakGz = 0;
uint32_t gFlickStartMs = 0, gLastFlickMs = 0;
// Twist
int gTwistSign = 0;
uint32_t gTwistMs = 0, gLastTwistMs = 0;
// Double tap
uint32_t gTapMs = 0, gLastTapMs = 0, gLastDoubleMs = 0;
// Rocking (per axis: slow mean, sign, half-cycles)
struct Rock {
  float mean = 0;
  int sign = 0;
  float amp = 0;
  uint32_t lastCrossMs = 0;
  int halves = 0;
};
Rock gRock[2];
uint32_t gLastRockMs = 0;
// Face down / up
uint32_t gDownSinceMs = 0, gUpSinceMs = 0;
// Raise: history of the screen-normal component, every 50 ms
float gNzHist[24] = {0};
int gNzIdx = 0;
uint32_t gNzNextMs = 0;
uint32_t gRaiseStillMs = 0, gLastRaiseMs = 0;
float gGyroPeak1s = 0;
uint32_t gGyroPeakMs = 0;
// Pedometer
float gStepMean = 1, gStepLp = 0;
bool gStepArmed = false;
uint32_t gLastStepMs = 0;
int gStepRun = 0;
volatile uint32_t gStepsToday = 0, gStepsYesterday = 0;
uint32_t gSavedSteps = 0, gLastSaveMs = 0;
int gStepDay = -1;
uint32_t gNextDayCheckMs = 0;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lpk(float dt, float tau) { return dt <= 0 ? 0 : (dt >= tau ? 1 : dt / tau); }

void emit(uint16_t g) {
  if (gS.present && (int32_t)(gLastSampleMs - gBootMs) > 1500) gPending |= g;
}

void mapAxes(float& x, float& y, float& z) {
  if (gAxes & 1) { const float t = x; x = y; y = t; }
  if (gAxes & 2) x = -x;
  if (gAxes & 4) y = -y;
  if (gAxes & 8) z = -z;
}

void stepCounted(int n) {
  gStepsToday += n;
  gS.steps = gStepsToday;
}

void pedometer(uint32_t now, float dt, float mag) {
  gStepMean += (mag - gStepMean) * lpk(dt, 1.0f);
  gStepLp += ((mag - gStepMean) - gStepLp) * lpk(dt, 0.05f);
  if (gS.faceDown) return;
  if (now - gLastStepMs > 2000) gStepRun = 0;
  if (gStepLp < -0.04f) gStepArmed = true;
  if (!gStepArmed || gStepLp < 0.10f || gStepLp > 1.2f) return;
  if (now - gLastStepMs < 280) return;
  gStepArmed = false;
  const uint32_t gap = now - gLastStepMs;
  gLastStepMs = now;
  if (now - gLastShakeMs < 1500) {   // shaking is not walking
    gStepRun = 0;
    return;
  }
  gStepRun = (gap <= 1800) ? gStepRun + 1 : 1;
  // Only a regular rhythm counts: the first 6 steps are confirmed together.
  if (gStepRun == 6) stepCounted(6);
  else if (gStepRun > 6) stepCounted(1);
}

void detectShake(uint32_t now, float dev) {
  if (gShakeArmed && dev > 0.9f) {
    gShakeArmed = false;
    gShakePeaks[gShakeIdx] = now;
    gShakeIdx = (gShakeIdx + 1) % 4;
    // 3 peaks within ~1 s
    const uint32_t oldest = gShakePeaks[(gShakeIdx + 1) % 4];
    if (oldest && now - oldest < 1000 && now - gLastShakeMs > 1200) {
      gLastShakeMs = now;
      emit(kShake);
    }
  } else if (dev < 0.35f) {
    gShakeArmed = true;
  }
}

void detectFlickTwist(uint32_t now, float gx, float gy, float gz) {
  const float side = sqrtf(gy * gy + gz * gz);
  const float ax = fabsf(gx);
  // Flick: a quick snap round y/z (throwing), strength from the peak rate.
  if (!gFlickOn) {
    if (side > 260 && side > ax && now - gLastFlickMs > 450) {
      gFlickOn = true;
      gFlickStartMs = now;
      gFlickPeak = side;
      gFlickPeakGz = gz;
    }
  } else {
    if (side > gFlickPeak) {
      gFlickPeak = side;
      gFlickPeakGz = gz;
    }
    if (side < 120 || now - gFlickStartMs > 600) {
      gFlickOn = false;
      if (now - gFlickStartMs >= 30 && now - gLastShakeMs > 400) {
        gLastFlickMs = now;
        gS.flickStrength = clampf((gFlickPeak - 220) / 900.0f, 0.05f, 1.0f);
        gS.flickDir = gFlickPeakGz > 0 ? -1 : 1;
        emit(kFlick);
      }
    }
  }
  // Twist: roll round the forearm (screen x) one way and back.
  if (ax > 220 && ax > 1.4f * side) {
    const int sgn = gx > 0 ? 1 : -1;
    if (gTwistSign == -sgn && now - gTwistMs < 700 && now - gLastTwistMs > 1000) {
      gLastTwistMs = now;
      gTwistSign = 0;
      emit(kTwist);
    } else if (gTwistSign != sgn) {
      gTwistSign = sgn;
      gTwistMs = now;
    }
  }
  if (gTwistSign && now - gTwistMs > 700) gTwistSign = 0;
}

void detectTap(uint32_t now, float jerk, float gyro) {
  if (jerk < 0.45f || gyro > 150 || gMotion > 0.45f || now - gLastShakeMs < 800) return;
  if (now - gLastTapMs < 90) return;   // same knock ringing
  if (gTapMs && now - gTapMs >= 110 && now - gTapMs <= 500 && now - gLastDoubleMs > 800) {
    gLastDoubleMs = now;
    gTapMs = 0;
    emit(kDoubleTap);
  } else {
    gTapMs = now;
  }
  gLastTapMs = now;
}

void detectRock(uint32_t now, float dt, float dev) {
  const float v[2] = {gS.rawTiltX, gS.rawTiltY};
  for (int i = 0; i < 2; ++i) {
    Rock& r = gRock[i];
    r.mean += (v[i] - r.mean) * lpk(dt, 2.5f);
    const float d = v[i] - r.mean;
    r.amp = fmaxf(r.amp, fabsf(d));
    const int sgn = d > 0.025f ? 1 : (d < -0.025f ? -1 : 0);
    if (!sgn || sgn == r.sign) {
      if (now - r.lastCrossMs > 1800) r.halves = 0;
      continue;
    }
    const uint32_t half = now - r.lastCrossMs;
    const bool ok = r.sign != 0 && half >= 300 && half <= 1800 && r.amp > 0.05f && r.amp < 0.6f;
    r.halves = ok ? r.halves + 1 : 0;
    r.sign = sgn;
    r.lastCrossMs = now;
    r.amp = 0;
    if (r.halves >= 6 && now - gLastRockMs > 8000) {
      gLastRockMs = now;
      r.halves = 0;
      emit(kRock);
    }
  }
  // Jolts and walking (regular steps) are not rocking.
  if (dev > 0.45f || gStepRun >= 3) gRock[0].halves = gRock[1].halves = 0;
}

void detectFace(uint32_t now, float nz, float gyro) {
  if (!gS.faceDown) {
    if (nz < -0.8f && gyro < 40) {
      if (!gDownSinceMs) gDownSinceMs = now;
      if (now - gDownSinceMs > 1200) {
        gS.faceDown = true;
        gUpSinceMs = 0;
        emit(kFaceDown);
      }
    } else {
      gDownSinceMs = 0;
    }
  } else {
    if (nz > -0.3f) {
      if (!gUpSinceMs) gUpSinceMs = now;
      if (now - gUpSinceMs > 250) {
        gS.faceDown = false;
        gDownSinceMs = 0;
        emit(kFaceUp);
      }
    } else {
      gUpSinceMs = 0;
    }
  }
}

void detectRaise(uint32_t now, float nz, float gyro) {
  if (gyro > gGyroPeak1s || now - gGyroPeakMs > 1000) {
    gGyroPeak1s = gyro;
    gGyroPeakMs = now;
  }
  if ((int32_t)(now - gNzNextMs) >= 0) {
    gNzNextMs = now + 50;
    gNzHist[gNzIdx] = nz;
    gNzIdx = (gNzIdx + 1) % 24;
  }
  if (gyro > 45) {
    gRaiseStillMs = now;
    return;
  }
  if (now - gRaiseStillMs < 150 || now - gLastRaiseMs < 2500 || nz < 0.55f) return;
  float lo = 1;
  for (int i = 0; i < 20; ++i) lo = fminf(lo, gNzHist[(gNzIdx + 23 - i) % 24]);
  if (lo < 0.2f && gGyroPeak1s > 70 && now - gGyroPeakMs < 1200) {
    gLastRaiseMs = now;
    emit(kRaise);
  }
}

#ifndef MOTION_HOST
void loadSteps() {
  Preferences p;
  if (!p.begin("motion", true)) return;
  gAxes = p.getUChar("ax", 0);
  gStepDay = p.getInt("day", -1);
  gStepsToday = p.getUInt("st", 0);
  gStepsYesterday = p.getUInt("sy", 0);
  p.end();
  gSavedSteps = gStepsToday;
  gS.steps = gStepsToday;
}
#endif

void checkDay(uint32_t now) {
  if ((int32_t)(now - gNextDayCheckMs) < 0) return;
  gNextDayCheckMs = now + 5000;
#ifndef MOTION_HOST
  const int d = clk::dayNumber();
  if (d >= 0 && d != gStepDay) {
    if (gStepDay >= 0) gStepsYesterday = (d == gStepDay + 1) ? gStepsToday : 0;
    gStepsToday = 0;
    gS.steps = 0;
    gStepDay = d;
    gSavedSteps = UINT32_MAX;  // force a save
  }
  if (gStepsToday != gSavedSteps &&
      (gStepsToday - gSavedSteps >= 250 || now - gLastSaveMs > 10 * 60000UL || gSavedSteps == UINT32_MAX)) {
    saveSteps();
  }
#endif
}

}  // namespace

void begin() {
  gBootMs = 0;
  gStarted = true;
#ifndef MOTION_HOST
  loadSteps();
  gS.present = M5.Imu.isEnabled();
  Serial.printf("[motion] IMU %s (axes %u)\n", chipName(), gAxes);
#endif
}

void feed(uint32_t now, float ax, float ay, float az, float gx, float gy, float gz) {
  if (!gBootMs) gBootMs = now ? now : 1;
  mapAxes(ax, ay, az);
  mapAxes(gx, gy, gz);
  const float dt = gLastSampleMs ? fminf(0.1f, (now - gLastSampleMs) / 1000.0f) : 0.01f;
  gLastSampleMs = now;
  gS.ax = ax; gS.ay = ay; gS.az = az;
  gS.gx = gx; gS.gy = gy; gS.gz = gz;

  const float mag = sqrtf(ax * ax + ay * ay + az * az);
  const float dev = fabsf(mag - 1.0f);
  const float gyro = sqrtf(gx * gx + gy * gy + gz * gz);
  const float jerk = sqrtf((ax - gPrevAx) * (ax - gPrevAx) + (ay - gPrevAy) * (ay - gPrevAy) +
                           (az - gPrevAz) * (az - gPrevAz));
  gPrevAx = ax; gPrevAy = ay; gPrevAz = az;

  // Gravity: slower when the watch is jolted, so a knock does not move the tilt.
  const float k = lpk(dt, dev > 0.3f ? 0.35f : 0.09f);
  gLx += (ax - gLx) * k;
  gLy += (ay - gLy) * k;
  gLz += (az - gLz) * k;
  const float gl = fmaxf(0.2f, sqrtf(gLx * gLx + gLy * gLy + gLz * gLz));
  const float nx = gLx / gl, ny = gLy / gl, nz = gLz / gl;
  gS.rawTiltX = clampf(-nx, -1, 1);
  gS.rawTiltY = clampf(-ny, -1, 1);
  gS.tiltX = clampf(gS.rawTiltX - gNx, -1, 1);
  gS.tiltY = clampf(gS.rawTiltY - gNy, -1, 1);
  gMotion += (clampf(gyro / 250.0f + dev * 1.5f, 0, 1) - gMotion) * lpk(dt, 0.4f);
  gS.motionLevel = gMotion;

  detectShake(now, dev);
  detectFlickTwist(now, gx, gy, gz);
  detectTap(now, jerk, gyro);
  detectRock(now, dt, dev);
  detectFace(now, nz, gyro);
  detectRaise(now, nz, gyro);
  pedometer(now, dt, mag);
}

void poll(uint32_t now) {
#ifndef MOTION_HOST
  if (!gS.present || gFake) return;
  if (now - gLastSampleMs < 8) return;
  if (!M5.Imu.update()) return;
  const auto& d = M5.Imu.getImuData();
  feed(now, d.accel.x, d.accel.y, d.accel.z, d.gyro.x, d.gyro.y, d.gyro.z);
#else
  (void)now;
#endif
}

void frame(uint32_t now) {
  gS.events = gPending | gInject;
  gPending = 0;
  gInject = 0;
  if (gInjectSteps) {
    stepCounted((int)gInjectSteps);
    gInjectSteps = 0;
  }
  if (gS.events & kFaceDown) gS.faceDown = true;
  if (gS.events & kFaceUp) gS.faceDown = false;
  checkDay(now);
}

const State& state() { return gS; }
bool present() { return gS.present; }

const char* chipName() {
#ifndef MOTION_HOST
  if (gFake) return "fake";
  switch (M5.Imu.getType()) {
    case m5::imu_none: return "none";
    case m5::imu_sh200q: return "SH200Q";
    case m5::imu_mpu6050: return "MPU6050";
    case m5::imu_mpu6886: return "MPU6886";
    case m5::imu_mpu9250: return "MPU9250";
    case m5::imu_bmi270: return "BMI270";
    case m5::imu_lsm6ds3trc: return "LSM6DS3TR-C";
    default: return "unknown";
  }
#else
  return gS.present ? "fake" : "none";
#endif
}

void setNeutral() {
  gNx = gS.rawTiltX;
  gNy = gS.rawTiltY;
  // A watch on the wrist is often held a little towards you: keep it, but a
  // near-vertical pose would leave no range, so cap the offset.
  gNx = clampf(gNx, -0.5f, 0.5f);
  gNy = clampf(gNy, -0.5f, 0.5f);
}
void clearNeutral() { gNx = gNy = 0; }

uint32_t stepsToday() { return gStepsToday; }
uint32_t stepsYesterday() { return gStepsYesterday; }
uint32_t stepGoal() { return kStepGoal; }

void saveSteps() {
#ifndef MOTION_HOST
  Preferences p;
  if (!p.begin("motion", false)) return;
  p.putInt("day", gStepDay);
  p.putUInt("st", gStepsToday);
  p.putUInt("sy", gStepsYesterday);
  p.end();
  gSavedSteps = gStepsToday;
  gLastSaveMs = millis();
#endif
}

void setAxes(uint8_t bits) {
  gAxes = bits & 15;
#ifndef MOTION_HOST
  Preferences p;
  if (p.begin("motion", false)) {
    p.putUChar("ax", gAxes);
    p.end();
  }
#endif
}
uint8_t axes() { return gAxes; }

void printDebug() {
#ifndef MOTION_HOST
  Serial.printf("IMU        : %s, axes %u, tilt x %+.2f y %+.2f (raw %+.2f %+.2f), %s\n", chipName(), gAxes,
                gS.tiltX, gS.tiltY, gS.rawTiltX, gS.rawTiltY, gS.faceDown ? "face down" : "face up");
  Serial.printf("             accel %+.2f %+.2f %+.2f g  gyro %+.0f %+.0f %+.0f dps  motion %.2f\n", gS.ax,
                gS.ay, gS.az, gS.gx, gS.gy, gS.gz, gS.motionLevel);
  Serial.printf("Steps      : today %u, yesterday %u (goal %u)\n", (unsigned)gStepsToday,
                (unsigned)gStepsYesterday, (unsigned)kStepGoal);
  Serial.println(F("             tilt the right side down: x must go +; the bottom edge down: y must go +"));
  Serial.println(F("             wrong? 'imu axes N' (bit0 swap x/y, bit1 -x, bit2 -y, bit3 -z)"));
#endif
}

void inject(uint16_t g) { gInject = gInject | g; }
void addSteps(uint32_t n) { gInjectSteps = gInjectSteps + n; }

void fakePresent(bool on) {
  gFake = on;
  gS.present = on;
}

}  // namespace motion
