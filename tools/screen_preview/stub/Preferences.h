#pragma once
#include <Arduino.h>
struct Preferences {
  bool begin(const char*, bool) { return false; }
  void end() {}
  String getString(const char*, const String& d) { return d; }
  uint8_t getUChar(const char*, uint8_t d) { return d; }
  uint16_t getUShort(const char*, uint16_t d) { return d; }
  uint32_t getUInt(const char*, uint32_t d) { return d; }
  uint32_t getULong(const char*, uint32_t d) { return d; }
  size_t putULong(const char*, uint32_t) { return 0; }
  bool getBool(const char*, bool d) { return d; }
  size_t putString(const char*, const String&) { return 0; }
  size_t putUChar(const char*, uint8_t) { return 0; }
  size_t putUShort(const char*, uint16_t) { return 0; }
  size_t putUInt(const char*, uint32_t) { return 0; }
  size_t putBool(const char*, bool) { return 0; }
  bool clear() { return true; }
};
