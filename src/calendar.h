// -----------------------------------------------------------------------------
//  calendar.h - today's and tomorrow's events from a private iCal (.ics) link
//  (Google Calendar: Settings > your calendar > "Secret address in iCal
//  format"; Outlook/iCloud have the same). Streamed and parsed line by line
//  every 15 min by the AI task, so even big calendars fit in RAM.
//  Supported: single events, all-day events, DAILY/WEEKLY recurrences
//  (with BYDAY/UNTIL/COUNT/INTERVAL); exceptions (EXDATE) are skipped.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace cal {

constexpr int kMaxEvents = 16;

struct Event {
  time_t start = 0;
  bool allDay = false;
  char title[48] = {0};
};

void begin();
void service(uint32_t nowMs, bool online);   // AI task
void requestRefresh();
// Called while downloading: returning true aborts the download (retried 20 s later).
void setBusyCheck(bool (*busy)());
// Copies up to `max` upcoming events of today+tomorrow (sorted). Returns count.
int upcoming(Event* out, int max, bool todayOnly = false);
// Next timed event starting within `minutes` that was not announced yet.
bool takeAlert(Event& e, int minutes);
String status();                              // one line for `status`

}  // namespace cal
