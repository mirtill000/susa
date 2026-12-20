// -----------------------------------------------------------------------------
//  settings.cpp
// -----------------------------------------------------------------------------
#include "settings.h"

#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "config.h"

namespace settings {
namespace {

constexpr const char* kNs = "cfg";
SemaphoreHandle_t gMutex = nullptr;
Settings gS;
volatile uint32_t gRev = 1;

void lock() { xSemaphoreTake(gMutex, portMAX_DELAY); }
void unlock() { xSemaphoreGive(gMutex); }

}  // namespace

void begin() {
  gMutex = xSemaphoreCreateMutex();
  Settings s;
  s.ssid = WIFI_SSID;
  s.pass = WIFI_PASSWORD;
  s.apiKey = ANTHROPIC_API_KEY;
  s.sttKey = STT_API_KEY;
  s.petName = PET_DEFAULT_NAME;
  s.language = PET_DEFAULT_LANGUAGE;
  s.gender = "f";
  s.tz = DEFAULT_TZ;
  s.nightStart = DEFAULT_NIGHT_START;
  s.nightEnd = DEFAULT_NIGHT_END;
  s.reminderMin = DEFAULT_REMINDER_MIN;
  s.pomoWorkMin = DEFAULT_POMO_WORK_MIN;
  s.pomoBreakMin = DEFAULT_POMO_BREAK_MIN;

  Preferences p;
  // Legacy namespace of firmware 1.x (serial `wifi` / `key` commands).
  if (p.begin("creds", true)) {
    s.ssid = p.getString("ssid", s.ssid);
    s.pass = p.getString("pass", s.pass);
    s.apiKey = p.getString("key", s.apiKey);
    p.end();
  }
  if (p.begin(kNs, true)) {
    s.ssid = p.getString("ssid", s.ssid);
    s.pass = p.getString("pass", s.pass);
    for (int i = 0; i < kMaxWifi - 1; ++i) {
      char k[8];
      snprintf(k, sizeof(k), "ssid%d", i + 1);
      s.extraSsid[i] = p.getString(k, "");
      snprintf(k, sizeof(k), "pass%d", i + 1);
      s.extraPass[i] = p.getString(k, "");
    }
    s.apiKey = p.getString("key", s.apiKey);
    s.sttKey = p.getString("stt", s.sttKey);
    s.adminPass = p.getString("admin", s.adminPass);
    s.petName = p.getString("name", s.petName);
    s.language = p.getString("lang", s.language);
    s.gender = p.getString("gender", s.gender);
    s.accessory = p.getUChar("acc", s.accessory);
    s.tz = p.getString("tz", s.tz);
    s.nightStart = p.getUShort("nstart", s.nightStart);
    s.nightEnd = p.getUShort("nend", s.nightEnd);
    s.reminderMin = p.getUShort("remind", s.reminderMin);
    s.pomoWorkMin = p.getUChar("pwork", s.pomoWorkMin);
    s.pomoBreakMin = p.getUChar("pbreak", s.pomoBreakMin);
    s.sound = p.getBool("sound", s.sound);
    s.city = p.getString("city", s.city);
    s.lat = p.getFloat("lat", s.lat);
    s.lon = p.getFloat("lon", s.lon);
    s.icsUrl = p.getString("ics", s.icsUrl);
    s.watchFace = p.getBool("wface", s.watchFace);
    s.pixelArt = p.getBool("pixart", s.pixelArt);
    s.events = p.getBool("events", s.events);
    s.brightness = min<uint8_t>(2, p.getUChar("bright", s.brightness));
    const uint16_t obd = p.getUShort("obday", 0);  // month * 100 + day
    s.ownerBMonth = obd / 100;
    s.ownerBDay = obd % 100;
    p.end();
  }
  if (s.petName.isEmpty()) s.petName = PET_DEFAULT_NAME;
  if (s.tz.isEmpty()) s.tz = DEFAULT_TZ;
  if (s.pomoWorkMin == 0) s.pomoWorkMin = DEFAULT_POMO_WORK_MIN;
  if (s.pomoBreakMin == 0) s.pomoBreakMin = DEFAULT_POMO_BREAK_MIN;
  gS = s;
}

Settings get() {
  lock();
  Settings c = gS;
  unlock();
  return c;
}

void save(const Settings& in) {
  Settings s = in;
  {  // compact the Wi-Fi list: main network first, no gaps or duplicates
    String ss[kMaxWifi], pp[kMaxWifi];
    const int n = wifiList(s, ss, pp);
    setWifiList(s, ss, pp, n);
  }
  lock();
  gS = s;
  gRev = gRev + 1;
  unlock();
  Preferences p;
  if (!p.begin(kNs, false)) return;
  p.putString("ssid", s.ssid);
  p.putString("pass", s.pass);
  for (int i = 0; i < kMaxWifi - 1; ++i) {
    char k[8];
    snprintf(k, sizeof(k), "ssid%d", i + 1);
    if (s.extraSsid[i].length()) p.putString(k, s.extraSsid[i]);
    else if (p.isKey(k)) p.remove(k);
    snprintf(k, sizeof(k), "pass%d", i + 1);
    if (s.extraSsid[i].length()) p.putString(k, s.extraPass[i]);
    else if (p.isKey(k)) p.remove(k);
  }
  p.putString("key", s.apiKey);
  p.putString("stt", s.sttKey);
  p.putString("admin", s.adminPass);
  p.putString("name", s.petName);
  p.putString("lang", s.language);
  p.putString("gender", s.gender);
  p.putUChar("acc", s.accessory);
  p.putString("tz", s.tz);
  p.putUShort("nstart", s.nightStart);
  p.putUShort("nend", s.nightEnd);
  p.putUShort("remind", s.reminderMin);
  p.putUChar("pwork", s.pomoWorkMin);
  p.putUChar("pbreak", s.pomoBreakMin);
  p.putBool("sound", s.sound);
  p.putString("city", s.city);
  p.putFloat("lat", s.lat);
  p.putFloat("lon", s.lon);
  p.putString("ics", s.icsUrl);
  p.putBool("wface", s.watchFace);
  p.putBool("pixart", s.pixelArt);
  p.putBool("events", s.events);
  p.putUChar("bright", s.brightness);
  p.putUShort("obday", (uint16_t)(s.ownerBMonth * 100 + s.ownerBDay));
  p.end();
}

void setAccessory(uint8_t a) {
  Settings s = get();
  s.accessory = a;
  save(s);
}

void setSound(bool on) {
  Settings s = get();
  s.sound = on;
  save(s);
}

uint32_t revision() { return gRev; }

String masked(const String& secret) {
  if (secret.isEmpty()) return "<none>";
  String m = secret.substring(0, min<int>(6, secret.length()));
  m += "...";
  if (secret.length() > 10) m += secret.substring(secret.length() - 4);
  m += " (" + String(secret.length()) + ")";
  return m;
}

int wifiList(const Settings& s, String* ssids, String* passes) {
  int n = 0;
  auto add = [&](const String& id, const String& pw) {
    if (id.isEmpty()) return;
    for (int i = 0; i < n; ++i)
      if (ssids[i] == id) return;
    ssids[n] = id;
    passes[n] = pw;
    ++n;
  };
  add(s.ssid, s.pass);
  for (int i = 0; i < kMaxWifi - 1; ++i) add(s.extraSsid[i], s.extraPass[i]);
  return n;
}

void setWifiList(Settings& s, const String* ssids, const String* passes, int n) {
  String ss[kMaxWifi], pp[kMaxWifi];
  int m = 0;
  for (int i = 0; i < n && m < kMaxWifi; ++i) {
    if (ssids[i].isEmpty()) continue;
    bool dup = false;
    for (int j = 0; j < m; ++j) dup |= ss[j] == ssids[i];
    if (dup) continue;
    ss[m] = ssids[i];
    pp[m] = passes[i];
    ++m;
  }
  s.ssid = m > 0 ? ss[0] : String();
  s.pass = m > 0 ? pp[0] : String();
  for (int i = 0; i < kMaxWifi - 1; ++i) {
    s.extraSsid[i] = i + 1 < m ? ss[i + 1] : String();
    s.extraPass[i] = i + 1 < m ? pp[i + 1] : String();
  }
}

bool addWifi(Settings& s, const String& ssid, const String& pass) {
  String ss[kMaxWifi], pp[kMaxWifi];
  int n = wifiList(s, ss, pp);
  for (int i = 0; i < n; ++i) {
    if (ss[i] == ssid) {
      pp[i] = pass;
      setWifiList(s, ss, pp, n);
      return true;
    }
  }
  if (n >= kMaxWifi) return false;
  ss[n] = ssid;
  pp[n] = pass;
  setWifiList(s, ss, pp, n + 1);
  return true;
}

bool removeWifi(Settings& s, const String& ssid) {
  String ss[kMaxWifi], pp[kMaxWifi];
  const int n = wifiList(s, ss, pp);
  for (int i = 0; i < n; ++i) {
    if (ss[i] != ssid) continue;
    ss[i] = "";
    setWifiList(s, ss, pp, n);
    return true;
  }
  return false;
}

}  // namespace settings
