// -----------------------------------------------------------------------------
//  companion.h - the pet's "own initiative", run once a second by the UI task:
//  day/night transitions (good morning / bedtime), affectionate reminders
//  (water, stretch), needs turned into notifications ("Passeggiata?") and the
//  Pomodoro timer.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

#include "pet_state.h"

namespace companion {

enum class Pomo : uint8_t { Off = 0, Work, Break };

void begin();
// `post` sends an event to the AI task (with an optional value).
void tick(uint32_t nowMs, bool (*post)(PetEvent, int));

bool night();                    // cached result of the last tick
bool evening();

void pomoToggle(uint32_t nowMs); // start / stop
Pomo pomoState();
uint32_t pomoRemainingS(uint32_t nowMs);
uint32_t pomoTotalS();
uint8_t pomoDoneToday();

// The user answered a yes/no notice; returns the event to send (or Count).
PetEvent answer(Wish wish, bool yes);

// Any touch / button: welcome-back after hours away, keeps "last seen".
void userActive(uint32_t nowMs, bool (*post)(PetEvent, int));

// True for notices that must not be overwritten by chatter (reminders, timers,
// calendar, phone).
bool important(NoticeKind k);

}  // namespace companion
