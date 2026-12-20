// -----------------------------------------------------------------------------
//  CavieBuddy - animation gallery firmware (env "gallery", the default build)
//
//  Shows Pepita's animations one per page:
//    swipe left / right  : next / previous animation (wraps around)
//    swipe up / down     : next / previous background (or none)
//    tap                 : pause / play
//    BtnA / BtnB         : previous / next          BtnPWR : pause / play
//    hold BtnA / BtnB    : previous / next background
//  Serial: "status" prints fps, frame time and memory; "go N" jumps to page N;
//  "bg N" shows background N (0 = none).
//
//  The complete pet firmware is still in src/ (env "pet").
// -----------------------------------------------------------------------------
#include <Arduino.h>
#include <M5Unified.h>
#include <esp_heap_caps.h>

#include "gallery.h"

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

M5Canvas gCanvas(&M5.Display);
// the wrappers must outlive the fonts (glyphs are read through them)
lgfx::PointerWrapper gWrap[3];
lgfx::VLWfont gHead, gSmall, gBody;

uint32_t gFrames = 0, gFpsT0 = 0, gLastUs = 0;
float gFps = 0;
String gLine;

bool loadFont(lgfx::VLWfont& f, lgfx::PointerWrapper& w, const uint8_t* s, const uint8_t* e) {
  w.set(s, (uint32_t)(e - s));
  return f.loadFont(&w);
}

void console() {
  while (Serial.available()) {
    const char ch = (char)Serial.read();
    if (ch != '\n' && ch != '\r') {
      if (gLine.length() < 40) gLine += ch;
      continue;
    }
    gLine.trim();
    if (gLine == "status") {
      int slots = 0, used = 0;
      size_t bytes = 0;
      gal::stats(slots, used, bytes);
      Serial.printf("Gallery : page %d/%d%s, %.1f fps drawn, last frame %lu us\n", gal::current() + 1, gal::count(),
                    gal::paused() ? " (paused)" : "", gFps, (unsigned long)gLastUs);
      Serial.printf("Backgr. : %d/%d %s\n", gal::background() + 1, gal::backgroundCount(),
                    gal::background() >= 0 ? gal::backgroundName(gal::background()) : "(none)");
      Serial.printf("Frames  : %d/%d decoded, cache %u KB, canvas %u KB, PSRAM free %u KB, heap free %u KB\n", used,
                    slots, (unsigned)(bytes / 1024), (unsigned)(466 * 466 * 2 / 1024),
                    (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
                    (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    } else if (gLine.startsWith("go ")) {
      gal::go(gLine.substring(3).toInt() - 1, millis());
    } else if (gLine.startsWith("bg ")) {
      gal::setBackground(gLine.substring(3).toInt() - 1, millis());
      Serial.printf("Background: %s\n", gal::background() >= 0 ? gal::backgroundName(gal::background()) : "none");
    } else if (gLine.length()) {
      Serial.println("commands: status, go N, bg N (0 = none)");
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
  M5.Display.setBrightness(160);

  gCanvas.setColorDepth(16);
  gCanvas.setPsram(true);
  if (!gCanvas.createSprite(M5.Display.width(), M5.Display.height()))
    Serial.println("[gallery] canvas: out of memory");
  Serial.printf("[gallery] display %dx%d, canvas %dx%d, %u bytes\n", M5.Display.width(), M5.Display.height(),
                gCanvas.width(), gCanvas.height(), (unsigned)gCanvas.bufferLength());

  const bool fonts = loadFont(gHead, gWrap[0], _binary_assets_fonts_head_vlw_start, _binary_assets_fonts_head_vlw_end) &&
                     loadFont(gSmall, gWrap[1], _binary_assets_fonts_small_vlw_start, _binary_assets_fonts_small_vlw_end) &&
                     loadFont(gBody, gWrap[2], _binary_assets_fonts_body_vlw_start, _binary_assets_fonts_body_vlw_end);
  if (fonts) gal::setFonts(&gHead, &gSmall, &gBody);

  const size_t len = (size_t)(_binary_assets_gallery_bin_end - _binary_assets_gallery_bin_start);
  const bool ok = gal::begin(_binary_assets_gallery_bin_start, len);
  Serial.printf("[gallery] %s: %d animations, %u KB, fonts %s\n", ok ? "ok" : "BAD PACK", gal::count(),
                (unsigned)(len / 1024), fonts ? "ok" : "FAILED");
  const size_t bgLen = (size_t)(_binary_assets_backgrounds_bin_end - _binary_assets_backgrounds_bin_start);
  const bool bgOk = gal::setBackgrounds(_binary_assets_backgrounds_bin_start, bgLen);
  Serial.printf("[gallery] backgrounds %s: %d, %u KB\n", bgOk ? "ok" : "BAD PACK", gal::backgroundCount(),
                (unsigned)(bgLen / 1024));
  gal::go(0, millis());
  gFpsT0 = millis();
}

void loop() {
  M5.update();
  const uint32_t now = millis();

  if (M5.Touch.isEnabled()) {
    const auto t = M5.Touch.getDetail();
    if (t.wasPressed()) gal::touchDown(t.x, t.y, now);
    else if (t.isPressed()) gal::touchMove(t.x, t.y, now);
    if (t.wasReleased()) gal::touchUp(t.x, t.y, now);
  }
  if (M5.BtnA.wasClicked()) gal::prev(now);
  if (M5.BtnB.wasClicked()) gal::next(now);
  if (M5.BtnA.wasHold()) gal::nextBackground(-1, now);
  if (M5.BtnB.wasHold()) gal::nextBackground(1, now);
  if (M5.BtnPWR.wasClicked()) gal::togglePause(now);
  console();

  // draw only when something changed (a new frame, a swipe, pause)
  if (gal::update(now)) {
    const uint32_t t0 = micros();
    gal::render(&gCanvas, now);
    gCanvas.pushSprite(0, 0);
    gLastUs = micros() - t0;
    ++gFrames;
  }
  if (now - gFpsT0 >= 2000) {
    gFps = gFrames * 1000.0f / (now - gFpsT0);
    gFrames = 0;
    gFpsT0 = now;
  }
  delay(4);
}
