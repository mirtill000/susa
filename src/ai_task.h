// -----------------------------------------------------------------------------
//  ai_task.h - core-0 FreeRTOS task: Wi-Fi (station), NTP, Claude calls,
//  speech-to-text, offline fallback, diary and NVS persistence.
//  The UI only ever talks to it through a queue.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

#include "pet_state.h"

namespace ai {

bool begin();

// Non-blocking; safe from any task. `value` = game score, pomodoro count...
// `game` is copied ("catch" / "reflex"). Returns false if the queue is full.
bool post(PetEvent ev, int value = 0, const char* game = nullptr);
bool postSimple(PetEvent ev, int value);   // plain function pointer variant
// Serial console: like a voice message but already transcribed (test without mic).
bool postText(const char* said);

void printStatus();

}  // namespace ai
