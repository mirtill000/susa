// -----------------------------------------------------------------------------
//  diary.cpp
// -----------------------------------------------------------------------------
#include "diary.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <time.h>

#include "config.h"

namespace diary {
namespace {

SemaphoreHandle_t gMutex = nullptr;
bool gReady = false;

struct Lock {
  Lock() { xSemaphoreTake(gMutex, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(gMutex); }
};

void rotateIfNeeded(const char* path, const char* oldPath, size_t maxBytes) {
  File f = LittleFS.open(path, "r");
  if (!f) return;
  const size_t sz = f.size();
  f.close();
  if (sz < maxBytes) return;
  if (oldPath) {
    LittleFS.remove(oldPath);
    LittleFS.rename(path, oldPath);
  } else {
    LittleFS.remove(path);
  }
}

}  // namespace

void begin() {
  gMutex = xSemaphoreCreateMutex();
  gReady = LittleFS.totalBytes() > 0;
}

void logReply(const char* event, const char* said, const char* reply, const PetState& s,
              bool fromClaude) {
  if (!gReady) return;
  JsonDocument doc;
  doc["t"] = (uint32_t)time(nullptr);
  doc["ev"] = event;
  if (said && *said) doc["said"] = said;
  doc["reply"] = reply;
  doc["ai"] = fromClaude;
  doc["lvl"] = levelForXp(s.xp);
  doc["h"] = s.hunger;
  doc["ha"] = s.happiness;
  doc["e"] = s.energy;
  doc["hy"] = s.hygiene;
  Lock l;
  rotateIfNeeded(DIARY_PATH, DIARY_OLD_PATH, DIARY_MAX_BYTES);
  File f = LittleFS.open(DIARY_PATH, "a");
  if (!f) return;
  serializeJson(doc, f);
  f.print('\n');
  f.close();
}

void sampleStats(const PetState& s) {
  if (!gReady) return;
  Lock l;
  rotateIfNeeded(STATS_PATH, nullptr, STATS_MAX_BYTES);
  File f = LittleFS.open(STATS_PATH, "a");
  if (!f) return;
  f.printf("%lu,%u,%u,%u,%u,%u\n", (unsigned long)time(nullptr), s.hunger, s.happiness,
           s.energy, s.hygiene, levelForXp(s.xp));
  f.close();
}

String tailJson(size_t maxLines) {
  String out = "[";
  if (!gReady) return out + "]";
  Lock l;
  File f = LittleFS.open(DIARY_PATH, "r");
  if (!f) return out + "]";
  // Read only the last ~24 KB: plenty for maxLines short entries.
  const size_t sz = f.size();
  const size_t window = 24 * 1024;
  if (sz > window) {
    f.seek(sz - window);
    f.readStringUntil('\n');  // drop the partial first line
  }
  // Ring of the last maxLines lines.
  String* ring = new String[maxLines];
  size_t n = 0;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    if (line.length() < 2) continue;
    ring[n % maxLines] = line;
    n++;
  }
  f.close();
  const size_t count = min(n, maxLines);
  for (size_t i = 0; i < count; ++i) {
    // newest first
    const String& line = ring[(n - 1 - i) % maxLines];
    if (i) out += ',';
    out += line;
  }
  delete[] ring;
  return out + "]";
}

String statsCsv() {
  if (!gReady) return String();
  Lock l;
  File f = LittleFS.open(STATS_PATH, "r");
  if (!f) return String();
  String s = f.readString();
  f.close();
  return s;
}

}  // namespace diary
