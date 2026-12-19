// -----------------------------------------------------------------------------
//  clock_service.cpp
// -----------------------------------------------------------------------------
#include "clock_service.h"

#include <M5Unified.h>
#include <esp_sntp.h>
#include <sys/time.h>

#include "config.h"

namespace clk {
namespace {

volatile bool gNtpStarted = false;
volatile bool gRtcWritten = false;

}  // namespace

time_t utcEpoch(int y, int mo, int d, int h, int mi, int sec) {
  // days-from-civil (no timegm() in newlib for every config)
  y -= mo <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const int yoe = y - era * 400;
  const int mp = (mo + 9) % 12;
  const int doy = (153 * mp + 2) / 5 + d - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const int64_t days = (int64_t)era * 146097 + doe - 719468;
  return (time_t)(days * 86400 + h * 3600 + mi * 60 + sec);
}

time_t localEpoch(int y, int mo, int d, int h, int mi) {
  tm t = {};
  t.tm_year = y - 1900;
  t.tm_mon = mo - 1;
  t.tm_mday = d;
  t.tm_hour = h;
  t.tm_min = mi;
  t.tm_isdst = -1;
  return mktime(&t);
}

time_t startOfToday() {
  tm t;
  if (!localTime(t)) return 0;
  return localEpoch(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, 0, 0);
}

int dayNumber() {
  tm t;
  if (!localTime(t)) return -1;
  return (t.tm_year + 1900) * 400 + t.tm_yday;
}

void begin(const char* tz) {
  setenv("TZ", tz, 1);
  tzset();
  if (!M5.Rtc.isEnabled()) {
    Serial.println(F("[clock] no RTC - waiting for NTP"));
    return;
  }
  m5::rtc_datetime_t dt;
  if (!M5.Rtc.getDateTime(&dt) || dt.date.year < 2024) {
    Serial.println(F("[clock] RTC not set - waiting for NTP"));
    return;
  }
  // RTC holds UTC: build a UTC epoch without touching the TZ setting.
  const time_t e = utcEpoch(dt.date.year, dt.date.month, dt.date.date, dt.time.hours,
                            dt.time.minutes, dt.time.seconds);
  timeval tv = {e, 0};
  settimeofday(&tv, nullptr);
  tm lt;
  localTime(lt);
  Serial.printf("[clock] restored from RTC: %02d:%02d\n", lt.tm_hour, lt.tm_min);
}

void startNtp(const char* tz) {
  if (gNtpStarted) return;
  gNtpStarted = true;
  configTzTime(tz, NTP_SERVER_1, NTP_SERVER_2);  // re-syncs periodically by itself
  Serial.println(F("[clock] NTP started"));
}

void service() {
  if (!gNtpStarted || gRtcWritten) return;
  // Read-once flag: COMPLETED is reported a single time after each sync.
  if (sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED || !valid()) return;
  gRtcWritten = true;
  time_t now = time(nullptr);
  tm utc;
  gmtime_r(&now, &utc);
  if (M5.Rtc.isEnabled()) M5.Rtc.setDateTime(&utc);
  tm lt;
  localTime(lt);
  Serial.printf("[clock] NTP time %04d-%02d-%02d %02d:%02d (RTC updated)\n", lt.tm_year + 1900,
                lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min);
}

bool valid() {
  return time(nullptr) > 1704067200;  // 2024-01-01
}

bool localTime(tm& out) {
  if (!valid()) return false;
  time_t now = time(nullptr);
  localtime_r(&now, &out);
  return true;
}

int minutesOfDay() {
  tm t;
  if (!localTime(t)) return -1;
  return t.tm_hour * 60 + t.tm_min;
}

bool inWindow(int m, uint16_t start, uint16_t end) {
  if (m < 0 || start == end) return false;
  return start < end ? (m >= start && m < end) : (m >= start || m < end);
}

bool isNight(uint16_t nightStart, uint16_t nightEnd) {
  return inWindow(minutesOfDay(), nightStart, nightEnd);
}

bool isEvening(uint16_t nightStart) {
  const int start = ((int)nightStart - EVENING_YAWN_MIN + 1440) % 1440;
  return inWindow(minutesOfDay(), start, nightStart);
}

DayPart dayPart() {
  const int m = minutesOfDay();
  if (m < 0) return DayPart::Afternoon;
  if (m < 6 * 60) return DayPart::Night;
  if (m < 12 * 60) return DayPart::Morning;
  if (m < 18 * 60) return DayPart::Afternoon;
  if (m < 22 * 60) return DayPart::Evening;
  return DayPart::Night;
}

const char* dayPartName(DayPart p) {
  switch (p) {
    case DayPart::Night: return "night";
    case DayPart::Morning: return "morning";
    case DayPart::Afternoon: return "afternoon";
    case DayPart::Evening: return "evening";
  }
  return "";
}

}  // namespace clk
