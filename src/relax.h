// -----------------------------------------------------------------------------
//  relax.h - sounds to fall asleep and relax, generated live on the watch (no
//  audio files): rain, sea waves, pink noise, crackling fireplace, a
//  generative music-box lullaby and a guided 4-7-8 breathing exercise.
//
//  16 kHz mono PCM is synthesised in 250 ms blocks and queued on speaker
//  channel 7 (three rotating buffers), mixed by M5Unified with the UI chimes.
//  Sleep timer (15/30/60 min) with a long fade-out; pauses by itself while the
//  microphone records (the codec is shared).
//
//  start()/stop()/update() belong to the UI task; request() can be called from
//  any task (voice intents, serial console, web) and is applied by update().
// -----------------------------------------------------------------------------
#pragma once

#include <stdint.h>

namespace relax {

enum class Sound : uint8_t { Rain = 0, Waves, Noise, Fire, Lullaby, Breath, Count };
constexpr int kSoundCount = (int)Sound::Count;

void begin();
void update(uint32_t nowMs);  // UI task, every loop

void start(Sound s, uint32_t nowMs);
void stop(uint32_t nowMs, bool fade = true);
bool playing();       // sounding or fading in
bool fadingOut();
Sound sound();

// Thread-safe: ask the UI task to start sound s (stop with s == Count).
void request(Sound s);

// Sleep timer: 0 = off. cycleTimer(): off -> 15 -> 30 -> 60 -> off.
void cycleTimer(uint32_t nowMs);
uint16_t timerMin();
uint32_t remainingS(uint32_t nowMs);  // 0 when the timer is off

// Volume 1..3.
void cycleVolume();
uint8_t volume();

// For the visuals: loudness of the last block (0..1), and the breathing
// guide: stage 0 inhale, 1 hold, 2 exhale; returns the circle size 0..1.
float level();
float breath(uint32_t nowMs, int& stage, float& stageLeftS);

const char* name(Sound s, bool italian);
// Parses "pioggia", "rain", "2", ... (serial console); Count if unknown.
Sound parse(const char* s);

}  // namespace relax
