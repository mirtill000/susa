// -----------------------------------------------------------------------------
//  calendar.cpp
// -----------------------------------------------------------------------------
#include "calendar.h"

#include <algorithm>
#include <climits>

#include "clock_service.h"
#include "net_http.h"
#include "settings.h"

namespace cal {
namespace {

constexpr uint32_t kRefreshMs = 15UL * 60UL * 1000UL;
constexpr uint32_t kRetryMs = 3UL * 60UL * 1000UL;

SemaphoreHandle_t gMutex = nullptr;
Event gEvents[kMaxEvents];
int gCount = 0;
bool gOk = false;
String gLastError = "not configured";
uint32_t gLastTryMs = 0;
volatile bool gForce = true;
uint32_t gAnnounced[kMaxEvents] = {0};
int gAnnouncedN = 0;
int gAnnHead = 0;

struct Ymd {
  int y = 0, m = 0, d = 0;
};
long civilDay(const Ymd& a) { return (long)(clk::utcEpoch(a.y, a.m, a.d, 0, 0, 0) / 86400); }
int weekday(long civil) { return (int)((civil + 4) % 7 + 7) % 7; }  // 0 = Sunday (1970-01-01 = Thu)

struct Parser {
  // window [w0, w1) in local time, plus the same days as civil numbers
  time_t w0 = 0, w1 = 0;
  long day0 = 0;
  Ymd dates[2];
  // current VEVENT
  bool inEvent = false;
  char dtstart[48] = {0};
  bool startUtc = false, startDate = false;
  char summary[48] = {0};
  char rrule[160] = {0};
  bool cancelled = false;
  bool recurrenceId = false;
  // output
  Event out[kMaxEvents];
  int n = 0;
  // line unfolding
  char pending[512] = {0};
  bool hasPending = false;

  void add(time_t start, bool allDay) {
    if (start < w0 || start >= w1) return;
    if (n >= kMaxEvents) {
      // keep the earliest ones
      int latest = 0;
      for (int i = 1; i < n; ++i) if (out[i].start > out[latest].start) latest = i;
      if (out[latest].start <= start) return;
      n--;
      out[latest] = out[n];
    }
    out[n].start = start;
    out[n].allDay = allDay;
    strlcpy(out[n].title, summary[0] ? summary : "(evento)", sizeof(out[n].title));
    n++;
  }

  static const char* ruleValue(const char* rule, const char* key, char* buf, size_t sz) {
    const char* p = strstr(rule, key);
    if (!p) return nullptr;
    p += strlen(key);
    size_t i = 0;
    while (*p && *p != ';' && i + 1 < sz) buf[i++] = *p++;
    buf[i] = 0;
    return buf;
  }

  void endEvent() {
    if (cancelled || recurrenceId || !dtstart[0]) return;
    int Y, M, D, h = 0, mi = 0, s = 0;
    if (sscanf(dtstart, "%4d%2d%2d", &Y, &M, &D) != 3) return;
    if (!startDate) sscanf(dtstart + 8, "T%2d%2d%2d", &h, &mi, &s);
    // Local time of day of the first occurrence.
    time_t first = startDate ? clk::localEpoch(Y, M, D, 0, 0)
                             : (startUtc ? clk::utcEpoch(Y, M, D, h, mi, s) : clk::localEpoch(Y, M, D, h, mi));
    tm lt;
    localtime_r(&first, &lt);
    const Ymd firstDay{lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday};
    if (!rrule[0]) {
      add(first, startDate);
      return;
    }
    char v[64];
    const char* freq = ruleValue(rrule, "FREQ=", v, sizeof(v));
    if (!freq) return;
    String f = freq;
    int interval = 1;
    if (ruleValue(rrule, "INTERVAL=", v, sizeof(v))) interval = max(1, atoi(v));
    long until = LONG_MAX;
    if (ruleValue(rrule, "UNTIL=", v, sizeof(v))) {
      int uy, um, ud;
      if (sscanf(v, "%4d%2d%2d", &uy, &um, &ud) == 3) until = civilDay({uy, um, ud});
    }
    int count = 0;
    if (ruleValue(rrule, "COUNT=", v, sizeof(v))) count = atoi(v);
    char byday[48] = {0};
    ruleValue(rrule, "BYDAY=", byday, sizeof(byday));
    static const char* const kDays[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
    const long d0 = civilDay(firstDay);
    for (const Ymd& day : dates) {
      const long cd = civilDay(day);
      if (cd < d0 || cd > until) continue;
      bool hit = false;
      long idx = 0;  // occurrence index (for COUNT, approximate for BYDAY lists)
      if (f == "DAILY") {
        hit = (cd - d0) % interval == 0;
        idx = (cd - d0) / interval;
      } else if (f == "WEEKLY") {
        const long weeks = (cd - d0) / 7;
        const int wd = weekday(cd);
        if (byday[0]) hit = strstr(byday, kDays[wd]) != nullptr;
        else hit = wd == weekday(d0);
        hit = hit && weeks % interval == 0;
        idx = weeks / interval;
      } else if (f == "MONTHLY") {
        hit = day.d == firstDay.d && ((day.y - firstDay.y) * 12 + day.m - firstDay.m) % interval == 0;
        idx = ((day.y - firstDay.y) * 12 + day.m - firstDay.m) / interval;
      } else if (f == "YEARLY") {
        hit = day.d == firstDay.d && day.m == firstDay.m && (day.y - firstDay.y) % interval == 0;
        idx = (day.y - firstDay.y) / interval;
      }
      if (!hit || (count && idx >= count)) continue;
      add(startDate ? clk::localEpoch(day.y, day.m, day.d, 0, 0)
                    : clk::localEpoch(day.y, day.m, day.d, lt.tm_hour, lt.tm_min),
          startDate);
    }
  }

  void unescape(char* s) {
    char* o = s;
    for (char* p = s; *p; ++p) {
      if (*p == '\\' && p[1]) {
        ++p;
        *o++ = (*p == 'n' || *p == 'N') ? ' ' : *p;
      } else {
        *o++ = *p;
      }
    }
    *o = 0;
  }

  void processLine(char* l) {
    if (!strcmp(l, "BEGIN:VEVENT")) {
      inEvent = true;
      dtstart[0] = summary[0] = rrule[0] = 0;
      startUtc = startDate = cancelled = recurrenceId = false;
      return;
    }
    if (!inEvent) return;
    if (!strcmp(l, "END:VEVENT")) {
      inEvent = false;
      endEvent();
      return;
    }
    char* colon = strchr(l, ':');
    if (!colon) return;
    *colon = 0;
    const char* name = l;
    const char* value = colon + 1;
    if (!strncmp(name, "DTSTART", 7)) {
      strlcpy(dtstart, value, sizeof(dtstart));
      startDate = strstr(name, "VALUE=DATE") != nullptr && !strstr(name, "DATE-TIME");
      if (strlen(value) == 8) startDate = true;
      startUtc = value[strlen(value) - 1] == 'Z';
    } else if (!strncmp(name, "SUMMARY", 7)) {
      strlcpy(summary, value, sizeof(summary));
      unescape(summary);
    } else if (!strcmp(name, "RRULE")) {
      strlcpy(rrule, value, sizeof(rrule));
    } else if (!strcmp(name, "STATUS") && !strcmp(value, "CANCELLED")) {
      cancelled = true;
    } else if (!strncmp(name, "RECURRENCE-ID", 13)) {
      recurrenceId = true;  // moved single occurrence: ignored (limitation)
    }
  }

  // RFC 5545 line unfolding: continuation lines start with a space or tab.
  bool feed(const char* line) {
    if ((line[0] == ' ' || line[0] == '\t') && hasPending) {
      strlcat(pending, line + 1, sizeof(pending));
      return true;
    }
    if (hasPending) processLine(pending);
    strlcpy(pending, line, sizeof(pending));
    hasPending = true;
    return true;
  }
  void finish() {
    if (hasPending) processLine(pending);
    hasPending = false;
  }
};

bool onLine(const char* line, void* ctx) { return static_cast<Parser*>(ctx)->feed(line); }

void fetch() {
  const Settings st = settings::get();
  if (st.icsUrl.isEmpty()) {
    gLastError = "not configured";
    return;
  }
  if (!clk::valid()) {
    gLastError = "clock not set";
    return;
  }
  Parser* p = new Parser();
  p->w0 = clk::startOfToday();
  tm t;
  clk::localTime(t);
  p->dates[0] = {t.tm_year + 1900, t.tm_mon + 1, t.tm_mday};
  time_t tomorrow = p->w0 + 36 * 3600;
  tm t2;
  localtime_r(&tomorrow, &t2);
  p->dates[1] = {t2.tm_year + 1900, t2.tm_mon + 1, t2.tm_mday};
  p->w1 = clk::localEpoch(t2.tm_year + 1900, t2.tm_mon + 1, t2.tm_mday, 23, 59) + 60;
  String url = st.icsUrl;
  if (url.startsWith("webcal://")) url = "https://" + url.substring(9);
  net::HttpResult h = net::getLines(url.c_str(), 30000, onLine, p);
  p->finish();
  if (!h.transportOk || h.status != 200) {
    gLastError = h.transportOk ? String("HTTP ") + h.status : h.error;
    Serial.printf("[cal] fetch failed: %s\n", gLastError.c_str());
    delete p;
    return;
  }
  // sort by start
  std::sort(p->out, p->out + p->n, [](const Event& a, const Event& b) { return a.start < b.start; });
  xSemaphoreTake(gMutex, portMAX_DELAY);
  memcpy(gEvents, p->out, sizeof(Event) * p->n);
  gCount = p->n;
  gOk = true;
  xSemaphoreGive(gMutex);
  gLastError = "";
  Serial.printf("[cal] %d events today/tomorrow (%lu ms)\n", p->n, (unsigned long)h.latencyMs);
  delete p;
}

uint32_t keyOf(const Event& e) {
  uint32_t h = (uint32_t)e.start * 2654435761u;
  for (const char* c = e.title; *c; ++c) h = h * 31 + (uint8_t)*c;
  return h | 1;
}

}  // namespace

void begin() { gMutex = xSemaphoreCreateMutex(); }
void requestRefresh() { gForce = true; }

void service(uint32_t now, bool online) {
  if (!online) return;
  const uint32_t every = gOk ? kRefreshMs : kRetryMs;
  if (!gForce && gLastTryMs && now - gLastTryMs < every) return;
  gForce = false;
  gLastTryMs = now;
  fetch();
}

int upcoming(Event* out, int max, bool todayOnly) {
  if (!gMutex) return 0;
  const time_t now = time(nullptr);
  const time_t endToday = clk::startOfToday() + 24 * 3600;
  int k = 0;
  xSemaphoreTake(gMutex, portMAX_DELAY);
  for (int i = 0; i < gCount && k < max; ++i) {
    const Event& e = gEvents[i];
    const bool past = e.allDay ? e.start + 24 * 3600 <= now : e.start + 30 * 60 < now;
    if (past) continue;
    if (todayOnly && e.start >= endToday) continue;
    out[k++] = e;
  }
  xSemaphoreGive(gMutex);
  return k;
}

bool takeAlert(Event& out, int minutes) {
  if (!gMutex || !clk::valid()) return false;
  const time_t now = time(nullptr);
  bool found = false;
  xSemaphoreTake(gMutex, portMAX_DELAY);
  for (int i = 0; i < gCount && !found; ++i) {
    const Event& e = gEvents[i];
    if (e.allDay || e.start < now || e.start - now > minutes * 60) continue;
    const uint32_t k = keyOf(e);
    bool seen = false;
    for (int j = 0; j < gAnnouncedN; ++j) seen |= gAnnounced[j] == k;
    if (seen) continue;
    gAnnounced[gAnnHead] = k;
    gAnnHead = (gAnnHead + 1) % kMaxEvents;
    if (gAnnouncedN < kMaxEvents) gAnnouncedN++;
    out = e;
    found = true;
  }
  xSemaphoreGive(gMutex);
  return found;
}

String status() {
  if (settings::get().icsUrl.isEmpty()) return "not configured";
  if (!gLastError.isEmpty()) return "error: " + gLastError;
  return String(gCount) + " events today/tomorrow";
}

}  // namespace cal
