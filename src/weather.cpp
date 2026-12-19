// -----------------------------------------------------------------------------
//  weather.cpp
// -----------------------------------------------------------------------------
#include "weather.h"

#include <ArduinoJson.h>

#include "net_http.h"
#include "settings.h"

namespace weather {
namespace {

constexpr uint32_t kRefreshMs = 30UL * 60UL * 1000UL;
constexpr uint32_t kRetryMs = 5UL * 60UL * 1000UL;

SemaphoreHandle_t gMutex = nullptr;
Now gNow;
uint32_t gLastTryMs = 0;
volatile bool gForce = true;

Sky fromWmo(int c) {
  if (c == 0 || c == 1) return Sky::Clear;
  if (c == 2 || c == 3) return Sky::Cloudy;
  if (c == 45 || c == 48) return Sky::Fog;
  if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return Sky::Rain;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return Sky::Snow;
  if (c >= 95) return Sky::Storm;
  return Sky::Cloudy;
}

String urlEncode(const String& s) {
  String o;
  const char* hex = "0123456789ABCDEF";
  for (uint8_t c : s) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.') o += (char)c;
    else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
  }
  return o;
}

bool geocode(Settings& st) {
  const String url = "https://geocoding-api.open-meteo.com/v1/search?count=1&language=it&name=" +
                     urlEncode(st.city);
  net::HttpResult h = net::get(url.c_str(), 15000, 8192);
  if (!h.transportOk || h.status != 200) {
    Serial.printf("[weather] geocoding failed: %d %s\n", h.status, h.error.c_str());
    return false;
  }
  JsonDocument d;
  if (deserializeJson(d, h.body) || d["results"][0]["latitude"].isNull()) {
    Serial.printf("[weather] city '%s' not found\n", st.city.c_str());
    return false;
  }
  st.lat = d["results"][0]["latitude"] | 0.0f;
  st.lon = d["results"][0]["longitude"] | 0.0f;
  Serial.printf("[weather] %s -> %.3f, %.3f\n", st.city.c_str(), st.lat, st.lon);
  settings::save(st);
  return true;
}

// true = done (or nothing to do), false = network/parse failure (retry with back-off)
bool fetch() {
  Settings st = settings::get();
  if (st.city.isEmpty()) return true;
  if (st.lat == 0 && st.lon == 0 && !geocode(st)) return false;
  char url[320];
  snprintf(url, sizeof(url),
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code,is_day"
           "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max"
           "&timezone=auto&forecast_days=1",
           st.lat, st.lon);
  net::HttpResult h = net::get(url, 15000, 8192);
  if (!h.transportOk || h.status != 200) {
    Serial.printf("[weather] HTTP %d %s\n", h.status, h.error.c_str());
    return false;
  }
  JsonDocument d;
  if (deserializeJson(d, h.body)) return false;
  Now n;
  n.valid = true;
  n.temp = d["current"]["temperature_2m"] | 0.0f;
  n.sky = fromWmo(d["current"]["weather_code"] | 3);
  n.isDay = (d["current"]["is_day"] | 1) == 1;
  n.tmax = d["daily"]["temperature_2m_max"][0] | n.temp;
  n.tmin = d["daily"]["temperature_2m_min"][0] | n.temp;
  n.rainProb = d["daily"]["precipitation_probability_max"][0] | 0;
  n.updatedMs = millis();
  strlcpy(n.city, st.city.c_str(), sizeof(n.city));
  xSemaphoreTake(gMutex, portMAX_DELAY);
  gNow = n;
  xSemaphoreGive(gMutex);
  return true;
  Serial.printf("[weather] %s %.1f C (%s) min %.0f max %.0f rain %u%%\n", n.city, n.temp,
                skyName(n.sky, false), n.tmin, n.tmax, n.rainProb);
}

}  // namespace

void begin() { gMutex = xSemaphoreCreateMutex(); }

void requestRefresh() { gForce = true; }

void service(uint32_t now, bool online) {
  if (!online) return;
  static uint8_t fails = 0;
  // Failures back off: 5, 10, 20, 40, 60 min.
  const uint32_t every = fails == 0 ? kRefreshMs : min<uint32_t>(kRetryMs << (fails - 1), 60UL * 60000UL);
  if (!gForce && gLastTryMs && now - gLastTryMs < every) return;
  gForce = false;
  gLastTryMs = now;
  if (fetch()) fails = 0;
  else if (fails < 8) fails++;
}

Now get() {
  if (!gMutex) return Now();
  xSemaphoreTake(gMutex, portMAX_DELAY);
  Now n = gNow;
  xSemaphoreGive(gMutex);
  return n;
}

bool wet(const Now& w) { return w.valid && (w.sky == Sky::Rain || w.sky == Sky::Storm); }

const char* skyName(Sky s, bool it) {
  switch (s) {
    case Sky::Clear: return it ? "sereno" : "clear";
    case Sky::Cloudy: return it ? "nuvoloso" : "cloudy";
    case Sky::Fog: return it ? "nebbia" : "fog";
    case Sky::Rain: return it ? "pioggia" : "rain";
    case Sky::Snow: return it ? "neve" : "snow";
    case Sky::Storm: return it ? "temporale" : "storm";
    default: return "?";
  }
}

}  // namespace weather
