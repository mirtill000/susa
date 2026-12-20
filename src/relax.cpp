// -----------------------------------------------------------------------------
//  relax.cpp - see relax.h. All sounds are small synthesisers: filtered noise
//  shaped by slow envelopes (rain, sea, fire, pink noise), a generative
//  pentatonic music box with a short echo (lullaby) and a soft pad that rises
//  and falls with the breathing guide.
// -----------------------------------------------------------------------------
#include "relax.h"

#include <math.h>
#include <string.h>
#include <strings.h>

#include <new>

#ifdef ARDUINO
#include <M5Unified.h>
#include <esp_heap_caps.h>
#endif

namespace relax {
namespace {

constexpr int kRate = 16000;
constexpr int kBlock = 4000;  // 250 ms
constexpr int kChannel = 7;
constexpr float kPi = 3.14159265f;
constexpr uint32_t kFadeInMs = 2500, kFadeOutMs = 3000, kSleepFadeMs = 45000;

volatile uint8_t gReq = 0xFF;  // pending request from another task (Count = stop)
bool gOn = false;
Sound gSound = Sound::Rain;
uint32_t gStartMs = 0;
uint16_t gTimerMin = 0;
uint32_t gTimerEndMs = 0;
uint8_t gVol = 2;
float gLevel = 0;

// fade: gain moves towards target at a fixed rate per sample
float gGain = 0, gTarget = 0, gStep = 0;
bool gFadeOut = false;

int16_t* gBuf[3] = {nullptr, nullptr, nullptr};
int gNext = 0;

// ---- DSP helpers --------------------------------------------------------------------------
uint32_t gRng = 0x12345678u;
inline uint32_t rnd() {
  gRng ^= gRng << 13;
  gRng ^= gRng >> 17;
  gRng ^= gRng << 5;
  return gRng;
}
inline float white() { return (int32_t)rnd() * (1.0f / 2147483648.0f); }  // -1..1
inline float urand() { return (rnd() >> 8) * (1.0f / 16777216.0f); }      // 0..1
inline float coef(float hz) { return 1.0f - expf(-2.0f * kPi * hz / kRate); }

struct Pink {  // Paul Kellet's filter
  float b[7] = {0};
  float next() {
    const float w = white();
    b[0] = 0.99886f * b[0] + w * 0.0555179f;
    b[1] = 0.99332f * b[1] + w * 0.0750759f;
    b[2] = 0.96900f * b[2] + w * 0.1538520f;
    b[3] = 0.86650f * b[3] + w * 0.3104856f;
    b[4] = 0.55000f * b[4] + w * 0.5329522f;
    b[5] = -0.7616f * b[5] - w * 0.0168980f;
    const float p = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362f;
    b[6] = w * 0.115926f;
    return p * 0.11f;
  }
};

struct Brown {
  float y = 0;
  float next() {
    y = (y + 0.02f * white()) / 1.02f;
    return y * 3.5f;
  }
};

struct LP {
  float y = 0;
  float run(float x, float a) { return y += a * (x - y); }
};

float gSin[1024];
inline float sinT(uint32_t ph) { return gSin[ph >> 22]; }
inline uint32_t inc(float hz) { return (uint32_t)(hz * (4294967296.0f / kRate)); }

// ---- Generators -----------------------------------------------------------------------------
struct Drop {
  float amp = 0, env = 0, decay = 0, tone = 0;
  uint32_t ph = 0, dph = 0;
};

struct Rain {
  Pink pink;
  Brown brown;
  LP hp, lp, lpR, gust;
  Drop d[10];
  float gustT = 0.6f;
  uint32_t gustLeft = 0;
  float sample() {
    if (gustLeft-- == 0) {  // a new gust level every few seconds
      gustT = 0.45f + 0.55f * urand();
      gustLeft = kRate * (2 + rnd() % 6);
    }
    const float g = gust.run(gustT, 0.00003f);
    const float p = pink.next();
    float hiss = p - hp.run(p, coef(500));
    hiss = lp.run(hiss, coef(4500)) * (0.55f + 0.45f * g);
    float s = hiss * 1.3f + lpR.run(brown.next(), coef(120)) * 0.35f;
    if (urand() < (18.0f + 40.0f * g) / kRate) {  // a drop on a leaf / the window
      for (auto& x : d) {
        if (x.env < 0.01f) {
          x.amp = 0.08f + 0.35f * urand() * urand();
          x.env = 1;
          x.decay = expf(-1.0f / (kRate * (0.002f + 0.01f * urand())));
          x.tone = urand() < 0.35f ? 0.5f : 0;
          x.dph = inc(1400 + 2600 * urand());
          x.ph = 0;
          break;
        }
      }
    }
    for (auto& x : d) {
      if (x.env < 0.01f) continue;
      s += x.amp * x.env * ((1 - x.tone) * white() * 0.8f + x.tone * sinT(x.ph));
      x.ph += x.dph;
      x.env *= x.decay;
    }
    return s * 1.25f;
  }
};

struct Waves {
  Brown brown;
  Pink pink;
  LP lp, lp2, foamHp;
  float t = 0, period = 9;
  float sample() {
    t += 1.0f / kRate;
    if (t >= period) {
      t = 0;
      period = 7.0f + 5.0f * urand();
    }
    const float ph = t / period;
    float e;  // swell, break, withdraw
    if (ph < 0.55f) {
      const float u = ph / 0.55f;
      e = 0.18f + 0.45f * u * u * (3 - 2 * u);
    } else if (ph < 0.62f) {
      const float u = (ph - 0.55f) / 0.07f;
      e = 0.63f + 0.37f * u;
    } else {
      e = 0.15f + 0.85f * expf(-(ph - 0.62f) * period / 1.6f);
    }
    const float body = lp.run(brown.next(), coef(180 + 1800 * e * e)) * (0.25f + 0.9f * e);
    float foam = 0;
    if (ph > 0.57f) {
      const float since = (ph - 0.57f) * period;  // seconds since the wave broke
      const float f = (1.0f - expf(-since / 0.35f)) * expf(-since / 2.2f);
      const float p = pink.next();
      foam = lp2.run(p - foamHp.run(p, coef(900)), coef(5000)) * f * 1.1f;
    }
    return (body + foam) * 0.95f;
  }
};

struct Noise {
  Pink pink;
  LP lp;
  float sample() { return lp.run(pink.next(), coef(3000)) * 0.8f; }
};

struct Fire {
  Brown brown;
  LP roar, flick, crackHp, popLp;
  float flickT = 0.7f;
  uint32_t flickLeft = 0;
  int burst = 0;  // clicks left in the current crackle
  uint32_t gap = 0;
  float clickEnv = 0, clickAmp = 0;
  float popEnv = 0;
  uint32_t popPh = 0, popDph = 0;
  float sample() {
    if (flickLeft-- == 0) {
      flickT = 0.5f + 0.5f * urand();
      flickLeft = kRate / 4 + rnd() % (kRate / 2);
    }
    const float fl = flick.run(flickT, 0.0004f);
    float s = roar.run(brown.next(), coef(220)) * 0.9f * fl;
    // crackles: bursts of tiny clicks
    if (burst == 0 && urand() < 7.0f / kRate) burst = 1 + rnd() % 7;
    if (burst > 0) {
      if (gap == 0) {
        clickEnv = 1;
        clickAmp = 0.15f + 0.5f * urand();
        gap = kRate / 400 + rnd() % (kRate / 60);
        --burst;
      } else {
        --gap;
      }
    }
    if (clickEnv > 0.003f) {
      const float n = white();
      s += (n - crackHp.run(n, coef(1500))) * clickEnv * clickAmp;
      clickEnv *= 0.93f;
    }
    // pops: a lower thump now and then
    if (popEnv < 0.01f && urand() < 0.6f / kRate) {
      popEnv = 1;
      popDph = inc(110 + 120 * urand());
    }
    if (popEnv > 0.01f) {
      s += (sinT(popPh) * 0.5f + popLp.run(white(), coef(900)) * 0.6f) * popEnv * 0.6f;
      popPh += popDph;
      popEnv *= 0.9985f;
    }
    return s * 1.1f;
  }
};

struct Voice {
  uint32_t ph = 0, dph = 0, ph2 = 0, ph3 = 0;
  float env = 0, amp = 0, decay = 0;
};

struct Lullaby {
  // C major pentatonic, G4 .. E6
  static constexpr float kNotes[11] = {392.0f, 440.0f, 523.3f, 587.3f, 659.3f, 784.0f,
                                       880.0f, 1046.5f, 1174.7f, 1318.5f, 1568.0f};
  static constexpr float kBass[4] = {130.8f, 98.0f, 110.0f, 87.3f};  // C G A F
  Voice v[8];
  int idx = 4, step = 0, bar = 0;
  uint32_t nextNote = 0, clock = 0;
  int16_t* echo = nullptr;
  int echoPos = 0;
  static constexpr int kEcho = 3600;  // 225 ms
  void strike(float hz, float amp, float tau) {
    Voice* best = &v[0];
    for (auto& x : v) {
      if (x.env < best->env) best = &x;
    }
    best->dph = inc(hz);
    best->ph = best->ph2 = best->ph3 = 0;
    best->env = 1;
    best->amp = amp;
    best->decay = expf(-1.0f / (kRate * tau));
  }
  void beat() {
    const int len = 8;
    if (step % 4 == 0) strike(kBass[(bar / 2) % 4], 0.22f, 2.6f);
    if (step == len - 1) {
      idx = urand() < 0.5f ? 2 : 7;  // phrase ends on C
    } else if (urand() < 0.12f) {
      ++step;
      return;  // rest
    } else {
      int d = (int)(rnd() % 5) - 2;
      if (d == 0) d = urand() < 0.5f ? -1 : 1;
      idx += d;
      if (idx < 0) idx = 1;
      if (idx > 10) idx = 9;
    }
    strike(kNotes[idx], 0.30f, 1.3f);
    if (urand() < 0.2f && idx >= 3) strike(kNotes[idx - 2], 0.16f, 1.1f);  // a soft third
    if (++step >= len) {
      step = 0;
      ++bar;
    }
  }
  float sample() {
    if (clock++ >= nextNote) {
      beat();
      nextNote = clock + (uint32_t)(kRate * (urand() < 0.15f ? 1.05f : 0.7f));
    }
    float s = 0;
    for (auto& x : v) {
      if (x.env < 0.0005f) continue;
      const float e = x.env;
      s += x.amp * e * (sinT(x.ph) + 0.25f * e * e * sinT(x.ph2) + 0.12f * e * e * e * sinT(x.ph3));
      x.ph += x.dph;
      x.ph2 += x.dph * 2;
      x.ph3 += (uint32_t)(x.dph * 5.4f);
      x.env *= x.decay;
    }
    if (echo) {  // a short echo: the music box sounds like in a room
      const float e = echo[echoPos] * (1.0f / 32768.0f);
      s += e * 0.35f;
      echo[echoPos] = (int16_t)(fmaxf(-1, fminf(1, s)) * 32767.0f * 0.8f);
      if (++echoPos >= kEcho) echoPos = 0;
    }
    return s * 0.7f;
  }
};
constexpr float Lullaby::kNotes[11];
constexpr float Lullaby::kBass[4];

struct Breath {
  Pink pink;
  LP air, airHp, airGain;
  uint32_t ph1 = 0, ph2 = 0, ph3 = 0, bell = 0, bellDph = 0;
  float bellEnv = 0;
  int lastStage = -1;
  uint32_t n = 0;
  float sample() {
    int st;
    const float t = (float)(n++) / kRate;
    const float cyc = fmodf(t, 19.0f);
    float amp, pitch;
    if (cyc < 4) {  // inhale: rise
      const float u = cyc / 4;
      st = 0, amp = 0.15f + 0.85f * u, pitch = 1.0f + 0.06f * u;
    } else if (cyc < 11) {  // hold
      st = 1, amp = 0.55f + 0.05f * sinf(t * 3.0f), pitch = 1.06f;
    } else {  // exhale: fall
      const float u = (cyc - 11) / 8;
      st = 2, amp = 1.0f - 0.9f * u, pitch = 1.06f - 0.1f * u;
    }
    if (st != lastStage) {
      lastStage = st;
      bellEnv = 1;
      bellDph = inc(st == 0 ? 1046.5f : st == 1 ? 1318.5f : 784.0f);
    }
    float s = 0.18f * amp * (sinT(ph1) + 0.6f * sinT(ph2) + 0.3f * sinT(ph3));
    ph1 += inc(220.0f * pitch);
    ph2 += inc(329.6f * pitch);
    ph3 += inc(440.0f * pitch * 1.003f);
    const float p = pink.next();
    const float breathAir = air.run(p - airHp.run(p, coef(300)), coef(st == 2 ? 1500 : 2500));
    s += breathAir * airGain.run(st == 1 ? 0.05f : 0.35f * amp, 0.0006f);
    if (bellEnv > 0.001f) {
      s += 0.18f * bellEnv * sinT(bell);
      bell += bellDph;
      bellEnv *= 0.99985f;
    }
    return s * 1.4f;
  }
};

union Gen {
  Rain rain;
  Waves waves;
  Noise noise;
  Fire fire;
  Lullaby lullaby;
  Breath breath;
  Gen() {}
};
Gen gGen;
int16_t gEcho[Lullaby::kEcho];

void resetGen(Sound s) {
  switch (s) {
    case Sound::Rain: new (&gGen.rain) Rain(); break;
    case Sound::Waves: new (&gGen.waves) Waves(); break;
    case Sound::Noise: new (&gGen.noise) Noise(); break;
    case Sound::Fire: new (&gGen.fire) Fire(); break;
    case Sound::Lullaby:
      new (&gGen.lullaby) Lullaby();
      memset(gEcho, 0, sizeof(gEcho));
      gGen.lullaby.echo = gEcho;
      break;
    default: new (&gGen.breath) Breath(); break;
  }
}

inline float genSample(Sound s) {
  switch (s) {
    case Sound::Rain: return gGen.rain.sample();
    case Sound::Waves: return gGen.waves.sample();
    case Sound::Noise: return gGen.noise.sample();
    case Sound::Fire: return gGen.fire.sample();
    case Sound::Lullaby: return gGen.lullaby.sample();
    default: return gGen.breath.sample();
  }
}

const float kVol[4] = {0, 0.30f, 0.50f, 0.75f};

// Fills one block; returns false once a fade-out reached silence.
bool fill(int16_t* out, int n) {
  float sum = 0;
  const float vol = kVol[gVol];
  for (int i = 0; i < n; ++i) {
    if (gGain != gTarget) {
      gGain += gStep;
      if ((gStep > 0 && gGain >= gTarget) || (gStep < 0 && gGain <= gTarget)) gGain = gTarget;
    }
    float x = genSample(gSound) * gGain * vol;
    // soft clip
    if (x > 1.0f) x = 1.0f;
    if (x < -1.0f) x = -1.0f;
    x = x * (1.5f - 0.5f * x * x);
    out[i] = (int16_t)(x * 32000.0f);
    sum += x * x;
  }
  gLevel = sqrtf(sum / n) / (vol > 0 ? vol : 1) * 2.0f;
  if (gLevel > 1) gLevel = 1;
  return !(gFadeOut && gGain <= 0.0f);
}

void fadeTo(float target, uint32_t ms) {
  gTarget = target;
  const float samples = ms * (kRate / 1000.0f);
  gStep = samples > 0 ? (target - gGain) / samples : target - gGain;
}

bool tablesReady() {
  static bool ok = false;
  if (!ok) {
    for (int i = 0; i < 1024; ++i) gSin[i] = sinf(i * 2 * kPi / 1024);
    ok = true;
  }
  return ok;
}

}  // namespace

void begin() {
  tablesReady();
  for (int i = 0; i < 3; ++i) {
#ifdef ARDUINO
    gBuf[i] = (int16_t*)heap_caps_malloc(kBlock * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!gBuf[i]) gBuf[i] = (int16_t*)heap_caps_malloc(kBlock * sizeof(int16_t), MALLOC_CAP_SPIRAM);
#else
    gBuf[i] = new int16_t[kBlock];
#endif
  }
}

void start(Sound s, uint32_t now) {
  if ((int)s >= kSoundCount) return;
  tablesReady();
  const bool same = gOn && s == gSound && !gFadeOut;
  if (same) return;
  if (!gOn || s != gSound) {
    gSound = s;
    resetGen(s);
    gGain = 0;
  }
  gOn = true;
  gFadeOut = false;
  gStartMs = now;
  fadeTo(1.0f, kFadeInMs);
  if (gTimerMin) gTimerEndMs = now + gTimerMin * 60000UL;
}

void stop(uint32_t now, bool fade) {
  (void)now;
  if (!gOn) return;
  if (fade) {
    gFadeOut = true;
    fadeTo(0.0f, kFadeOutMs);
    return;
  }
  gOn = false;
  gFadeOut = false;
  gGain = 0;
#ifdef ARDUINO
  M5.Speaker.stop(kChannel);
#endif
}

bool playing() { return gOn && !gFadeOut; }
bool fadingOut() { return gOn && gFadeOut; }
Sound sound() { return gSound; }

void request(Sound s) { gReq = (uint8_t)s; }

void cycleTimer(uint32_t now) {
  gTimerMin = gTimerMin == 0 ? 15 : gTimerMin == 15 ? 30 : gTimerMin == 30 ? 60 : 0;
  gTimerEndMs = now + gTimerMin * 60000UL;
}
uint16_t timerMin() { return gTimerMin; }
uint32_t remainingS(uint32_t now) {
  if (!gTimerMin || !gOn) return gTimerMin * 60UL;
  const int32_t left = (int32_t)(gTimerEndMs - now);
  return left > 0 ? (uint32_t)left / 1000 : 0;
}

void cycleVolume() { gVol = gVol >= 3 ? 1 : gVol + 1; }
uint8_t volume() { return gVol; }
float level() { return gOn ? gLevel : 0; }

float breath(uint32_t now, int& stage, float& left) {
  const float t = fmodf((now - gStartMs) / 1000.0f, 19.0f);
  if (t < 4) {
    stage = 0;
    left = 4 - t;
    const float u = t / 4;
    return u * u * (3 - 2 * u);
  }
  if (t < 11) {
    stage = 1;
    left = 11 - t;
    return 1;
  }
  stage = 2;
  left = 19 - t;
  const float u = (t - 11) / 8;
  return 1 - u * u * (3 - 2 * u);
}

void update(uint32_t now) {
  const uint8_t req = gReq;
  if (req != 0xFF) {
    gReq = 0xFF;
    if (req >= kSoundCount) stop(now, true);
    else start((Sound)req, now);
  }
  if (!gOn) return;
  if (gTimerMin && !gFadeOut && (int32_t)(now - gTimerEndMs) >= 0) {  // sleep timer: long fade
    gFadeOut = true;
    fadeTo(0.0f, kSleepFadeMs);
  }
#ifdef ARDUINO
  if (!gBuf[0] || !gBuf[1] || !gBuf[2] || !M5.Speaker.isEnabled()) return;  // mic owns the codec
  M5.Speaker.setChannelVolume(kChannel, 255);
  for (int guard = 0; guard < 3 && M5.Speaker.isPlaying(kChannel) < 2; ++guard) {
    int16_t* b = gBuf[gNext];
    const bool more = fill(b, kBlock);
    M5.Speaker.playRaw(b, kBlock, kRate, false, 1, kChannel, false);
    gNext = (gNext + 1) % 3;
    if (!more) {
      gOn = false;
      gFadeOut = false;
      break;
    }
  }
#endif
}

#ifndef ARDUINO
// Host tools (tools/relax_lab): render a sound without a speaker.
void renderForTest(Sound s, int16_t* out, int n, uint32_t seed) {
  tablesReady();
  gRng = seed;
  gSound = s;
  resetGen(s);
  gOn = true;
  gFadeOut = false;
  gGain = gTarget = 1.0f;
  gStep = 0;
  for (int i = 0; i < n; i += kBlock) fill(out + i, n - i < kBlock ? n - i : kBlock);
}
#endif

const char* name(Sound s, bool it) {
  switch (s) {
    case Sound::Rain: return it ? "Pioggia" : "Rain";
    case Sound::Waves: return it ? "Onde del mare" : "Sea waves";
    case Sound::Noise: return it ? "Rumore rosa" : "Pink noise";
    case Sound::Fire: return it ? "Camino" : "Fireplace";
    case Sound::Lullaby: return it ? "Ninna nanna" : "Lullaby";
    case Sound::Breath: return it ? "Respira con Pepita 4-7-8" : "Breathe with Pepita 4-7-8";
    default: return "";
  }
}

Sound parse(const char* s) {
  if (!s || !*s) return Sound::Count;
  if (s[0] >= '1' && s[0] <= '6' && !s[1]) return (Sound)(s[0] - '1');
  static const char* const kKeys[][3] = {{"pioggia", "rain", nullptr},
                                         {"onde", "mare", "waves"},
                                         {"rumore", "noise", "rosa"},
                                         {"camino", "fuoco", "fire"},
                                         {"ninna", "lullaby", "carillon"},
                                         {"respiro", "breath", "respira"}};
  for (int i = 0; i < kSoundCount; ++i) {
    for (const char* k : kKeys[i]) {
      if (k && !strncasecmp(s, k, strlen(k))) return (Sound)i;
    }
  }
  return Sound::Count;
}

}  // namespace relax
