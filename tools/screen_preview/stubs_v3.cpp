// Host stubs (screen preview only) for the v3 modules that talk to the
// network or the file system. preview.cpp fills the fake data.
#include <time.h>

#include <vector>

#include "assistant.h"
#include "audio_sfx.h"
#include "calendar.h"
#include "clock_service.h"
#include "weather.h"

namespace preview {
weather::Now wx;
std::vector<cal::Event> events;
std::vector<assist::Item> items;
}  // namespace preview

namespace sfx { void tone(uint16_t, uint16_t) {} }

namespace clk {
bool valid() { return true; }
int dayNumber() { return 2026 * 400 + 353; }
time_t localEpoch(int y, int mo, int d, int h, int mi) {
  tm t{};
  t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi; t.tm_isdst = -1;
  return mktime(&t);
}
bool localTime(tm& out) {
  const time_t t = time(nullptr);
  localtime_r(&t, &out);
  return true;
}
}  // namespace clk

namespace weather {
void begin() {}
void service(uint32_t, bool) {}
void requestRefresh() {}
Now get() { return preview::wx; }
const char* skyName(Sky s, bool it) {
  switch (s) {
    case Sky::Clear: return it ? "Sereno" : "Clear";
    case Sky::Cloudy: return it ? "Nuvoloso" : "Cloudy";
    case Sky::Fog: return it ? "Nebbia" : "Fog";
    case Sky::Rain: return it ? "Pioggia" : "Rain";
    case Sky::Snow: return it ? "Neve" : "Snow";
    case Sky::Storm: return it ? "Temporale" : "Storm";
    default: return "?";
  }
}
bool wet(const Now& w) { return w.valid && (w.sky == Sky::Rain || w.sky == Sky::Storm); }
}  // namespace weather

namespace cal {
void begin() {}
void service(uint32_t, bool) {}
void requestRefresh() {}
int upcoming(Event* out, int max, bool) {
  int n = 0;
  for (const auto& e : preview::events) if (n < max) out[n++] = e;
  return n;
}
bool takeAlert(Event&, int) { return false; }
String status() { return "preview"; }
}  // namespace cal

namespace assist {
void begin() {}
int add(List l, const char* text, time_t at) {
  Item it;
  it.id = (uint16_t)(preview::items.size() + 1);
  it.list = l;
  it.at = at;
  strlcpy(it.text, text, sizeof(it.text));
  preview::items.push_back(it);
  return it.id;
}
bool toggle(uint16_t id) { for (auto& i : preview::items) if (i.id == id) { i.done = !i.done; return true; } return false; }
bool remove(uint16_t) { return false; }
bool snooze(uint16_t, int) { return false; }
bool find(uint16_t id, Item& out) { for (auto& i : preview::items) if (i.id == id) { out = i; return true; } return false; }
int items(List l, Item* out, int max, bool includeDone) {
  int n = 0;
  for (int pass = 0; pass < 2; ++pass)
    for (const auto& i : preview::items)
      if (i.list == l && (int)i.done == pass && (includeDone || !i.done) && n < max) out[n++] = i;
  return n;
}
int count(List l, bool openOnly) {
  int n = 0;
  for (const auto& i : preview::items) n += i.list == l && (!openOnly || !i.done);
  return n;
}
bool takeDueReminder(Item&) { return false; }
void clearDone(List) {}
void saveIfDirty() {}
String toJson() { return "{}"; }
String exportText() { return ""; }
const char* listName(List, bool) { return ""; }
}  // namespace assist
