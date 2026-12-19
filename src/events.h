// -----------------------------------------------------------------------------
//  events.h - seasonal events and birthdays: Christmas (8 Dec - 6 Jan), New
//  Year (31 Dec - 1 Jan), Valentine's day, Easter (computed), Halloween (25 Oct
//  - 1 Nov), Pepita's birthday (the day she was first switched on) and the
//  owner's birthday (web panel).
//
//  Each event brings decorations and particles to the home screen, a hat for
//  Pepita (when she wears none), a greeting with a gift of golden kibble once
//  per event per year (on the big day, at a civil hour) and a note for Claude.
//  tick() runs in the UI task; today()/promptNote() can be read from any task.
// -----------------------------------------------------------------------------
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace events {

enum class Kind : uint8_t { None = 0, Christmas, NewYear, Valentine, Easter, Halloween, PetBirthday, OwnerBirthday, Count };

struct Info {
  Kind kind = Kind::None;
  bool peak = false;   // the day itself (Christmas Eve/Day, 31 Oct, the birthday...)
  uint8_t years = 0;   // PetBirthday: how old Pepita turns
};

void begin();
void tick(uint32_t nowMs);  // UI task: once a minute, greeting + gift
Info today();               // last value computed by tick()

// Pure date logic (also used by the host tests). bornY/M/D: Pepita's first day
// (0 = unknown); ownerD/M: owner's birthday (0 = unknown).
Info forDate(int y, int m, int d, int bornY, int bornM, int bornD, int ownerD, int ownerM);
void easter(int year, int& month, int& day);

const char* name(Kind k, bool italian);
uint8_t hat(Kind k);  // pa::EventHat value
// One line for Claude's snapshot ("" when there is no event).
void promptNote(char* out, size_t n);

// Serial console: pretend an event is on (Count = back to the calendar).
void setOverride(Kind k, bool peak);

}  // namespace events
