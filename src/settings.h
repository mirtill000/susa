// -----------------------------------------------------------------------------
//  settings.h - user settings stored in NVS (namespace "cfg"), editable from
//  the phone through the web portal. Thread-safe: get() returns a copy.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

constexpr int kMaxWifi = 5;   // known Wi-Fi networks (main + 4 more)

struct Settings {
  // Network / services. ssid/pass is the main network; the others are tried
  // too: the watch joins the strongest known network in range.
  String ssid;
  String pass;
  String extraSsid[kMaxWifi - 1];
  String extraPass[kMaxWifi - 1];
  String apiKey;       // Anthropic
  String sttKey;       // speech-to-text (Deepgram)
  String adminPass;    // web panel + OTA password ("" = LAN panel disabled)
  // Pet
  String petName;
  String language;     // "it" | "en" | "it+en"
  String gender;       // "f" | "m" (for Claude's Italian grammar)
  uint8_t accessory = 0;
  // Time
  String tz;
  uint16_t nightStart = 0;  // minutes after midnight
  uint16_t nightEnd = 0;
  // Companion features
  uint16_t reminderMin = 0; // 0 = off
  uint8_t pomoWorkMin = 25;
  uint8_t pomoBreakMin = 5;
  bool sound = true;
  // Assistant
  String city;         // weather location (geocoded once)
  float lat = 0, lon = 0;  // 0,0 = unknown
  String icsUrl;       // private iCal link of your calendar ("" = off)
  bool watchFace = true;   // clock face when the screen dims
  bool pixelArt = false;   // false = realistic avatar, true = the old pixel-art Pepita
  bool events = true;      // seasonal events (Christmas, Halloween, birthdays...)
  uint8_t ownerBDay = 0, ownerBMonth = 0;  // owner's birthday (0 = not set)
  uint8_t brightness = 1;  // screen brightness when active: 0 low, 1 medium, 2 high
};

namespace settings {

void begin();              // load from NVS (with secrets.h / legacy fallbacks)
Settings get();            // copy
void save(const Settings& s);

// Convenience single-field updates (persisted immediately).
void setAccessory(uint8_t a);
void setSound(bool on);

// Increments on every save(): tasks compare it to reload what they cache.
uint32_t revision();

String masked(const String& secret);  // "sk-ant...ABCD (108)"

// Known Wi-Fi networks, main first, without empty slots. Returns how many.
int wifiList(const Settings& s, String* ssids, String* passes);
// Rewrites the slots from a list (drops empties and duplicates, main first).
void setWifiList(Settings& s, const String* ssids, const String* passes, int n);
// Adds or updates a network (kept in its slot if already known). false = list full.
bool addWifi(Settings& s, const String& ssid, const String& pass);
bool removeWifi(Settings& s, const String& ssid);

}  // namespace settings
