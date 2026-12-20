// -----------------------------------------------------------------------------
//  ui.cpp - screens, behaviour (idle, moods, actions), input
// -----------------------------------------------------------------------------
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pet.h"
#include "sprites.h"

namespace ui {
namespace {

// ---- look -------------------------------------------------------------------------
const uint32_t kWhite = 0xFFFFFFu, kSoft = 0xE6DFF0u, kDim = 0xA59DB5u, kPink = 0xF27BA6u, kGold = 0xF5C542u,
               kPlum = 0x2E2540u, kRing = 0x6B5A86u;
const uint32_t kNeedCol[pet::NEEDS] = {0xF5A23Cu, 0xF27BA6u, 0x5FC7F2u, 0x7BD88Fu};
constexpr float kScale = 1.15f;   // Pepita's size on her scene (frames are 256 px)
constexpr int kTopY = 128;         // she never goes above this row (the texts)

const lgfx::IFont* gTitle = nullptr;
const lgfx::IFont* gInfo = nullptr;
const lgfx::IFont* gText = nullptr;
int gW = 466, gH = 466, gCx = 233, gCy = 233;

// ---- clock ----------------------------------------------------------------------------
bool gClockOk = false;
tm gNow = {};

// ---- animations by name (looked up once) ------------------------------------------
enum A {
  A_RESPIRA, A_PALPEBRE, A_SCODINZOLA, A_FELICE, A_CURIOSA, A_TRISTE, A_AFFAMATA, A_DORME, A_MANGIA,
  A_BAGNETTO, A_PALLINA, A_CAMMINA, A_CORRI, A_SALTA, A_SEDUTA, A_ZAMPA, A_ABBAIA, A_ROTOLA, A_COUNT
};
const char* kAnimId[A_COUNT] = {"respira", "palpebre", "scodinzola", "felice",   "curiosa", "triste",
                                "affamata", "dorme",   "mangia",     "bagnetto", "pallina", "cammina",
                                "corri",   "salta",    "seduta",     "zampa",    "abbaia",  "rotola"};
int gA[A_COUNT];
int anim(int k) { return gA[k] >= 0 ? gA[k] : gA[A_RESPIRA]; }

// ---- scenes -----------------------------------------------------------------------------
enum Ctx { C_HOME, C_SLEEP, C_PLAY, C_WALK };
int sceneBg(Ctx ctx) {
  const int mon = gClockOk ? gNow.tm_mon + 1 : 0;
  if (ctx == C_HOME && pet::state().bgFixed >= 0 && pet::state().bgFixed < spr::bgCount())
    return pet::state().bgFixed;
  switch (ctx) {
    case C_SLEEP:
    case C_PLAY: return spr::bgFind("playroom");
    case C_WALK: {
      if (mon == 12 || mon == 1 || mon == 2) return spr::bgFind("snowy_evening");
      if (mon >= 6 && mon <= 8) return spr::bgFind("beach");
      const bool garden = gClockOk && (gNow.tm_mday & 1);   // every other day, the garden
      if (garden) return spr::bgFind("japanese_garden");
      return spr::bgFind(mon >= 9 && mon <= 11 ? "autumn_park" : "spring_park");
    }
    default: return spr::bgFind(mon == 12 ? "christmas_home" : "living_room");
  }
}

// ---- behaviour --------------------------------------------------------------------
// An activity: up to 4 animations in a row on a scene, then back home.
struct Step {
  int anim;
  uint32_t ms;
};
struct Activity {
  Step step[4];
  int n = 0, i = 0;
  uint32_t t0 = 0;   // start of the current step
  int bg = -1;
  bool on = false;
};
Activity gAct;

Screen gScreen = HOME;
int gIdle = A_RESPIRA;           // the loop she rests in
uint32_t gIdleT0 = 0;
int gFidget = -1;                // a short gesture over the idle loop
uint32_t gFidgetT0 = 0, gFidgetMs = 0, gNextFidget = 0;
uint32_t gSleepT0 = 0;
char gToast[48] = "";
uint32_t gToastT0 = 0, gToastMs = 0;
const char* gSay = nullptr;      // a refusal, for as long as its reaction lasts
bool gSave = false;
int gBgPick = -1;                // candidate on the background screen
tm gClockEdit = {};
bool gClockReady = false;
uint32_t gLastMs = 0;
int gShownKey = -1;
bool gDirty = true;

// touch
bool gDown = false;
int gDownX = 0, gDownY = 0;
uint32_t gDownMs = 0;

uint32_t rnd(uint32_t n) { return n ? (uint32_t)rand() % n : 0; }

void toast(const char* s, uint32_t ms, uint32_t dur = 2200) {
  snprintf(gToast, sizeof(gToast), "%s", s);
  gToastT0 = ms;
  gToastMs = dur;
  gDirty = true;
}

void startActivity(const Step* s, int n, int bg, uint32_t ms) {
  gAct = Activity();
  for (int i = 0; i < n && i < 4; ++i) {
    gAct.step[i] = s[i];
    // one-shots play to the end and hold their last frame a little
    const uint32_t pass = spr::passMs(anim(s[i].anim)) + (spr::loops(anim(s[i].anim)) ? 0 : 500);
    if (gAct.step[i].ms < pass) gAct.step[i].ms = pass;
  }
  gAct.n = n < 4 ? n : 4;
  gAct.t0 = ms;
  gAct.bg = bg;
  gAct.on = true;
  gFidget = -1;
  spr::prefetch(anim(gAct.step[0].anim));
  gScreen = HOME;
  gDirty = true;
}

void react(int a, const char* why, uint32_t ms) {
  const Step s = {a, 2600};
  startActivity(&s, 1, sceneBg(pet::state().sleeping ? C_SLEEP : C_HOME), ms);
  gSay = why;
}

void wakeUp(uint32_t ms) {
  pet::wake();
  gSave = true;
  const Step s[] = {{A_PALPEBRE, 0}, {A_SCODINZOLA, 2400}};
  startActivity(s, 2, sceneBg(C_HOME), ms);
}

void goSleep(uint32_t ms) {
  pet::sleep();
  gSleepT0 = ms;
  gAct.on = false;
  gFidget = -1;
  gSave = true;
  gScreen = HOME;
  spr::prefetch(anim(A_DORME));
  gDirty = true;
}

bool nightTime() { return gClockOk && (gNow.tm_hour >= 22 || gNow.tm_hour < 7); }

void doAction(const char* what, uint32_t ms) {
  const char* why = nullptr;
  char buf[40];
  if (pet::state().sleeping && strcmp(what, "nanna") != 0) wakeUp(ms);
  if (!strcmp(what, "pappa")) {
    if (pet::feed(why)) {
      const Step s = {A_MANGIA, 6000};
      startActivity(&s, 1, sceneBg(C_HOME), ms);
      toast("+35 Pappa", ms);
    } else react(A_CURIOSA, why, ms);
  } else if (!strcmp(what, "bagnetto")) {
    if (pet::bath(why)) {
      const Step s = {A_BAGNETTO, 7000};
      startActivity(&s, 1, sceneBg(C_HOME), ms);
      toast("Igiene 100", ms);
    } else react(A_SCODINZOLA, why, ms);
  } else if (!strcmp(what, "gioca")) {
    if (pet::play(why)) {
      const Step s = {A_PALLINA, 7000};
      startActivity(&s, 1, sceneBg(C_PLAY), ms);
      toast("+25 Gioia", ms);
    } else react(A_TRISTE, why, ms);
  } else if (!strcmp(what, "passeggio")) {
    if (pet::walk(why)) {
      const Step s[] = {{A_CAMMINA, 3500}, {A_CORRI, 3000}, {A_SCODINZOLA, 2500}};
      startActivity(s, 3, sceneBg(C_WALK), ms);
      toast("+20 Gioia", ms);
    } else react(A_TRISTE, why, ms);
  } else if (!strcmp(what, "nanna")) {
    if (pet::state().sleeping) return;
    if (pet::state().need[pet::ENERGIA] > 85 && !nightTime()) react(A_CURIOSA, "Non ho sonno!", ms);
    else goSleep(ms);
  } else {
    static const struct {
      const char* id;
      int anim;
      uint32_t ms;
    } kTricks[] = {{"seduta", A_SEDUTA, 4200}, {"zampa", A_ZAMPA, 0}, {"abbaia", A_ABBAIA, 0}, {"salta", A_SALTA, 0}, {"rotola", A_ROTOLA, 0}};
    for (const auto& t : kTricks)
      if (!strcmp(what, t.id)) {
        if (pet::trick(why)) {
          const Step s = {t.anim, t.ms};
          startActivity(&s, 1, sceneBg(C_HOME), ms);
          snprintf(buf, sizeof(buf), "Brava Pepita!");
          toast(buf, ms);
        } else react(A_TRISTE, why, ms);
        break;
      }
  }
  gSave = true;
}

// The idle loop and the gestures over it, from her mood.
void behave(uint32_t ms) {
  pet::State& s = pet::state();
  if (gAct.on) {
    if (ms - gAct.t0 >= gAct.step[gAct.i].ms) {
      if (++gAct.i >= gAct.n) {
        gAct.on = false;
        gSay = nullptr;
        gIdleT0 = ms;
        gNextFidget = ms + 4000 + rnd(5000);
      } else {
        gAct.t0 = ms;
        spr::prefetch(anim(gAct.step[gAct.i].anim));
      }
      gDirty = true;
    }
    return;
  }
  if (s.sleeping) {
    // she wakes up rested, but not in the middle of the night
    if (s.need[pet::ENERGIA] >= 100 && !nightTime()) wakeUp(ms);
    return;
  }
  if (s.need[pet::ENERGIA] < 8) {   // falls asleep on her own
    goSleep(ms);
    return;
  }
  int idle = A_RESPIRA;
  if (s.need[pet::PAPPA] < 25) idle = A_AFFAMATA;
  else if (s.need[pet::GIOIA] < 25) idle = A_TRISTE;
  if (idle != gIdle) {
    gIdle = idle;
    gIdleT0 = ms;
    gFidget = -1;
    spr::prefetch(anim(idle));
    gDirty = true;
  }
  if (gFidget >= 0 && ms - gFidgetT0 >= gFidgetMs) {
    gFidget = -1;
    gNextFidget = ms + 5000 + rnd(6000);
    gDirty = true;
  }
  if (gIdle == A_RESPIRA && gFidget < 0 && (int32_t)(ms - gNextFidget) >= 0) {
    const float joy = s.need[pet::GIOIA];
    const uint32_t r = rnd(100);
    int f = A_PALPEBRE;
    if (r >= 55 && r < 70 && joy > 50) f = A_SCODINZOLA;
    else if (r >= 70 && r < 85) f = A_CURIOSA;
    else if (r >= 85 && joy > 75) f = A_FELICE;
    gFidget = f;
    gFidgetT0 = ms;
    gFidgetMs = spr::loops(anim(f)) ? 3000 : spr::passMs(anim(f)) + 400;
    spr::prefetch(anim(f));
    gDirty = true;
  }
}

// What she is doing now: animation and its time.
void current(uint32_t ms, int& a, uint32_t& t, int& bg) {
  if (gAct.on) {
    a = anim(gAct.step[gAct.i].anim), t = ms - gAct.t0, bg = gAct.bg;
  } else if (pet::state().sleeping) {
    a = anim(A_DORME), t = ms - gSleepT0, bg = sceneBg(C_SLEEP);
  } else if (gFidget >= 0) {
    a = anim(gFidget), t = ms - gFidgetT0, bg = sceneBg(C_HOME);
  } else {
    a = anim(gIdle), t = ms - gIdleT0, bg = sceneBg(C_HOME);
  }
}

// ---- drawing helpers -------------------------------------------------------------
void text(LGFX_Sprite* c, const lgfx::IFont* f, const char* s, int x, int y, uint32_t col,
          textdatum_t d = middle_center) {
  c->setFont(f ? f : (const lgfx::IFont*)&fonts::Font2);
  c->setTextDatum(d);
  c->setTextColor(col);
  c->drawString(s, x, y);
}

int width(LGFX_Sprite* c, const lgfx::IFont* f, const char* s) {
  c->setFont(f ? f : (const lgfx::IFont*)&fonts::Font2);
  return c->textWidth(s);
}

void pill(LGFX_Sprite* c, const lgfx::IFont* f, const char* s, int cx, int cy, int h, uint32_t col, int k = 90) {
  const int w = width(c, f, s) + h;
  spr::shade(c, cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, h / 2, k);
  text(c, f, s, cx, cy, col);
}

void bar(LGFX_Sprite* c, int x, int y, int w, int h, float v, uint32_t col) {
  c->fillRoundRect(x, y, w, h, h / 2, 0x1C1726u);
  const int fw = (int)(w * (v < 0 ? 0 : v > 100 ? 100 : v) / 100.0f);
  if (fw > 0) c->fillRoundRect(x, y, fw < h ? h : fw, h, h / 2, v < 25 ? 0xF0524Fu : col);
}

const char* kDays[7] = {"Dom", "Lun", "Mar", "Mer", "Gio", "Ven", "Sab"};
const char* kMonths[12] = {"gennaio", "febbraio", "marzo",     "aprile",  "maggio",   "giugno",
                           "luglio",  "agosto",   "settembre", "ottobre", "novembre", "dicembre"};

// ---- screens ---------------------------------------------------------------------------
void drawScene(LGFX_Sprite* c, uint32_t ms) {
  int a, bg;
  uint32_t t;
  current(ms, a, t, bg);
  if (!spr::drawBg(c, bg)) c->fillScreen(TFT_BLACK);
  const int ground = spr::bgGround(bg);
  spr::draw(c, a, spr::frameAt(a, t), gCx, ground, kScale, 340, ground - kTopY);
}

void drawNeeds(LGFX_Sprite* c) {
  // four short bars along the bottom of the round panel
  const int w = 60, gap = 10, total = 4 * w + 3 * gap, x0 = gCx - total / 2;
  spr::shade(c, x0 - 14, 392, x0 + total + 14, 440, 20, 80);
  for (int n = 0; n < pet::NEEDS; ++n) {
    const int x = x0 + n * (w + gap);
    text(c, gInfo, pet::needName(n), x + w / 2, 406, kSoft);
    bar(c, x, 421, w, 7, pet::state().need[n], kNeedCol[n]);
  }
}

void drawHome(LGFX_Sprite* c, uint32_t ms) {
  drawScene(c, ms);
  char buf[48];
  if (gClockOk) {
    snprintf(buf, sizeof(buf), "%02d:%02d", gNow.tm_hour, gNow.tm_min);
    pill(c, gTitle, buf, gCx, 56, 44, kWhite);
    snprintf(buf, sizeof(buf), "%s %d %s", kDays[gNow.tm_wday % 7], gNow.tm_mday, kMonths[gNow.tm_mon % 12]);
    pill(c, gInfo, buf, gCx, 93, 26, kSoft);
  } else {
    pill(c, gTitle, "Pepita", gCx, 56, 44, kWhite);
  }
  const char* say = nullptr;
  uint32_t col = kSoft;
  if (gToastMs && ms - gToastT0 < gToastMs) say = gToast, col = kGold;
  else if (gSay) say = gSay, col = kWhite;
  else if (pet::state().sleeping && !gAct.on) say = "Zzz...";
  else if (!gAct.on) say = pet::bubble(), col = kWhite;
  if (say) pill(c, gText, say, gCx, 136, 34, col, 70);
  drawNeeds(c);
}

struct Button {
  const char* label;
  const char* action;
  int anim, frame;
};
const Button kMenu[] = {{"Pappa", "pappa", A_MANGIA, 3},          {"Bagnetto", "bagnetto", A_BAGNETTO, 2},
                        {"Gioca", "gioca", A_PALLINA, 7},          {"Passeggio", "passeggio", A_CAMMINA, 2},
                        {"Nanna", "nanna", A_DORME, 6},            {"Trucchi", "#tricks", A_SEDUTA, 6},
                        {"Sfondo", "#bg", A_CURIOSA, 2},           {"Stato", "#status", A_FELICE, 4}};
const Button kTricksB[] = {{"Seduta", "seduta", A_SEDUTA, 6}, {"Zampa", "zampa", A_ZAMPA, 4},
                           {"Abbaia", "abbaia", A_ABBAIA, 3}, {"Salta", "salta", A_SALTA, 4},
                           {"Rotola", "rotola", A_ROTOLA, 4}};
constexpr int kTrickN = sizeof(kTricksB) / sizeof(kTricksB[0]);
constexpr int kBtnR = 44;

void ringPos(int i, int n, int radius, int& x, int& y) {
  const float a = -1.5708f + i * 6.2832f / n;
  x = gCx + (int)lroundf(cosf(a) * radius);
  y = gCy + (int)lroundf(sinf(a) * radius);
}

void drawRing(LGFX_Sprite* c, const Button* b, int n, int radius, const char* title) {
  spr::shade(c, 0, 0, gW, gH, 0, 70);
  for (int i = 0; i < n; ++i) {
    int x, y;
    ringPos(i, n, radius, x, y);
    c->fillCircle(x, y, kBtnR, kPlum);
    c->drawCircle(x, y, kBtnR, kRing);
    spr::draw(c, anim(b[i].anim), b[i].frame, x, y + 30, 1.0f, 70, 62);
    text(c, gInfo, b[i].label, x, y + kBtnR + 12, kWhite);
  }
  text(c, gText, title, gCx, gCy - 8, kWhite);
  text(c, gInfo, "tocca fuori per tornare", gCx, gCy + 18, kDim);
}

int ringHit(int n, int radius, int x, int y) {
  for (int i = 0; i < n; ++i) {
    int bx, by;
    ringPos(i, n, radius, bx, by);
    const int dx = x - bx, dy = y - by;
    if (dx * dx + dy * dy <= (kBtnR + 14) * (kBtnR + 14)) return i;
  }
  return -1;
}

void drawStatus(LGFX_Sprite* c, uint32_t ms) {
  drawScene(c, ms);
  spr::shade(c, 0, 0, gW, gH, 0, 60);
  const pet::State& s = pet::state();
  char buf[64];
  text(c, gTitle, "Pepita", gCx, 70, kWhite);
  time_t now = gClockOk ? mktime(&gNow) : 0;
  if (gClockOk && s.born > 0) {
    const int d = pet::ageDays(now);
    if (d == 0) snprintf(buf, sizeof(buf), "Con te da oggi");
    else snprintf(buf, sizeof(buf), "Con te da %d %s", d, d == 1 ? "giorno" : "giorni");
  } else {
    snprintf(buf, sizeof(buf), "Imposta l'ora per contare i giorni");
  }
  text(c, gInfo, buf, gCx, 106, kPink);
  for (int n = 0; n < pet::NEEDS; ++n) {
    const int y = 160 + n * 46;
    text(c, gText, pet::needName(n), 98, y, kSoft, middle_left);
    snprintf(buf, sizeof(buf), "%d", (int)lroundf(s.need[n]));
    text(c, gText, buf, 368, y, kWhite, middle_right);
    bar(c, 98, y + 16, 270, 9, s.need[n], kNeedCol[n]);
  }
  snprintf(buf, sizeof(buf), "Pappe %lu  \xC2\xB7  Bagnetti %lu  \xC2\xB7  Giochi %lu", (unsigned long)s.meals,
           (unsigned long)s.baths, (unsigned long)s.games);
  text(c, gInfo, buf, gCx, 352, kDim);
  snprintf(buf, sizeof(buf), "Passeggiate %lu  \xC2\xB7  Trucchi %lu  \xC2\xB7  Coccole %lu", (unsigned long)s.walks,
           (unsigned long)s.tricks, (unsigned long)s.cuddles);
  text(c, gInfo, buf, gCx, 376, kDim);
  c->fillRoundRect(gCx - 80, 398, 160, 36, 18, kPlum);
  c->drawRoundRect(gCx - 80, 398, 160, 36, 18, kRing);
  text(c, gInfo, "Ora e data", gCx, 416, kWhite);
}

void arrow(LGFX_Sprite* c, int x, int y, bool up, uint32_t col) {
  if (up) c->fillTriangle(x - 12, y + 7, x + 12, y + 7, x, y - 8, col);
  else c->fillTriangle(x - 12, y - 7, x + 12, y - 7, x, y + 8, col);
}

void drawBgPick(LGFX_Sprite* c, uint32_t ms) {
  const int shown = gBgPick >= 0 ? gBgPick : sceneBg(C_HOME);
  if (!spr::drawBg(c, shown)) c->fillScreen(TFT_BLACK);
  const int ground = spr::bgGround(shown);
  const int a = anim(A_RESPIRA);
  spr::draw(c, a, spr::frameAt(a, ms - gIdleT0), gCx, ground, kScale, 340, ground - kTopY);
  pill(c, gTitle, "Sfondo", gCx, 60, 44, kWhite);
  char buf[48];
  if (gBgPick < 0) snprintf(buf, sizeof(buf), "Automatico");
  else snprintf(buf, sizeof(buf), "%s", spr::bgName(gBgPick));
  pill(c, gText, buf, gCx, 108, 34, kGold);
  if (gBgPick < 0) pill(c, gInfo, "cambia con l'ora, le stagioni e le attivit\xC3\xA0", gCx, 146, 26, kSoft);
  for (int side = -1; side <= 1; side += 2) {
    const int x = gCx + side * 196;
    spr::shadeDisc(c, x, gCy, 24, 80);
    if (side < 0) c->fillTriangle(x + 6, gCy - 12, x + 6, gCy + 12, x - 8, gCy, kWhite);
    else c->fillTriangle(x - 6, gCy - 12, x - 6, gCy + 12, x + 8, gCy, kWhite);
  }
  pill(c, gInfo, "tocca al centro per scegliere", gCx, 414, 28, kSoft);
}

// clock editor: hour, minute / day, month, year
struct Field {
  int x, y;
};
const Field kField[5] = {{175, 190}, {291, 190}, {150, 318}, {233, 318}, {330, 318}};

void drawClock(LGFX_Sprite* c, uint32_t ms) {
  (void)ms;
  c->fillScreen(TFT_BLACK);
  text(c, gTitle, "Ora e data", gCx, 70, kWhite);
  char buf[16];
  const int v[5] = {gClockEdit.tm_hour, gClockEdit.tm_min, gClockEdit.tm_mday, gClockEdit.tm_mon + 1,
                    gClockEdit.tm_year + 1900};
  for (int i = 0; i < 5; ++i) {
    snprintf(buf, sizeof(buf), i == 4 ? "%04d" : "%02d", v[i]);
    text(c, i < 2 ? gTitle : gText, buf, kField[i].x, kField[i].y, kWhite);
    arrow(c, kField[i].x, kField[i].y - (i < 2 ? 46 : 36), true, kPink);
    arrow(c, kField[i].x, kField[i].y + (i < 2 ? 46 : 36), false, kPink);
  }
  text(c, gTitle, ":", gCx, 188, kWhite);
  text(c, gText, "/", 192, 318, kDim);
  text(c, gText, "/", 275, 318, kDim);
  c->fillRoundRect(gCx - 70, 394, 140, 40, 20, kPink);
  text(c, gText, "Salva", gCx, 414, kWhite);
}

void normalizeEdit() {
  tm t = gClockEdit;
  if (t.tm_mon < 0) t.tm_mon = 11;
  if (t.tm_mon > 11) t.tm_mon = 0;
  if (t.tm_year < 124) t.tm_year = 124;
  if (t.tm_year > 199) t.tm_year = 199;
  static const int mdays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const int y = t.tm_year + 1900;
  const int md = mdays[t.tm_mon] + (t.tm_mon == 1 && (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)));
  if (t.tm_mday < 1) t.tm_mday = md;
  if (t.tm_mday > md) t.tm_mday = 1;
  if (t.tm_hour < 0) t.tm_hour = 23;
  if (t.tm_hour > 23) t.tm_hour = 0;
  if (t.tm_min < 0) t.tm_min = 59;
  if (t.tm_min > 59) t.tm_min = 0;
  gClockEdit = t;
}

// ---- input ------------------------------------------------------------------------------
void tap(int x, int y, uint32_t ms) {
  switch (gScreen) {
    case HOME: {
      const bool onDog = abs(x - gCx) < 140 && y > 150 && y < 395;
      if (!onDog) return;
      if (pet::state().sleeping) {
        wakeUp(ms);
      } else if (!gAct.on) {
        pet::cuddle(ms);
        const Step s = {pet::state().need[pet::GIOIA] > 50 ? A_FELICE : A_SCODINZOLA, 2600};
        startActivity(&s, 1, sceneBg(C_HOME), ms);
        toast("Coccole!", ms, 1600);
        gSave = true;
      }
      return;
    }
    case MENU: {
      const int i = ringHit(8, 158, x, y);
      if (i < 0) return show(HOME, ms);
      const char* a = kMenu[i].action;
      if (!strcmp(a, "#tricks")) show(TRICKS, ms);
      else if (!strcmp(a, "#bg")) show(BGPICK, ms);
      else if (!strcmp(a, "#status")) show(STATUS, ms);
      else doAction(a, ms);
      return;
    }
    case TRICKS: {
      const int i = ringHit(kTrickN, 140, x, y);
      if (i < 0) return show(MENU, ms);
      doAction(kTricksB[i].action, ms);
      return;
    }
    case STATUS:
      if (abs(x - gCx) < 90 && y > 390 && y < 442) openClock(ms);
      else show(HOME, ms);
      return;
    case BGPICK:
      if (x < gCx - 120) gBgPick = gBgPick <= -1 ? spr::bgCount() - 1 : gBgPick - 1;
      else if (x > gCx + 120) gBgPick = gBgPick >= spr::bgCount() - 1 ? -1 : gBgPick + 1;
      else {
        pet::state().bgFixed = (int8_t)gBgPick;
        gSave = true;
        show(HOME, ms);
        toast(gBgPick < 0 ? "Sfondo automatico" : spr::bgName(gBgPick), ms, 1600);
      }
      gDirty = true;
      return;
    case CLOCK:
      if (abs(x - gCx) < 80 && y > 388 && y < 440) {
        normalizeEdit();
        gClockReady = true;
        show(HOME, ms);
        toast("Ora salvata", ms, 1600);
        return;
      }
      for (int i = 0; i < 5; ++i) {
        const int d = i < 2 ? 46 : 36;
        if (abs(x - kField[i].x) > 34) continue;
        int step = 0;
        if (abs(y - (kField[i].y - d)) < 26) step = 1;
        else if (abs(y - (kField[i].y + d)) < 26) step = -1;
        if (!step) continue;
        int* f[5] = {&gClockEdit.tm_hour, &gClockEdit.tm_min, &gClockEdit.tm_mday, &gClockEdit.tm_mon,
                     &gClockEdit.tm_year};
        *f[i] += step;
        normalizeEdit();
        gDirty = true;
        return;
      }
      return;
  }
}

void swipe(int dx, int dy, uint32_t ms) {
  const bool vertical = abs(dy) > abs(dx);
  switch (gScreen) {
    case HOME:
      if (vertical && dy < 0) show(MENU, ms);
      else if (!vertical && dx < 0) show(STATUS, ms);
      return;
    case BGPICK:
      if (!vertical) tap(dx < 0 ? gW - 10 : 10, gCy, ms);
      else show(HOME, ms);
      return;
    case CLOCK: return;
    default: show(gScreen == TRICKS ? MENU : HOME, ms);
  }
}

}  // namespace

void begin(const lgfx::IFont* title, const lgfx::IFont* info, const lgfx::IFont* txt) {
  gTitle = title, gInfo = info, gText = txt;
  for (int k = 0; k < A_COUNT; ++k) gA[k] = spr::find(kAnimId[k]);
  spr::prefetch(anim(A_RESPIRA));
  gNextFidget = 6000;   // the first gesture after a few breaths
  gDirty = true;
}

void setClock(bool valid, const tm& local) {
  if (valid != gClockOk || (valid && local.tm_min != gNow.tm_min)) gDirty = true;
  gClockOk = valid;
  if (valid) gNow = local;
}

void touchDown(int x, int y, uint32_t ms) {
  gDown = true;
  gDownX = x, gDownY = y, gDownMs = ms;
}

void touchUp(int x, int y, uint32_t ms) {
  if (!gDown) return;
  gDown = false;
  const int dx = x - gDownX, dy = y - gDownY;
  if (abs(dx) < 22 && abs(dy) < 22) tap(gDownX, gDownY, ms);
  else if (abs(dx) > 60 || abs(dy) > 60) swipe(dx, dy, ms);
}

void back(uint32_t ms) {
  if (gScreen == TRICKS) show(MENU, ms);
  else if (gScreen == HOME) show(STATUS, ms);
  else show(HOME, ms);
}

void menu(uint32_t ms) {
  if (gScreen == BGPICK) tap(gW - 10, gCy, ms);
  else show(gScreen == MENU ? HOME : MENU, ms);
}

void show(Screen s, uint32_t ms) {
  if (s == BGPICK) gBgPick = pet::state().bgFixed, gIdleT0 = ms;
  if (s == CLOCK && !gClockReady) {
    gClockEdit = gNow;
    if (!gClockOk) {
      gClockEdit = tm();
      gClockEdit.tm_year = 126, gClockEdit.tm_mon = 0, gClockEdit.tm_mday = 1, gClockEdit.tm_hour = 12;
    }
  }
  gScreen = s;
  gDirty = true;
}

void openClock(uint32_t ms) { show(CLOCK, ms); }

void act(const char* a, uint32_t ms) { doAction(a, ms); }

bool update(uint32_t ms) {
  gLastMs = ms;
  behave(ms);
  if (gToastMs && ms - gToastT0 >= gToastMs) gToastMs = 0, gDirty = true;
  int a, bg;
  uint32_t t;
  current(ms, a, t, bg);
  int key = a * 1000 + spr::frameAt(a, t);
  if (gScreen == BGPICK) key = 99000 + spr::frameAt(anim(A_RESPIRA), ms - gIdleT0);
  if (gScreen == CLOCK) key = -2;
  const bool changed = gDirty || key != gShownKey;
  gShownKey = key;
  return changed;
}

void render(LGFX_Sprite* c, uint32_t ms) {
  gW = c->width(), gH = c->height(), gCx = gW / 2, gCy = gH / 2;
  switch (gScreen) {
    case HOME: drawHome(c, ms); break;
    case MENU:
      drawScene(c, ms);
      drawRing(c, kMenu, 8, 158, "Cosa facciamo?");
      break;
    case TRICKS:
      drawScene(c, ms);
      drawRing(c, kTricksB, kTrickN, 140, "Trucchi");
      break;
    case STATUS: drawStatus(c, ms); break;
    case BGPICK: drawBgPick(c, ms); break;
    case CLOCK: drawClock(c, ms); break;
  }
  gDirty = false;
}

bool takeSaveRequest() {
  const bool s = gSave;
  gSave = false;
  return s;
}

bool takeClock(tm& local) {
  if (!gClockReady) return false;
  gClockReady = false;
  local = gClockEdit;
  local.tm_sec = 0;
  local.tm_isdst = -1;
  return true;
}

const char* describe() {
  static char buf[96];
  static const char* names[] = {"home", "menu", "trucchi", "stato", "sfondo", "ora"};
  int a, bg;
  uint32_t t;
  current(gLastMs, a, t, bg);
  snprintf(buf, sizeof(buf), "%s, anim %d, scene %s%s", names[gScreen], a, spr::bgName(bg),
           pet::state().sleeping ? ", sleeping" : "");
  return buf;
}

}  // namespace ui
