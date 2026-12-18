// -----------------------------------------------------------------------------
//  voice.h - push-to-talk: the UI task records 16 kHz mono PCM from the
//  ES8311 microphone into a PSRAM buffer (non-blocking, 100 ms chunks); the AI
//  task then uploads it as a WAV file to the speech-to-text service and hands
//  the transcript to Claude (event VOICE).
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace voice {

bool begin();                 // allocates the PSRAM buffer
bool available();             // microphone present + buffer ok

// ---- UI task ----
bool start();                 // false if busy (previous clip still uploading)
void service();               // call every frame while recording
bool recording();
void stop();                  // release of the talk button
// After stop(): true once the clip is closed; ms == 0 means "too short".
bool takeFinished(uint32_t& ms);
float level();                // 0..1 loudness of the last chunk (waveform)
float progress();             // 0..1 of VOICE_MAX_SECONDS

// ---- AI task ----
// Transcribes the last clip. `lang` = "it" / "en". Frees the clip afterwards.
bool transcribe(const String& apiKey, const String& lang, String& text, String& err);
bool busy();                  // a clip is waiting for / under transcription
void release();               // drop the clip without transcribing

}  // namespace voice
