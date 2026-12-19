// -----------------------------------------------------------------------------
//  clock_service.h - wall-clock time for the day/night cycle.
//  Boot: system time is restored from the hardware RTC. Online: SNTP syncs it
//  and the RTC is written back (stored as UTC; the TZ string makes it local).
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include <time.h>

namespace clk {

enum class DayPart : uint8_t { Night = 0, Morning, Afternoon, Evening };

void begin(const char* tz);            // TZ + restore from RTC
void startNtp(const char* tz);         // call once Wi-Fi is up (AI task)
void service();                        // AI task: write RTC after first sync

bool valid();                          // year >= 2024
bool localTime(tm& out);
int minutesOfDay();                    // -1 if time unknown
DayPart dayPart();
const char* dayPartName(DayPart p);

// Night window [start, end) in minutes after midnight, may wrap midnight.
bool inWindow(int minute, uint16_t start, uint16_t end);
bool isNight(uint16_t nightStart, uint16_t nightEnd);
bool isEvening(uint16_t nightStart);   // within EVENING_YAWN_MIN of bedtime

time_t utcEpoch(int y, int mo, int d, int h, int mi, int s);   // calendar date in UTC
time_t localEpoch(int y, int mo, int d, int h, int mi);         // in the device time zone
time_t startOfToday();                                           // local midnight, 0 if unknown
int dayNumber();                                                 // changes every local day, -1 unknown

}  // namespace clk
