// -----------------------------------------------------------------------------
//  ui_renderer.h - CavieBuddy screens for the 466x466 round AMOLED, drawn as
//  in the mockups: home (status bar, pixel-art dog, name + level, 5 hearts),
//  activity scenes, conversation, pages (needs, memory, timer, growth/style),
//  radial menu, notifications, voice, mini-games, setup QR, OTA progress.
//  v3: sky by time of day, seasons and real weather, watch face, agenda
//  (notes, shopping, to-dos, reminders, calendar), wrist tools, arcade room,
//  shop, daily challenges, morning briefing and answers to questions.
//  The extra screens live in ui_screens.cpp and ui_games.cpp.
//  Owned and called exclusively by the UI task (core 1).
// -----------------------------------------------------------------------------
#pragma once

#include <M5Unified.h>

#include "assistant.h"
#include "backdrop.h"
#include "calendar.h"
#include "companion.h"
#include "mjpeg_player.h"
#include "pet_art.h"
#include "pet_state.h"
#include "sprite_anim.h"
#include "tools.h"
#include "weather.h"

enum class Page : uint8_t { Home = 0, Needs, Agenda, Tools, Timer, Memory, Style, Weather, Progress, Count };

// Full-screen panels opened from the menu (or by events) on top of the pages.
enum class Overlay : uint8_t { None = 0, Arcade, Shop, Challenges, Briefing, Answer, NoteView, Relax, Walk,
                               Settings, Tricks };

constexpr int kMenuItems = 12;
constexpr int kMenuPages = 2;   // v3.8: 6 buttons per page
constexpr int kAgendaTabs = 5;   // notes, shopping, to-do, reminders, calendar
constexpr int kAgendaRows = 4;

// Little things Pepita does by herself when idle on the home screen.
enum class Quirk : uint8_t { None = 0, Sneeze, Scratch, ChaseTail, Yawn };

// What a tap hit (see UiRenderer::hitTest).
enum class Hit : uint8_t { None = 0, Prev, Next, Item, Back, BtnLeft, BtnRight, Center, Chip, Toggle };
struct HitResult {
  Hit hit = Hit::None;
  int index = -1;
  uint16_t id = 0;
};

// Everything the screens need besides the pet itself (built by the UI task).
struct UiModel {
  Page page = Page::Home;
  Overlay overlay = Overlay::None;
  int overlaySel = 0;             // arcade game / shop item shown
  bool overlayCover = false;      // v3.8: arcade / shop show their cover first (mockup)
  uint32_t overlaySinceMs = 0;
  bool menuOpen = false;
  uint8_t menuPage = 0;           // v3.8: menu page (6 buttons each)
  uint8_t agendaTab = 0;
  int agendaScroll = 0;
  tools::Tool tool = tools::Tool::None;
  bool watchFace = false;         // dimmed screen shows the clock face
  bool pixelArt = false;          // old pixel-art Pepita instead of the realistic one
  uint8_t month = 0, day = 0, wday = 0;
  uint32_t bounceMs = 0;          // tap on the dog: little hop
  uint8_t eventHat = 0;           // pa::EventHat of the seasonal event (0 = none)
  uint8_t eventKind = 0;          // events::Kind
  bool eventPeak = false;         // the big day itself
  // Motion (v3.3)
  bool imu = false;               // accelerometer present
  float tiltX = 0, tiltY = 0;     // smoothed tilt for the home parallax (-1..1)
  uint32_t shakeOffMs = 0;        // Pepita shakes off the water (shake after the bath)
  uint32_t calledMs = 0;          // double tap on the glass: she turns and barks
  bool dnd = false;               // face down: do not disturb, she sleeps
  uint32_t stepsToday = 0, stepsYesterday = 0, stepGoal = 6000;
  uint32_t walkStartMs = 0, walkSteps = 0;   // live real walk (Overlay::Walk)
  uint32_t walkLastStepMs = 0;              // last time the walk count went up
  char noteText[assist::kTextBytes] = {0};  // NoteView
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
  bool female = true;             // Pepita's grammatical gender (Italian captions)
  bool italian = true;
  bool setupMode = false;
  char apSsid[24] = {0};
  char apPass[12] = {0};
  int ota = -1;
  // v3.4 settings panel
  uint8_t brightLevel = 1;        // 0 low, 1 medium, 2 high
  uint8_t langMode = 0;           // 0 italiano, 1 English, 2 italiano + inglese
  char wifiSsid[33] = {0};
  uint8_t wifiKnown = 1;         // saved Wi-Fi networks (Settings screen)
  char ip[16] = {0};
  char toast[48] = {0};           // short message, e.g. "Microfono non disponibile"
  uint32_t toastUntilMs = 0;
};

class UiRenderer {
 public:
  bool begin();
  void render(const PetState& s, const UiModel& m, uint32_t nowMs);
  void yawn(uint32_t nowMs);                   // stretch and yawn (woken up)

  // ---- Hit testing (screen coordinates) ----
  // Pages Agenda/Tools and all overlays.
  HitResult hitTest(const UiModel& m, int x, int y) const;
  // Item ids currently listed on the Agenda page (refreshed while drawing).
  assist::List agendaList(uint8_t tab) const;
  int menuItemAt(int x, int y, int page) const;   // -1 = none
  int noticeButtonAt(int x, int y) const;      // 1 = yes, 0 = no, -1 = none
  bool dogAt(int x, int y, const PetState& s) const;
  int styleArrowAt(int x, int y) const;        // -1 left, +1 right, 0 none
  bool timerCenterAt(int x, int y) const;
  int timerButtonAt(int x, int y) const;       // -1 play/pause (left), +1 stop (right), 0 none

  static const char* menuLabel(int i, bool italian);
  static const char* agendaTabName(uint8_t tab, bool italian);
  static const uint16_t kTimerPresetsS[6];

  bool usingSprite() const { return sprite_ != nullptr; }
  bool setSpriteMode(bool on);
  void showTestPattern(uint32_t nowMs) { testUntilMs_ = nowMs + 4000; }
  // Level-up celebration (full screen for a few seconds, tap to close).
  bool levelUpActive(uint32_t nowMs) const {
    return a_.levelUpMs && nowMs - a_.levelUpMs < kLevelUpMs;
  }
  void dismissLevelUp() { a_.levelUpMs = 0; }
  void showLevelUp(uint32_t nowMs) { a_.levelUpMs = nowMs ? nowMs : 1; a_.confettiMs = nowMs; }
  static constexpr uint32_t kLevelUpMs = 5000;
  void blinkAt(uint32_t ms) { a_.blinkStartMs = ms; a_.nextBlinkMs = ms + 4000; }  // previews
  // Previews: no idle quirk for a while (still frames of the mockups).
  void holdQuirks(uint32_t nowMs) { a_.quirk = Quirk::None; a_.nextQuirkMs = nowMs + 3600000; }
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
  // v3 screens (ui_screens.cpp)
  void drawAgenda(G* g, const UiModel& m, uint32_t now);
  void drawTools(G* g, const UiModel& m, uint32_t now);
  void drawWatchFace(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawArcade(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawShop(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawChallenges(G* g, const UiModel& m, uint32_t now);
  void drawBriefing(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawAnswer(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawNoteView(G* g, const UiModel& m);
  void drawOverlay(G* g, const PetState& s, const UiModel& m, uint32_t now);
  // v3.4 screens (ui_screens.cpp)
  void drawLevelUp(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawProgress(G* g, const PetState& s, const UiModel& m);   // v3.8 page
  void drawWeather(G* g, const UiModel& m, uint32_t now);
  void drawSettings(G* g, const UiModel& m, uint32_t now);
  void drawTricks(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawSceneHeader(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawCarouselArrows(G* g);
  void drawRelax(G* g, const UiModel& m, uint32_t now);
  void drawRelaxVisual(G* g, int sound, int cx, int cy, int r, bool on, uint32_t now, bool it);
  // Scenery (ui_screens.cpp)
  void drawSky(G* g, const UiModel& m, uint32_t now);
  // v3.4: Pepita's painted living room (returns false if unavailable -> sky).
  // bare: the room without the rug (v3.8 care scenes and tricks).
  bool drawRoom(G* g, const UiModel& m, uint32_t now, bool bare = false);
  // v3.9: Pepita cut from the mockups (rnd::), nullptr when there is none
  const char* renderName(const PetState& s, const UiModel& m) const;
  bool sleepingPose(const PetState& s, const UiModel& m) const;
  bool drawRenderScene(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void drawWindow(G* g, const UiModel& m, int dx, int dy, uint32_t now);
  backdrop::Id roomVariant(const UiModel& m) const;
  void drawWeatherFx(G* g, const UiModel& m, uint32_t now);
  void drawDecor(G* g, int cx, int groundY, int size);
  // Seasonal event: props behind the dog (front = false) and particles in front.
  void drawEventScene(G* g, const UiModel& m, int cx, int groundY, int size, uint32_t now, bool front);
  void drawWeatherBadge(G* g, int cx, int baseline);
  // Games (ui_games.cpp)
  void drawGameOrbit(G* g, const UiModel& m, uint32_t now);
  void drawGameSimon(G* g, const UiModel& m, uint32_t now);
  void drawGameDig(G* g, const UiModel& m, uint32_t now);
  void drawGameRunner(G* g, const UiModel& m, uint32_t now);
  void drawGameRhythm(G* g, const UiModel& m, uint32_t now);
  void drawGameIcon(G* g, int kind, int cx, int cy, int size, bool locked);
  void drawGameMaze(G* g, const UiModel& m, uint32_t now);
  void drawGameBalance(G* g, const UiModel& m, uint32_t now);
  void drawGameSled(G* g, const UiModel& m, uint32_t now);
  void drawGameFrisbee(G* g, const UiModel& m, uint32_t now);
  void drawGameSays(G* g, const UiModel& m, uint32_t now);
  void drawGameFireflies(G* g, const UiModel& m, uint32_t now);
  void drawGameSteady(G* g, const UiModel& m, uint32_t now);
  void drawGameCatch(G* g, const UiModel& m, uint32_t now);
  void drawGameReflex(G* g, const UiModel& m, uint32_t now);
  void drawGameIntro(G* g, const UiModel& m, uint32_t now);
  void drawGameResult(G* g, const PetState& s, const UiModel& m, uint32_t now);
  // Game HUD (v3.5): painted background, translucent chips, bezel arc, hearts.
  bool gameBg(G* g, int backdropId);   // false = no picture (dark page drawn)
  void shade(int x, int y, int w, int h, int r, int keep);
  int hudChip(G* g, int cx, int cy, const char* text, uint16_t textColor, pa::Icon icon, uint16_t iconColor,
              int h = 34, const lgfx::IFont* font = nullptr);
  void hudTimer(G* g, int cx, int cy, uint32_t ms);
  void bezel(G* g, float frac, uint16_t color);
  void hudHearts(G* g, int cx, int cy, int n, int total, int size = 18);
  void arcText(G* g, const char* t, int cx, int topY, float R, uint16_t color, uint16_t shadow);
  void drawWalk(G* g, const PetState& s, const UiModel& m, uint32_t now);
  void refreshCache(uint32_t now);

  // Pieces
  void drawStatusBar(G* g, const UiModel& m, int y);
  void drawNightSky(G* g, uint32_t now);
  void drawFireflies(uint32_t now);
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
  void dimFrame();
  bool drawClipIfAny(G* g, Mood mood, uint32_t now);
  void drawTestPattern(G* g);
  void bar(G* g, int x, int y, int w, int h, uint8_t value, uint16_t color);

  int dogScale(const PetState& s) const;
  int homeDogCY(const PetState& s) const;
  void updateAnim(const PetState& s, const UiModel& m, uint32_t now);
  // Smooth blink: 0 open, 1 = lids at 1/3, 2 = at 2/3, 3 = closed.
  uint8_t blinkStage(uint32_t now) const;
  // Eyes + lids of the sitting dog for this frame (blink, drowsy half lids).
  void applyBlink(pa::Eyes& eyes, pa::Pose& pose, bool sleepy, uint32_t now) const;
  // Springy ears driven by the vertical acceleration of the dog (yTop = top of the
  // sprite on screen, sub-pixel).
  void earPhysics(pa::Pose& pose, float yTop, int size, uint32_t now);

  struct Anim {
    uint32_t nextBlinkMs = 0;
    uint32_t blinkStartMs = 0;
    uint32_t replySeq = 0;
    uint32_t replyShownMs = 0;
    uint32_t levelSeq = 0;
    uint32_t confettiMs = 0;
    uint32_t levelUpMs = 0;
    uint32_t noticeSeq = 0;
    uint32_t noticeShownMs = 0;
    float wave[24] = {0};
    uint8_t waveHead = 0;
    uint32_t lastWaveMs = 0;
    Quirk quirk = Quirk::None;
    uint32_t quirkStartMs = 0;
    uint32_t nextQuirkMs = 0;
    uint32_t flashMs = 0;          // storm lightning
    // ear spring: e > 0 ears bounced up, e < 0 hanging longer
    float earE = 0, earV = 0, earPrevY = 0, earPrevVel = 0, earAcc = 0;
    uint32_t earMs = 0;
  };

  // Data from the other modules, refreshed a few times per second only.
  struct Cache {
    uint32_t atMs = 0;
    weather::Now wx;
    cal::Event events[cal::kMaxEvents];
    int eventCount = 0;
    assist::Item items[kAgendaRows];
    int itemCount = 0;          // visible rows
    int listTotal = 0;          // whole list
    uint8_t tab = 255;
    int scroll = -1;
    uint32_t rev = 0;
  };
  mutable Cache c_;
  uint8_t agendaTabDrawn_ = 0;
  int agendaScrollReq_ = 0;

  M5Canvas* sprite_ = nullptr;
  M5Canvas* clipSprite_ = nullptr;
  MjpegPlayer player_;
  bool hasClip_[(int)Mood::Count] = {false};
  int clipMood_ = -1;
  uint32_t nextClipFrameMs_ = 0;

  uint32_t testUntilMs_ = 0;
  uint32_t frames_ = 0;
  uint8_t eventHat_ = 0;
  anim::SpriteAnimator petAnim_;   // v3.10: Pepita's state animation on the home
  float parX_ = 0, parY_ = 0;      // home parallax from the tilt (-1..1)
  uint32_t lastFrameUs_ = 0;
  int w_ = 466, h_ = 466, cx_ = 233, cy_ = 233;
  Anim a_;
};
