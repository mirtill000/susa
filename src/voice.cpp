// -----------------------------------------------------------------------------
//  voice.cpp
// -----------------------------------------------------------------------------
#include "voice.h"

#include <ArduinoJson.h>
#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <math.h>

#include "audio_sfx.h"
#include "config.h"
#include "net_http.h"

namespace voice {
namespace {

constexpr size_t kHeader = 44;
constexpr size_t kMaxSamples = (size_t)VOICE_SAMPLE_RATE * VOICE_MAX_SECONDS;
constexpr size_t kChunk = VOICE_CHUNK_SAMPLES;
constexpr uint32_t kMinMs = 500;

uint8_t* gBuf = nullptr;          // [44-byte WAV header][int16 samples]
int16_t* gPcm = nullptr;
size_t gQueued = 0;               // samples handed to Mic.record()
size_t gSamples = 0;              // samples in the finished clip
volatile bool gRecording = false;
volatile bool gBusy = false;      // clip waiting for the AI task
bool gFinishing = false;
bool gFinished = false;
uint32_t gClipMs = 0;
float gLevel = 0;
size_t gLevelAt = 0;

void put32(uint8_t* p, uint32_t v) {
  p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}
void put16(uint8_t* p, uint16_t v) {
  p[0] = v; p[1] = v >> 8;
}

void writeWavHeader(size_t samples) {
  const uint32_t dataBytes = samples * 2;
  uint8_t* h = gBuf;
  memcpy(h, "RIFF", 4);
  put32(h + 4, 36 + dataBytes);
  memcpy(h + 8, "WAVEfmt ", 8);
  put32(h + 16, 16);
  put16(h + 20, 1);                       // PCM
  put16(h + 22, 1);                       // mono
  put32(h + 24, VOICE_SAMPLE_RATE);
  put32(h + 28, VOICE_SAMPLE_RATE * 2);
  put16(h + 32, 2);
  put16(h + 34, 16);
  memcpy(h + 36, "data", 4);
  put32(h + 40, dataBytes);
}

}  // namespace

bool begin() {
  const size_t bytes = kHeader + kMaxSamples * sizeof(int16_t);
  gBuf = static_cast<uint8_t*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!gBuf) {
    Serial.println(F("[voice] no PSRAM for the recording buffer"));
    return false;
  }
  gPcm = reinterpret_cast<int16_t*>(gBuf + kHeader);
  return true;
}

bool available() { return gBuf != nullptr; }
bool busy() { return gBusy; }
bool recording() { return gRecording || gFinishing; }
float level() { return gLevel; }
float progress() { return (float)gQueued / (float)kMaxSamples; }

bool start() {
  if (!gBuf || gBusy || gRecording || gFinishing) return false;
  gFinished = false;
  sfx::suspend();
  if (!M5.Mic.begin() || !M5.Mic.isEnabled()) {
    Serial.println(F("[voice] microphone not available on this board"));
    M5.Mic.end();
    sfx::resume();
    return false;
  }
  gQueued = 0;
  gSamples = 0;
  gLevel = 0;
  gLevelAt = 0;
  gRecording = true;
  service();
  return true;
}

void finish() {
  gFinishing = false;
  M5.Mic.end();
  sfx::resume();
  gSamples = gQueued;
  gClipMs = gSamples * 1000UL / VOICE_SAMPLE_RATE;
  gFinished = true;
  if (gClipMs < kMinMs) {
    gSamples = 0;
    gClipMs = 0;
    return;
  }
  writeWavHeader(gSamples);
  gBusy = true;  // owned by the AI task until transcribe()/release()
}

void service() {
  if (gFinishing) {
    if (M5.Mic.isRecording() == 0) finish();
    return;
  }
  if (!gRecording) return;
  // Keep two 100 ms chunks queued in the I2S driver; record() never blocks
  // while fewer than two are pending.
  while (gQueued < kMaxSamples && M5.Mic.isRecording() < 2) {
    const size_t n = min(kChunk, kMaxSamples - gQueued);
    if (!M5.Mic.record(gPcm + gQueued, n, VOICE_SAMPLE_RATE)) break;
    gQueued += n;
  }
  // Loudness of the most recent finished chunk, for the waveform.
  const size_t pending = M5.Mic.isRecording() * kChunk;
  const size_t done = gQueued > pending ? gQueued - pending : 0;
  if (done >= gLevelAt + kChunk) {
    const int16_t* p = gPcm + done - kChunk;
    uint64_t acc = 0;
    for (size_t i = 0; i < kChunk; i += 4) acc += (int32_t)p[i] * p[i];
    const float rms = sqrtf((float)acc / (kChunk / 4)) / 32768.0f;
    gLevel = gLevel * 0.4f + min(1.0f, rms * 6.0f) * 0.6f;
    gLevelAt = done;
  }
  if (gQueued >= kMaxSamples) stop();
}

void stop() {
  if (!gRecording) return;
  gRecording = false;
  gFinishing = true;  // service() completes once the in-flight chunks are done
  service();
}

bool takeFinished(uint32_t& ms) {
  if (gFinishing || !gFinished) return false;
  gFinished = false;
  ms = gClipMs;
  return true;
}

void release() { gBusy = false; }

bool transcribe(const String& apiKey, const String& lang, String& text, String& err) {
  struct Done {
    ~Done() { gBusy = false; }
  } done;
  if (!gBusy || gSamples == 0) {
    err = "no clip";
    return false;
  }
  if (apiKey.length() < 10) {
    err = "no speech-to-text key";
    return false;
  }
  const String url = String(STT_URL_BASE) + (lang == "en" ? "en" : "it");
  const String auth = String(STT_AUTH_PREFIX) + apiKey;
  const net::Header headers[] = {
      {"Authorization", auth.c_str()},
      {"Content-Type", "audio/wav"},
  };
  net::HttpResult h = net::post(url.c_str(), headers, 2, gBuf, kHeader + gSamples * 2, 20000, 8192);
  if (!h.transportOk) {
    err = h.error;
    return false;
  }
  if (h.status != 200) {
    err = String("STT HTTP ") + h.status + " " + h.body.substring(0, 120);
    return false;
  }
  JsonDocument doc;
  if (deserializeJson(doc, h.body)) {
    err = "STT: bad JSON";
    return false;
  }
  text = doc["results"]["channels"][0]["alternatives"][0]["transcript"] | "";
  text.trim();
  Serial.printf("[voice] %u ms audio -> \"%s\" (%lu ms)\n",
                (unsigned)(gSamples * 1000UL / VOICE_SAMPLE_RATE), text.c_str(),
                (unsigned long)h.latencyMs);
  if (text.isEmpty()) {
    err = "nothing understood";
    return false;
  }
  return true;
}

}  // namespace voice
