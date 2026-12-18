// Host stub of the bits of Arduino used by the UI code (preview tool only).
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <stdarg.h>
#include <string>
#include <algorithm>
using std::min; using std::max;
#define F(x) x
#define PROGMEM
#define FPSTR(x) x
#define log_i(...) do{}while(0)
#define log_w(...) do{}while(0)
#define log_d(...) do{}while(0)
#define log_e(...) do{}while(0)
#define constrain(a, lo, hi) ((a) < (lo) ? (lo) : ((a) > (hi) ? (hi) : (a)))
uint32_t millis(); uint32_t micros();
inline uint32_t esp_random() { return (uint32_t)rand() * 2654435761u; }
inline bool psramFound() { return true; }
inline void delay(uint32_t) {}
class String {
 public:
  std::string s;
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& x) : s(x) {}
  String(int v) : s(std::to_string(v)) {}
  String(unsigned v) : s(std::to_string(v)) {}
  String(long v) : s(std::to_string(v)) {}
  String(unsigned long v) : s(std::to_string(v)) {}
  const char* c_str() const { return s.c_str(); }
  size_t length() const { return s.size(); }
  bool isEmpty() const { return s.empty(); }
  void reserve(size_t n) { s.reserve(n); }
  String substring(size_t a, size_t b = std::string::npos) const { if (a > s.size()) return String(); return String(s.substr(a, b == std::string::npos ? b : b - a)); }
  int indexOf(char c, int from = 0) const { auto p = s.find(c, from); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(const String& x) const { auto p = s.find(x.s); return p == std::string::npos ? -1 : (int)p; }
  bool startsWith(const String& x) const { return s.rfind(x.s, 0) == 0; }
  void trim() { while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back(); size_t i = 0; while (i < s.size() && isspace((unsigned char)s[i])) ++i; s.erase(0, i); }
  long toInt() const { return atol(s.c_str()); }
  void toLowerCase() { for (auto& c : s) c = tolower(c); }
  bool concat(const char* p, size_t n) { s.append(p, n); return true; }
  String& operator+=(const String& o) { s += o.s; return *this; }
  String& operator+=(const char* o) { s += o; return *this; }
  String& operator+=(char c) { s += c; return *this; }
  bool operator==(const String& o) const { return s == o.s; }
  bool operator==(const char* o) const { return s == o; }
  bool operator!=(const String& o) const { return s != o.s; }
  bool operator!=(const char* o) const { return s != o; }
  friend String operator+(const String& a, const String& b) { return String(a.s + b.s); }
  friend String operator+(const String& a, const char* b) { return String(a.s + b); }
  friend String operator+(const char* a, const String& b) { return String(std::string(a) + b.s); }
};
struct SerialStub {
  void println(const char* s = "") { ::printf("%s\n", s); }
  void printf(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); }
  void print(const char* s) { ::printf("%s", s); }
};
extern SerialStub Serial;
struct EspStub { uint32_t getFreePsram() { return 8u << 20; } };
extern EspStub ESP;
