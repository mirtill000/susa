// -----------------------------------------------------------------------------
//  ui_renderer.h - CavieBuddy screens for the 466x466 round AMOLED, drawn as
//  in the mockups: home (status bar, pixel-art dog, name + level, 5 hearts),
//  activity scenes, conversation, pages (needs, memory, timer, growth/style),
//  radial menu, notifications, voice, mini-games, setup QR, OTA progress.
//  Owned and called exclusively by the UI task (core 1).
// -----------------------------------------------------------------------------
#pragma once

#include <M5Unified.h>

#include "companion.h"
#include "mjpeg_player.h"
#include "pet_state.h"

enum class Page : uint8_t { Home = 0, Needs, Memory, Timer, Style, Count };

constexpr int kMenuItems = 8;

// Everything the screens need besides the pet itself (built by the UI task).
struct UiModel {
  Page page = Page::Home;
  bool menuOpen = false;
  bool voiceRecording = false;
  bool voiceWaiting = false;      // clip sent, waiting for transcript/reply
  float voiceLevel = 0;
  float voiceProgress = 0;
  uint8_t styleSel = 0;           // accessory being previewed on the Style page
  uint8_t accessory = 0;          // equipped accessory
  bool night = false;
  bool timeValid = false;
  uint8_t hour = 0, minute = 0;
  int battery = -1;               // %, -1 unknown
  bool charging = false;
  bool wifiOn = false;
  bool muted = false;
  companion::Pomo pomo = companion::Pomo::Off;
  uint32_t pomoRemainS = 0, pomoTotalS = 1;
  uint8_t pomoDone = 0;
  char petName[20] = "Pepita";
  bool italian = true;
  bool setupMode = false;
  char apSsid[24] = {0};
  char apPass[12] = {0};
  int ota = -1;
  char toast[48] = {0};           // short message, e.g. "Microfono non disponibile"
  uint32_t toastUntilMs = 0;
};

class UiRenderer {
 public:
  bool begin();
  void render(const PetState& s, const UiModel& m, uint32_t nowMs);

  // ---- Hit testing (screen coordinates) ----
  int menuItemAt(int x, int y) const;          // -1 = none
  int noticeButtonAt(int x, int y) const;      // 1 = yes, 0 = no, -1 = none
  bool dogAt(int x, int y, const PetState& s) const;
  int styleArrowAt(int x, int y) const;        // -1 left, +1 right, 0 none
  bool timerCenterAt(int x, int y) const;

  static const char* menuLabel(int i, bool italian);

  bool usingSprite() const { return sprite_ != nullptr; }
  bool setSpriteMode(bool on);
  void showTestPattern(uint32_t nowMs) { testUntilMs_ = nowMs + 4000; }
  uint32_t frames() const { return frames_; }
  uint32_t lastFrameUs() const { return lastFrameUs_; }
  int width() const { return w_; }
  int height() const { return h_; }

 private:
  using G = lgfx::LGFXBase;

  // Screens
  void drawHome(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawConversation(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawNeeds(G* g, const PetState& s, const UiModel& m);
  void drawMemory(G* g, const PetState& s, const UiModel& m);
  void drawTimer(G* g, const UiModel& m, uint32_t now);
  void drawStyle(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawMenu(G* g, const UiModel& m, uint32_t now);
  void drawNotice(G* g, const PetState& s, uint32_t now);
  void drawVoice(G* g, const UiModel& m, uint32_t now);
  void drawGame(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawSetup(G* g, const UiModel& m);
  void drawOta(G* g, const UiModel& m);
  void drawToast(G* g, const UiModel& m, uint32_t now);

  // Pieces
  void drawStatusBar(G* g, const UiModel& m, int y);
  void drawNightSky(G* g, uint32_t now);
  void drawPageDots(G* g, const UiModel& m);
  void drawDogScene(G* g, const PetState& s, const UiModel& m, int cx, int cy, int scale,
                    uint32_t now, bool allowScene);
  void drawNameLine(G* g, const PetState& s, const UiModel& m, int baseline);
  void drawHearts(G* g, const PetState& s, int cy);
  void drawBubble(G* g, const char* text, int topY, int maxLines, uint32_t shownMs, uint32_t now,
                  bool small);
  void drawWaveform(G* g, int cy, float level, bool active, uint32_t now);
  void drawThinkingDots(G* g, int cx, int cy, uint32_t now);
  void drawConfetti(G* g, uint32_t now);
  bool drawClipIfAny(G* g, Mood mood, uint32_t now);
  void drawTestPattern(G* g);
  void bar(G* g, int x, int y, int w, int h, uint8_t value, uint16_t color);

  int dogScale(const PetState& s) const;
  void updateAnim(const PetState& s, uint32_t now);

  struct Anim {
    uint32_t nextBlinkMs = 0;
    uint32_t blinkStartMs = 0;
    uint32_t replySeq = 0;
    uint32_t replyShownMs = 0;
    uint32_t levelSeq = 0;
    uint32_t confettiMs = 0;
    uint32_t noticeSeq = 0;
    uint32_t noticeShownMs = 0;
    float wave[24] = {0};
    uint8_t waveHead = 0;
    uint32_t lastWaveMs = 0;
  };

  M5Canvas* sprite_ = nullptr;
  M5Canvas* clipSprite_ = nullptr;
  MjpegPlayer player_;
  bool hasClip_[(int)Mood::Count] = {false};
  int clipMood_ = -1;
  uint32_t nextClipFrameMs_ = 0;

  uint32_t testUntilMs_ = 0;
  uint32_t frames_ = 0;
  uint32_t lastFrameUs_ = 0;
  int w_ = 466, h_ = 466, cx_ = 233, cy_ = 233;
  Anim a_;
};
