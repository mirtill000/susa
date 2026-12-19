// -----------------------------------------------------------------------------
//  assistant.cpp
// -----------------------------------------------------------------------------
#include "assistant.h"

#include <ArduinoJson.h>
#include <LittleFS.h>

#include <algorithm>

#include "pet_state.h"

namespace assist {
namespace {

constexpr const char* kPath = "/assist.json";
SemaphoreHandle_t gMutex = nullptr;
Item gItems[kMaxItems];
int gN = 0;
uint16_t gNextId = 1;
volatile bool gDirty = false;

void lock() { xSemaphoreTake(gMutex, portMAX_DELAY); }
void unlock() { xSemaphoreGive(gMutex); }

int indexOf(uint16_t id) {
  for (int i = 0; i < gN; ++i) if (gItems[i].id == id) return i;
  return -1;
}

}  // namespace

void begin() {
  gMutex = xSemaphoreCreateMutex();
  File f = LittleFS.open(kPath, "r");
  if (!f) return;
  JsonDocument d;
  if (deserializeJson(d, f)) {
    f.close();
    return;
  }
  f.close();
  gNextId = d["next"] | 1;
  for (JsonObject o : d["items"].as<JsonArray>()) {
    if (gN >= kMaxItems) break;
    Item& it = gItems[gN++];
    it.id = o["id"] | 0;
    it.list = (List)min<int>((int)List::Count - 1, o["l"] | 0);
    it.done = o["d"] | false;
    it.fired = o["f"] | false;
    it.autoSnoozes = o["s"] | 0;
    it.at = (time_t)(o["at"] | 0);
    it.created = (time_t)(o["c"] | 0);
    strlcpy(it.text, o["t"] | "", sizeof(it.text));
  }
  Serial.printf("[assist] %d items loaded\n", gN);
}

int add(List l, const char* text, time_t at) {
  char clean[kTextBytes];
  sanitizeText(text, clean, sizeof(clean), 80);
  String t = clean;
  t.trim();
  if (t.isEmpty()) return -1;
  lock();
  if (gN >= kMaxItems) {
    // make room: drop the oldest finished item
    int victim = -1;
    for (int i = 0; i < gN; ++i) {
      if (gItems[i].done && (victim < 0 || gItems[i].created < gItems[victim].created)) victim = i;
    }
    if (victim < 0) {
      unlock();
      return -1;
    }
    gItems[victim] = gItems[--gN];
  }
  Item& it = gItems[gN++];
  it = Item();
  it.id = gNextId++;
  if (gNextId == 0) gNextId = 1;
  it.list = l;
  it.at = at;
  it.created = time(nullptr);
  // Capitalise the first letter for neat lists.
  strlcpy(it.text, t.c_str(), sizeof(it.text));
  if (it.text[0] >= 'a' && it.text[0] <= 'z') it.text[0] -= 32;
  const int id = it.id;
  gDirty = true;
  unlock();
  return id;
}

bool toggle(uint16_t id) {
  lock();
  const int i = indexOf(id);
  if (i >= 0) {
    gItems[i].done = !gItems[i].done;
    gDirty = true;
  }
  unlock();
  return i >= 0;
}

bool remove(uint16_t id) {
  lock();
  const int i = indexOf(id);
  if (i >= 0) {
    gItems[i] = gItems[--gN];
    gDirty = true;
  }
  unlock();
  return i >= 0;
}

bool snooze(uint16_t id, int minutes, bool automatic) {
  lock();
  const int i = indexOf(id);
  bool rescheduled = false;
  if (i >= 0) {
    Item& it = gItems[i];
    if (automatic && it.autoSnoozes >= kMaxAutoSnoozes) {
      it.fired = true;  // missed: stays in the list, stops ringing
    } else {
      it.autoSnoozes = automatic ? it.autoSnoozes + 1 : 0;
      it.at = time(nullptr) + minutes * 60;
      it.fired = false;
      it.done = false;
      rescheduled = true;
    }
    gDirty = true;
  }
  unlock();
  return rescheduled;
}

bool find(uint16_t id, Item& out) {
  lock();
  const int i = indexOf(id);
  if (i >= 0) out = gItems[i];
  unlock();
  return i >= 0;
}

int items(List l, Item* out, int max, bool includeDone) {
  Item* tmp = new Item[kMaxItems];  // ~8 KB: heap, not the task stack
  lock();
  int k = 0;
  for (int i = 0; i < gN; ++i) {
    if (gItems[i].list == l && (includeDone || !gItems[i].done)) tmp[k++] = gItems[i];
  }
  unlock();
  std::sort(tmp, tmp + k, [l](const Item& a, const Item& b) {
    if (a.done != b.done) return !a.done;
    if (l == List::Reminders) return a.at < b.at;
    return a.created > b.created;
  });
  const int n = min(k, max);
  for (int i = 0; i < n; ++i) out[i] = tmp[i];
  delete[] tmp;
  return n;
}

int count(List l, bool openOnly) {
  lock();
  int k = 0;
  for (int i = 0; i < gN; ++i) k += gItems[i].list == l && (!openOnly || !gItems[i].done);
  unlock();
  return k;
}

bool takeDueReminder(Item& out) {
  const time_t now = time(nullptr);
  if (now < 1704067200) return false;
  bool found = false;
  lock();
  for (int i = 0; i < gN && !found; ++i) {
    Item& it = gItems[i];
    if (it.list == List::Reminders && !it.done && !it.fired && it.at && it.at <= now) {
      it.fired = true;
      out = it;
      found = true;
      gDirty = true;
    }
  }
  unlock();
  return found;
}

void clearDone(List l) {
  lock();
  for (int i = gN - 1; i >= 0; --i) {
    if (gItems[i].list == l && gItems[i].done) gItems[i] = gItems[--gN];
  }
  gDirty = true;
  unlock();
}

String toJson() {
  JsonDocument d;
  lock();
  d["next"] = gNextId;
  JsonArray a = d["items"].to<JsonArray>();
  for (int i = 0; i < gN; ++i) {
    JsonObject o = a.add<JsonObject>();
    o["id"] = gItems[i].id;
    o["l"] = (int)gItems[i].list;
    o["d"] = gItems[i].done;
    o["f"] = gItems[i].fired;
    if (gItems[i].autoSnoozes) o["s"] = gItems[i].autoSnoozes;
    o["at"] = (uint32_t)gItems[i].at;
    o["c"] = (uint32_t)gItems[i].created;
    o["t"] = gItems[i].text;
  }
  unlock();
  String s;
  serializeJson(d, s);
  return s;
}

void saveIfDirty() {
  if (!gDirty || !gMutex) return;
  gDirty = false;
  const String s = toJson();
  File f = LittleFS.open(kPath, "w");
  if (!f) return;
  f.print(s);
  f.close();
}

String exportText() {
  String out;
  for (int l = 0; l < (int)List::Count; ++l) {
    Item* buf = new Item[kMaxItems];
    const int n = items((List)l, buf, kMaxItems);
    out += "== ";
    out += listName((List)l, true);
    out += " ==\n";
    for (int i = 0; i < n; ++i) {
      out += buf[i].done ? "[x] " : "[ ] ";
      if (buf[i].at) {
        tm t;
        localtime_r(&buf[i].at, &t);
        char ts[20];
        strftime(ts, sizeof(ts), "%d/%m %H:%M ", &t);
        out += ts;
      }
      out += buf[i].text;
      out += '\n';
    }
    delete[] buf;
    out += '\n';
  }
  return out;
}

const char* listName(List l, bool it) {
  switch (l) {
    case List::Notes: return it ? "Note" : "Notes";
    case List::Shopping: return it ? "Spesa" : "Shopping";
    case List::Todo: return it ? "Da fare" : "To-do";
    case List::Reminders: return it ? "Promemoria" : "Reminders";
    default: return "";
  }
}

}  // namespace assist
