// -----------------------------------------------------------------------------
//  Pepita - pet companion firmware (env "pepita", the default build)
//
//  A tamagotchi built on the animation gallery's sprites and backgrounds:
//  four needs that drop with real time (RTC, also while off), actions from a
//  ring menu, moods, fidgets, sleep, seasonal scenes.
//    tap on Pepita       : cuddles (wakes her when asleep)
//    swipe up / BtnB     : menu            swipe left / BtnA : status / back
//    BtnPWR              : screen off / on
//  Serial: "status", "act pappa|bagnetto|gioca|passeggio|nanna|seduta|...",
//  "time YYYY-MM-DD HH:MM" (local time), "reset".
// -----------------------------------------------------------------------------
#include <Arduino.h>
#include <M5Unified.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <sys/time.h>
#include <time.h>

#include "pet.h"
#include "sprites.h"
#include "ui.h"

extern "C" const uint8_t _binary_assets_gallery_bin_start[];
extern "C" const uint8_t _binary_assets_gallery_bin_end[];
extern "C" const uint8_t _binary_assets_backgrounds_bin_start[];
extern "C" const uint8_t _binary_assets_backgrounds_bin_end[];
#define FONT_BIN(n)                                                  \
  extern "C" const uint8_t _binary_assets_fonts_##n##_vlw_start[]; \
  extern "C" const uint8_t _binary_assets_fonts_##n##_vlw_end[];
FONT_BIN(head)
FONT_BIN(small)
FONT_BIN(body)
#undef FONT_BIN

namespace {

constexpr const char* kTz = "CET-1CEST,M3.5.0,M10.5.0/3";   // Italy
constexpr uint32_t kSaveEveryMs = 5UL * 60 * 1000;
constexpr uint32_t kDimMs = 20000, kOffMs = 45000;
constexpr uint8_t kBright = 160, kDimBright = 40;

M5Canvas gCanvas(&M5.Display);
lgfx::PointerWrapper gWrap[3];
lgfx::VLWfont gHead, gSmall, gBody;
Preferences gPrefs;
String gLine;

uint32_t gLastSave = 0, gLastInput = 0, gLastTick = 0;
bool gRedraw = true;   // after the screen comes back
enum Screen { ON, DIM, OFF } gScr = ON;

bool loadFont(lgfx::VLWfont& f, lgfx::PointerWrapper& w, const uint8_t* s, const uint8_t* e) {
  w.set(s, (uint32_t)(e - s));
  return f.loadFont(&w);
}

// ---- clock: the RTC keeps UTC, the TZ string makes it local ---------------------
bool clockValid() { return time(nullptr) > 1704067200; }   // 2024-01-01

time_t utcEpoch(int y, int mo, int d, int h, int mi, int s) {
  // days from civil (Howard Hinnant), no TZ involved
  y -= mo <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const long days = era * 146097L + (long)doe - 719468L;
  return (time_t)days * 86400 + h * 3600 + mi * 60 + s;
}

void clockBegin() {
  setenv("TZ", kTz, 1);
  tzset();
  if (!M5.Rtc.isEnabled()) {
    Serial.println("[pepita] no RTC");
    return;
  }
  m5::rtc_datetime_t dt;
  if (!M5.Rtc.getDateTime(&dt) || dt.date.year < 2024) {
    Serial.println("[pepita] RTC not set: set the time on the watch");
    return;
  }
  timeval tv = {utcEpoch(dt.date.year, dt.date.month, dt.date.date, dt.time.hours, dt.time.minutes,
                         dt.time.seconds),
                0};
  settimeofday(&tv, nullptr);
}

// Sets local time (from the clock screen or serial) and stores it in the RTC.
void clockSet(tm local) {
  local.tm_isdst = -1;
  const time_t e = mktime(&local);
  timeval tv = {e, 0};
  settimeofday(&tv, nullptr);
  tm utc;
  gmtime_r(&e, &utc);
  if (M5.Rtc.isEnabled()) M5.Rtc.setDateTime(&utc);
  pet::State& s = pet::state();
  s.last = e;   // the time without a clock was counted already (advanceSeconds)
  if (s.born == 0) s.born = e;
  Serial.printf("[pepita] time set %04d-%02d-%02d %02d:%02d\n", local.tm_year + 1900, local.tm_mon + 1,
                local.tm_mday, local.tm_hour, local.tm_min);
}

// ---- persistence ----------------------------------------------------------------------
void save() {
  uint8_t buf[128];
  const size_t n = pet::save(buf, sizeof(buf));
  if (n) gPrefs.putBytes("state", buf, n);
  gLastSave = millis();
}

void load() {
  uint8_t buf[128];
  const size_t n = gPrefs.getBytes("state", buf, sizeof(buf));
  if (n && pet::load(buf, n)) {
    Serial.println("[pepita] state restored");
  } else {
    pet::reset(clockValid() ? time(nullptr) : 0);
    Serial.println("[pepita] a new puppy!");
  }
}

// ---- screen power -----------------------------------------------------------------
void wakeScreen(uint32_t now) {
  gLastInput = now;
  if (gScr == ON) return;
  if (gScr == OFF) M5.Display.wakeup(), gRedraw = true;
  M5.Display.setBrightness(kBright);
  gScr = ON;
}

void screenService(uint32_t now) {
  const uint32_t idle = now - gLastInput;
  if (gScr == ON && idle > kDimMs) {
    M5.Display.setBrightness(kDimBright);
    gScr = DIM;
  } else if (gScr == DIM && idle > kOffMs) {
    M5.Display.sleep();
    gScr = OFF;
  }
}

void printStatus() {
  const pet::State& s = pet::state();
  Serial.printf("Pepita  : Pappa %.0f  Gioia %.0f  Energia %.0f  Igiene %.0f%s\n", s.need[0], s.need[1], s.need[2],
                s.need[3], s.sleeping ? "  (dorme)" : "");
  Serial.printf("Screen  : %s\n", ui::describe());
  if (clockValid()) {
    const time_t t = time(nullptr);
    tm lt;
    localtime_r(&t, &lt);
    Serial.printf("Clock   : %04d-%02d-%02d %02d:%02d, age %d days\n", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
                  lt.tm_hour, lt.tm_min, pet::ageDays(t));
  } else {
    Serial.println("Clock   : not set");
  }
  Serial.printf("Counts  : meals %lu baths %lu games %lu walks %lu tricks %lu cuddles %lu\n", (unsigned long)s.meals,
                (unsigned long)s.baths, (unsigned long)s.games, (unsigned long)s.walks, (unsigned long)s.tricks,
                (unsigned long)s.cuddles);
  Serial.printf("Memory  : PSRAM free %u KB, heap free %u KB\n",
                (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
                (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
}

void console(uint32_t now) {
  while (Serial.available()) {
    const char ch = (char)Serial.read();
    if (ch != '\n' && ch != '\r') {
      if (gLine.length() < 48) gLine += ch;
      continue;
    }
    gLine.trim();
    if (gLine == "status") {
      printStatus();
    } else if (gLine.startsWith("act ")) {
      wakeScreen(now);
      ui::act(gLine.substring(4).c_str(), now);
    } else if (gLine.startsWith("time ")) {
      tm t = {};
      int y, mo, d, h, mi;
      if (sscanf(gLine.c_str() + 5, "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) == 5) {
        t.tm_year = y - 1900, t.tm_mon = mo - 1, t.tm_mday = d, t.tm_hour = h, t.tm_min = mi;
        clockSet(t);
        save();
      } else {
        Serial.println("time YYYY-MM-DD HH:MM");
      }
    } else if (gLine == "reset") {
      pet::reset(clockValid() ? time(nullptr) : 0);
      save();
      Serial.println("[pepita] a new puppy!");
    } else if (gLine.length()) {
      Serial.println("commands: status, act X, time YYYY-MM-DD HH:MM, reset");
    }
    gLine = "";
  }
}

}  // namespace

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  cfg.clear_display = true;
  M5.begin(cfg);
  M5.Display.setBrightness(kBright);

  gCanvas.setColorDepth(16);
  gCanvas.setPsram(true);
  if (!gCanvas.createSprite(M5.Display.width(), M5.Display.height())) Serial.println("[pepita] canvas: out of memory");

  const bool fonts = loadFont(gHead, gWrap[0], _binary_assets_fonts_head_vlw_start, _binary_assets_fonts_head_vlw_end) &&
                     loadFont(gSmall, gWrap[1], _binary_assets_fonts_small_vlw_start, _binary_assets_fonts_small_vlw_end) &&
                     loadFont(gBody, gWrap[2], _binary_assets_fonts_body_vlw_start, _binary_assets_fonts_body_vlw_end);
  const bool ok = spr::begin(_binary_assets_gallery_bin_start,
                             (size_t)(_binary_assets_gallery_bin_end - _binary_assets_gallery_bin_start),
                             _binary_assets_backgrounds_bin_start,
                             (size_t)(_binary_assets_backgrounds_bin_end - _binary_assets_backgrounds_bin_start));
  Serial.printf("[pepita] display %dx%d, sprites %s, %d backgrounds, fonts %s\n", M5.Display.width(),
                M5.Display.height(), ok ? "ok" : "BAD PACK", spr::bgCount(), fonts ? "ok" : "FAILED");

  clockBegin();
  gPrefs.begin("pepita", false);
  load();
  if (clockValid()) pet::advance(time(nullptr));   // what happened while she was off

  ui::begin(fonts ? &gHead : nullptr, fonts ? &gSmall : nullptr, fonts ? &gBody : nullptr);
  srand((unsigned)esp_random());
  const uint32_t now = millis();
  if (!clockValid()) ui::openClock(now);
  gLastInput = gLastTick = gLastSave = now;
}

void loop() {
  M5.update();
  const uint32_t now = millis();

  // ---- time and needs ----
  if (now - gLastTick >= 1000) {
    const float dt = (now - gLastTick) / 1000.0f;
    gLastTick = now;
    if (clockValid()) {
      const time_t t = time(nullptr);
      pet::advance(t);
      tm lt;
      localtime_r(&t, &lt);
      ui::setClock(true, lt);
    } else {
      pet::advanceSeconds(dt);
      ui::setClock(false, tm());
    }
  }

  // ---- input ----
  if (M5.Touch.isEnabled()) {
    const auto t = M5.Touch.getDetail();
    if (t.wasPressed()) {
      const bool wasOff = gScr != ON;
      wakeScreen(now);
      if (!wasOff) ui::touchDown(t.x, t.y, now);   // the touch that wakes the screen does nothing else
    }
    if (t.wasReleased() && gScr == ON) ui::touchUp(t.x, t.y, now);
  }
  if (M5.BtnA.wasClicked()) {
    if (gScr == ON) ui::back(now);
    wakeScreen(now);
  }
  if (M5.BtnB.wasClicked()) {
    if (gScr == ON) ui::menu(now);
    wakeScreen(now);
  }
  if (M5.BtnPWR.wasClicked()) {
    if (gScr == ON) {
      M5.Display.sleep();
      gScr = OFF;
    } else {
      wakeScreen(now);
    }
  }
  console(now);

  tm set;
  if (ui::takeClock(set)) {
    clockSet(set);
    save();
  }
  if (ui::takeSaveRequest() || now - gLastSave >= kSaveEveryMs) save();

  screenService(now);
  const bool changed = ui::update(now);
  if (gScr != OFF && (changed || gRedraw)) {
    gRedraw = false;
    ui::render(&gCanvas, now);
    gCanvas.pushSprite(0, 0);
  }
  delay(gScr == OFF ? 30 : 4);
}
