// -----------------------------------------------------------------------------
//  diary.h - append-only log of the pet's life on LittleFS, shown by the web
//  panel: /diary.jsonl (one JSON object per reply) and /stats.csv (stats
//  sampled every 15 minutes). Files rotate so the flash never fills up.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

#include "pet_state.h"

namespace diary {

void begin();
// One entry per pet reply: event, what you said (if any), the reply, stats.
void logReply(const char* event, const char* said, const char* reply, const PetState& s,
              bool fromClaude);
void sampleStats(const PetState& s);  // appends one CSV row
// Last `maxLines` diary lines as a JSON array (for the web panel).
String tailJson(size_t maxLines);
String statsCsv();                     // whole stats file (<= STATS_MAX_BYTES)

}  // namespace diary
