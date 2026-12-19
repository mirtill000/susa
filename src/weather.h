// -----------------------------------------------------------------------------
//  weather.h - current weather from Open-Meteo (free, no key). The city set in
//  the web panel is geocoded once; refreshed every 30 min by the AI task.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace weather {

enum class Sky : uint8_t { Unknown = 0, Clear, Cloudy, Fog, Rain, Snow, Storm };

struct Now {
  bool valid = false;
  Sky sky = Sky::Unknown;
  float temp = 0, tmin = 0, tmax = 0;
  uint8_t rainProb = 0;      // % today
  bool isDay = true;
  uint32_t updatedMs = 0;
  char city[24] = {0};
};

void begin();
void service(uint32_t nowMs, bool online);  // AI task
void requestRefresh();
Now get();                                  // thread-safe copy
const char* skyName(Sky s, bool italian);
bool wet(const Now& w);                     // raining / storm

}  // namespace weather
