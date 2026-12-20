// -----------------------------------------------------------------------------
//  ui_screens.cpp - v3 screens: agenda (notes, shopping, to-dos, reminders,
//  calendar), wrist tools, watch face, arcade room, shop, daily challenges,
//  morning briefing, answers to questions, and the living home scenery
//  (sky by time of day, seasons, real weather, home decor).
// -----------------------------------------------------------------------------
#include <algorithm>
#include <math.h>

#include "avatar.h"
#include "games.h"
#include "pet_art.h"
#include "events.h"
#include "progress.h"
#include "relax.h"
#include "settings.h"
#include "ui_renderer.h"
#include "ui_style.h"
#include "ui_text.h"

using namespace uistyle;

namespace {

constexpr int kWalkBtnY = 400;
constexpr int kRelaxChipY = 372;
constexpr int kAgendaY0 = 124;
constexpr int kAgendaRowH = 48;

const char* const kWeekIt[] = {"Domenica", "Lunedì", "Martedì", "Mercoledì", "Giovedì", "Venerdì", "Sabato"};
const char* const kWeekEn[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
const char* const kMonthIt[] = {"gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio",
                                "agosto", "settembre", "ottobre", "novembre", "dicembre"};
const char* const kMonthEn[] = {"January", "February", "March", "April", "May", "June", "July",
                                "August", "September", "October", "November", "December"};

struct Rgb {
  uint8_t r, g, b;
};
Rgb mix(Rgb a, Rgb b, float t) {
  t = constrain(t, 0.0f, 1.0f);
  return {(uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t),
          (uint8_t)(a.b + (b.b - a.b) * t)};
}

bool inCircle(int x, int y, int cx, int cy, int r) {
  return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}

// 0 winter, 1 spring, 2 summer, 3 autumn (northern hemisphere).
int season(uint8_t month, uint8_t day) {
  const int md = month * 100 + day;
  if (md >= 321 && md < 621) return 1;
  if (md >= 621 && md < 923) return 2;
  if (md >= 923 && md < 1221) return 3;
  return 0;
}

pa::Icon skyIcon(weather::Sky s, bool day) {
  switch (s) {
    case weather::Sky::Clear: return day ? pa::Icon::Sun : pa::Icon::Moon;
    case weather::Sky::Rain: return pa::Icon::Drop;
    case weather::Sky::Snow: return pa::Icon::Star;
    case weather::Sky::Storm: return pa::Icon::Bolt;
    default: return pa::Icon::Cloud;
  }
}

uint16_t skyIconColor(weather::Sky s) {
  switch (s) {
    case weather::Sky::Clear: return kYellow;
    case weather::Sky::Rain: return kBlue;
    case weather::Sky::Snow: return kWhite;
    case weather::Sky::Storm: return kYellow;
    default: return rgb(190, 195, 210);
  }
}

// Truncates `src` to fit `maxW` pixels with the current font, adding "...".
void fit(lgfx::LGFXBase* g, const char* src, char* out, size_t n, int maxW) {
  strlcpy(out, src, n);
  if (txt::width(g, out) <= maxW) return;
  size_t len = strlen(out);
  while (len > 3) {
    --len;
    while (len > 0 && ((uint8_t)out[len] & 0xC0) == 0x80) --len;  // UTF-8 boundary
    out[len] = 0;
    char tmp[128];
    snprintf(tmp, sizeof(tmp), "%s...", out);
    if (txt::width(g, tmp) <= maxW) {
      strlcpy(out, tmp, n);
      return;
    }
  }
}

void drawDie(lgfx::LGFXBase* g, int cx, int cy, int sz, int v) {
  g->fillRoundRect(cx - sz / 2, cy - sz / 2, sz, sz, sz / 6, kWhite);
  const int d = sz / 4, r = max(3, sz / 11);
  auto pip = [&](int dx, int dy) { g->fillCircle(cx + dx * d, cy + dy * d, r, rgb(30, 20, 50)); };
  if (v % 2 == 1) pip(0, 0);
  if (v >= 2) { pip(-1, -1); pip(1, 1); }
  if (v >= 4) { pip(1, -1); pip(-1, 1); }
  if (v == 6) { pip(-1, 0); pip(1, 0); }
}

void fmtClock(char* out, size_t n, time_t t) {
  tm lt;
  localtime_r(&t, &lt);
  snprintf(out, n, "%02d:%02d", lt.tm_hour, lt.tm_min);
}

bool isToday(time_t t) {
  const time_t now = time(nullptr);
  tm a, b;
  localtime_r(&t, &a);
  localtime_r(&now, &b);
  return a.tm_yday == b.tm_yday && a.tm_year == b.tm_year;
}

}  // namespace

const uint16_t UiRenderer::kTimerPresetsS[6] = {60, 180, 300, 600, 900, 1800};

const char* UiRenderer::agendaTabName(uint8_t tab, bool it) {
  static const char* const kIt[] = {"Note", "Spesa", "Da fare", "Promemoria", "Calendario"};
  static const char* const kEn[] = {"Notes", "Shopping", "To-do", "Reminders", "Calendar"};
  return tab < kAgendaTabs ? (it ? kIt[tab] : kEn[tab]) : "";
}

assist::List UiRenderer::agendaList(uint8_t tab) const {
  switch (tab) {
    case 0: return assist::List::Notes;
    case 1: return assist::List::Shopping;
    case 2: return assist::List::Todo;
    default: return assist::List::Reminders;
  }
}

// ---- Data cache --------------------------------------------------------------------------------
void UiRenderer::refreshCache(uint32_t now) {
  const bool tabChanged = c_.tab != agendaTabDrawn_;
  if (!tabChanged && c_.atMs && now - c_.atMs < 400) return;
  c_.atMs = now;
  c_.wx = weather::get();
  c_.eventCount = cal::upcoming(c_.events, cal::kMaxEvents, false);
  c_.tab = agendaTabDrawn_;
  if (c_.tab < 4) {
    static assist::Item all[assist::kMaxItems];  // UI task only
    const assist::List l = agendaList(c_.tab);
    c_.listTotal = assist::items(l, all, assist::kMaxItems, true);
    c_.scroll = constrain(c_.scroll, 0, max(0, c_.listTotal - kAgendaRows));
    c_.itemCount = min(kAgendaRows, c_.listTotal - c_.scroll);
    for (int i = 0; i < c_.itemCount; ++i) c_.items[i] = all[c_.scroll + i];
  } else {
    c_.listTotal = c_.eventCount;
    c_.scroll = constrain(c_.scroll, 0, max(0, c_.listTotal - kAgendaRows));
    c_.itemCount = min(kAgendaRows, c_.listTotal - c_.scroll);
  }
}

// ---- Hit testing ----------------------------------------------------------------------------------
HitResult UiRenderer::hitTest(const UiModel& m, int x, int y) const {
  HitResult r;
  if (m.overlay != Overlay::None) {
    if (m.overlay == Overlay::Relax) {
      if (y < 105) r.hit = Hit::Back;
      else if (abs(y - kRelaxChipY) < 28 && abs(x - cx_) < 150) {
        r.hit = Hit::Chip;
        r.index = x < cx_ ? 0 : 1;  // timer, volume
      } else if (x < 105 && abs(y - (cy_ - 30)) < 90) r.hit = Hit::Prev;
      else if (x > w_ - 105 && abs(y - (cy_ - 30)) < 90) r.hit = Hit::Next;
      else if (inCircle(x, y, cx_, cy_ - 20, 150)) r.hit = Hit::Center;
      return r;
    }
    if (m.overlay == Overlay::Walk) {   // only the "Done" button
      if (abs(y - kWalkBtnY) < 32 && abs(x - cx_) < 95) r.hit = Hit::Center;
      return r;
    }
    if (m.overlay == Overlay::Arcade || m.overlay == Overlay::Shop) {
      if (y < 105) r.hit = Hit::Back;
      else if (x < 105 && abs(y - (cy_ - 10)) < 90) r.hit = Hit::Prev;
      else if (x > w_ - 105 && abs(y - (cy_ - 10)) < 90) r.hit = Hit::Next;
      else if (inCircle(x, y, cx_, cy_, 175)) r.hit = Hit::Center;
      return r;
    }
    r.hit = Hit::Center;
    return r;
  }
  if (m.page == Page::Agenda) {
    if (abs(y - 92) < 34 && x < cx_ - 70) r.hit = Hit::Prev;
    else if (abs(y - 92) < 34 && x > cx_ + 70) r.hit = Hit::Next;
    else if (y >= kAgendaY0 && y < kAgendaY0 + kAgendaRows * kAgendaRowH && x > 50 && x < w_ - 50) {
      const int i = (y - kAgendaY0) / kAgendaRowH;
      if (i < c_.itemCount) {
        r.hit = Hit::Item;
        r.index = c_.scroll + i;
        if (c_.tab < 4) r.id = c_.items[i].id;
      }
    }
    return r;
  }
  if (m.page == Page::Tools) {
    using tools::Tool;
    if (m.tool == Tool::None) {
      for (int i = 0; i < 4; ++i) {
        const int bx = cx_ + (i % 2 ? 72 : -72), by = cy_ + (i / 2 ? 78 : -50);
        if (inCircle(x, y, bx, by, 66)) {
          r.hit = Hit::Item;
          r.index = i;
        }
      }
      return r;
    }
    if (y < 108) {
      r.hit = Hit::Back;
      return r;
    }
    switch (m.tool) {
      case Tool::Stopwatch:
        if (inCircle(x, y, cx_ - 75, 350, 46)) r.hit = Hit::BtnLeft;
        else if (inCircle(x, y, cx_ + 75, 350, 46)) r.hit = Hit::BtnRight;
        break;
      case Tool::Timers:
        for (int i = 0; i < 6; ++i) {
          const int bx = cx_ + (i % 3 - 1) * 104, by = 150 + (i / 3) * 54;
          if (abs(x - bx) < 50 && abs(y - by) < 25) {
            r.hit = Hit::Chip;
            r.index = i;
          }
        }
        for (int i = 0; i < tools::kTimers; ++i) {
          const int by = 278 + i * 42;
          if (abs(y - by) < 20 && abs(x - cx_) < 150) {
            r.hit = Hit::Item;
            r.index = i;
          }
        }
        break;
      case Tool::Water:
        if (inCircle(x, y, cx_ - 115, 300, 44)) r.hit = Hit::BtnLeft;
        else if (inCircle(x, y, cx_ + 115, 300, 44)) r.hit = Hit::BtnRight;
        else if (inCircle(x, y, cx_, 220, 90)) r.hit = Hit::BtnRight;
        break;
      case Tool::Dice:
        if (abs(y - 388) < 24 && abs(x - cx_) < 90) r.hit = Hit::Toggle;
        else r.hit = Hit::Center;
        break;
      default: break;
    }
  }
  return r;
}

void UiRenderer::drawCarouselArrows(G* g) {
  const int y = cy_ - 10;
  g->fillTriangle(52, y, 80, y - 24, 80, y + 24, kDim);
  g->fillTriangle(w_ - 52, y, w_ - 80, y - 24, w_ - 80, y + 24, kDim);
}

// ---- Agenda page -----------------------------------------------------------------------------------
void UiRenderer::drawAgenda(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  if (agendaTabDrawn_ != m.agendaTab || agendaScrollReq_ != m.agendaScroll) {
    agendaTabDrawn_ = m.agendaTab;
    agendaScrollReq_ = m.agendaScroll;
    c_.scroll = m.agendaScroll;
    c_.tab = 255;  // force refresh
    refreshCache(now);
  }
  static const pa::Icon kTabIcon[] = {pa::Icon::Note, pa::Icon::Bag, pa::Icon::List, pa::Icon::Bell,
                                      pa::Icon::Calendar};
  static const uint16_t kTabColor[] = {kYellow, kOrange, kGreen, kPink, kBlue};
  const uint8_t tab = m.agendaTab;
  char title[40];
  if (tab < 4) snprintf(title, sizeof(title), "%s (%d)", agendaTabName(tab, it), assist::count(agendaList(tab)));
  else snprintf(title, sizeof(title), "%s", agendaTabName(tab, it));
  g->setFont(kFontMed);
  const int tw = txt::width(g, title);
  pa::drawIcon(g, kTabIcon[tab], cx_ - tw / 2 - 18, 86, 22, kTabColor[tab]);
  txt::draw(g, title, cx_ - tw / 2 + 2, 96, kWhite);
  const int ax = std::max(128, tw / 2 + 64);  // keep arrows clear of icon + title
  g->fillTriangle(cx_ - ax, 90, cx_ - ax + 16, 80, cx_ - ax + 16, 100, kDim);
  g->fillTriangle(cx_ + ax, 90, cx_ + ax - 16, 80, cx_ + ax - 16, 100, kDim);
  for (int i = 0; i < kAgendaTabs; ++i) g->fillCircle(cx_ - 24 + i * 12, 112, 2, i == tab ? kWhite : kFaint);

  if (c_.itemCount == 0) {
    g->setFont(kFontSmall);
    const char* hint;
    switch (tab) {
      case 0: hint = it ? "Nessuna nota. Tieni premuto A e di': \"prendi nota...\"" : "No notes. Hold A and say \"take a note...\""; break;
      case 1: hint = it ? "Lista vuota. Di': \"aggiungi latte e uova alla spesa\"" : "Empty. Say \"add milk and eggs to the shopping list\""; break;
      case 2: hint = it ? "Niente da fare! Di': \"devo chiamare Marco\"" : "Nothing to do! Say \"I need to call Mark\""; break;
      case 3: hint = it ? "Nessun promemoria. Di': \"ricordami alle 18 di...\"" : "No reminders. Say \"remind me at 6 pm to...\""; break;
      default:
        hint = settings::get().icsUrl.length()
                   ? (it ? "Nessun evento oggi e domani" : "No events today or tomorrow")
                   : (it ? "Aggiungi il link iCal del tuo calendario nel pannello web" : "Add your calendar iCal link in the web panel");
    }
    txt::wrap(g, hint, cx_, cy_, 190, 200, 26, 4, kDim, 9999, true, 330);
    return;
  }

  for (int i = 0; i < c_.itemCount; ++i) {
    const int y = kAgendaY0 + i * kAgendaRowH;
    const int mid = y + kAgendaRowH / 2;
    const int half = (int)sqrtf((float)(205 * 205 - (mid - cy_) * (mid - cy_)));
    const int x0 = cx_ - half + 6, x1 = cx_ + half - 6;
    g->fillRoundRect(x0, y + 4, x1 - x0, kAgendaRowH - 8, 14, kCard);
    char line[128], shown[128];
    int tx = x0 + 44;
    if (tab < 4) {
      const assist::Item& itx = c_.items[i];
      const bool done = itx.done;
      if (tab == 0) {
        pa::drawIcon(g, pa::Icon::Note, x0 + 22, mid, 18, kYellow);
      } else {
        g->drawCircle(x0 + 22, mid, 10, done ? kGreen : kDim);
        if (done) {
          g->fillCircle(x0 + 22, mid, 10, kGreen);
          pa::drawIcon(g, pa::Icon::Check, x0 + 22, mid, 14, kBlack);
        }
      }
      if (tab == 3 && itx.at) {
        char hm[8];
        fmtClock(hm, sizeof(hm), itx.at);
        if (isToday(itx.at)) snprintf(line, sizeof(line), "%s %s", hm, itx.text);
        else snprintf(line, sizeof(line), "%s %s %s", it ? "dom." : "tmr", hm, itx.text);
      } else {
        strlcpy(line, itx.text, sizeof(line));
      }
      // Shopping lists may keep several lines: show them on one.
      for (char* p = line; *p; ++p) if (*p == '\n') *p = ',';
      g->setFont(kFontSmallBold);
      fit(g, line, shown, sizeof(shown), x1 - tx - 12);
      txt::draw(g, shown, tx, mid + 6, done ? kDim : kWhite);
      if (done) g->drawFastHLine(tx, mid + 1, txt::width(g, shown), kDim);
    } else {
      const cal::Event& e = c_.events[c_.scroll + i];
      char when[16];
      if (e.allDay) strlcpy(when, it ? "tutto il g." : "all day", sizeof(when));
      else fmtClock(when, sizeof(when), e.start);
      const bool today = isToday(e.start);
      g->setFont(kFontSmallBold);
      txt::draw(g, today ? (it ? "oggi" : "today") : (it ? "dom." : "tmrw"), x0 + 12, mid - 4, today ? kGreen : kDim);
      g->setFont(kFontSmall);
      txt::draw(g, when, x0 + 12, mid + 14, kWhite);
      tx = x0 + 96;
      g->setFont(kFontSmallBold);
      fit(g, e.title, shown, sizeof(shown), x1 - tx - 12);
      txt::draw(g, shown, tx, mid + 6, kWhite);
    }
  }
  g->setFont(kFontSmall);
  if (c_.listTotal > kAgendaRows) {
    char more[24];
    snprintf(more, sizeof(more), "%d-%d / %d", c_.scroll + 1, c_.scroll + c_.itemCount, c_.listTotal);
    txt::drawCentered(g, more, cx_, 384, kDim);
  }
  if (tab > 0 && tab < 4) txt::drawCentered(g, it ? "tocca: fatto  -  tieni: elimina" : "tap: done  -  hold: delete", cx_, 408, kDim);
  else if (tab == 0) txt::drawCentered(g, it ? "tocca: leggi  -  tieni: elimina" : "tap: read  -  hold: delete", cx_, 408, kDim);
}

// ---- Tools page ----------------------------------------------------------------------------------
void UiRenderer::drawTools(G* g, const UiModel& m, uint32_t now) {
  using tools::Tool;
  const bool it = m.italian;
  if (m.tool == Tool::None) {
    g->setFont(kFontMed);
    txt::drawCentered(g, it ? "Strumenti" : "Tools", cx_, 100, kWhite);
    struct B {
      pa::Icon icon;
      uint16_t c;
      const char* it;
      const char* en;
    } b[4] = {{pa::Icon::Timer, kYellow, "Cronometro", "Stopwatch"},
              {pa::Icon::Bell, kOrange, "Timer cucina", "Timers"},
              {pa::Icon::Drop, kBlue, "Acqua", "Water"},
              {pa::Icon::Dice, kWhite, "Dadi", "Dice"}};
    for (int i = 0; i < 4; ++i) {
      const int bx = cx_ + (i % 2 ? 72 : -72), by = cy_ + (i / 2 ? 78 : -50);
      g->fillCircle(bx, by, 60, kCard);
      pa::drawIcon(g, b[i].icon, bx, by - 10, 46, b[i].c);
      g->setFont(kFontSmall);
      txt::drawCentered(g, it ? b[i].it : b[i].en, bx, by + 38, kWhite);
    }
    // Small live badges
    if (tools::swRunning()) g->fillCircle(cx_ - 72 + 44, cy_ - 50 - 44, 7, kGreen);
    int active = 0;
    for (int i = 0; i < tools::kTimers; ++i) active += tools::timer(i).active;
    if (active) g->fillCircle(cx_ + 72 + 44, cy_ - 50 - 44, 7, kOrange);
    return;
  }

  auto title = [&](const char* t) {
    g->setFont(kFontMed);
    const int ax = std::max(100, txt::width(g, t) / 2 + 26);
    g->fillTriangle(cx_ - ax, 92, cx_ - ax + 14, 82, cx_ - ax + 14, 102, kDim);
    txt::drawCentered(g, t, cx_, 100, kWhite);
  };
  auto roundBtn = [&](int x, int y, uint16_t c, const char* label) {
    g->fillCircle(x, y, 42, c);
    g->setFont(kFontSmallBold);
    txt::drawCentered(g, label, x, y + 6, kWhite);
  };

  switch (m.tool) {
    case Tool::Stopwatch: {
      title(it ? "Cronometro" : "Stopwatch");
      const uint32_t ms = tools::swMs(now);
      char t[16];
      snprintf(t, sizeof(t), "%02lu:%02lu.%lu", (unsigned long)(ms / 60000), (unsigned long)(ms / 1000 % 60),
               (unsigned long)(ms / 100 % 10));
      g->setFont(kFontHuge);
      txt::drawCentered(g, t, cx_, 190, tools::swRunning() ? kWhite : kDim);
      uint32_t laps[5];
      const int n = tools::swLaps(laps, 3);
      g->setFont(kFontSmall);
      for (int i = 0; i < n; ++i) {
        snprintf(t, sizeof(t), "%s %d  %02lu:%02lu.%lu", it ? "giro" : "lap", n - i, (unsigned long)(laps[i] / 60000),
                 (unsigned long)(laps[i] / 1000 % 60), (unsigned long)(laps[i] / 100 % 10));
        txt::drawCentered(g, t, cx_, 232 + i * 24, i == 0 ? kYellow : kDim);
      }
      const bool run = tools::swRunning();
      roundBtn(cx_ - 75, 350, kCard, run ? (it ? "Giro" : "Lap") : (it ? "Azzera" : "Reset"));
      roundBtn(cx_ + 75, 350, run ? kRed : kGreen, run ? "Stop" : "Start");
      break;
    }
    case Tool::Timers: {
      title(it ? "Timer cucina" : "Kitchen timers");
      for (int i = 0; i < 6; ++i) {
        const int bx = cx_ + (i % 3 - 1) * 104, by = 150 + (i / 3) * 54;
        g->fillRoundRect(bx - 46, by - 22, 92, 44, 22, kCard);
        g->drawRoundRect(bx - 46, by - 22, 92, 44, 22, kOrange);
        char l[10];
        snprintf(l, sizeof(l), "%u min", kTimerPresetsS[i] / 60);
        g->setFont(kFontSmallBold);
        txt::drawCentered(g, l, bx, by + 6, kWhite);
      }
      int shown = 0;
      for (int i = 0; i < tools::kTimers; ++i) {
        const tools::Timer t = tools::timer(i);
        const int by = 278 + i * 42;
        if (!t.active) continue;
        ++shown;
        const int32_t left = (int32_t)(t.endMs - now);
        const uint32_t s = left > 0 ? (left + 999) / 1000 : 0;
        char l[32];
        snprintf(l, sizeof(l), "%02lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
        g->fillRoundRect(cx_ - 140, by - 18, 280, 36, 18, kPurpleDark);
        const float frac = t.totalS ? (float)s / t.totalS : 0;
        g->fillRoundRect(cx_ - 140, by - 18, max(36, (int)(280 * frac)), 36, 18, rgb(120, 70, 20));
        g->setFont(kFontMed);
        txt::drawCentered(g, l, cx_ - 10, by + 8, kWhite);
        pa::drawIcon(g, pa::Icon::Cross, cx_ + 116, by, 14, kDim);
      }
      g->setFont(kFontSmall);
      if (!shown) txt::drawCentered(g, it ? "Tocca una durata per avviare" : "Tap a duration to start", cx_, 300, kDim);
      break;
    }
    case Tool::Water: {
      title(it ? "Acqua di oggi" : "Water today");
      const uint8_t w = tools::water();
      pa::drawIcon(g, pa::Icon::Drop, cx_, 196, 120, w >= tools::kWaterGoal ? kGreen : kBlue);
      char l[16];
      snprintf(l, sizeof(l), "%u/%u", w, tools::kWaterGoal);
      g->setFont(kFontBig);
      txt::drawCentered(g, l, cx_, 246, kWhite);
      for (int i = 0; i < tools::kWaterGoal; ++i) {  // glasses
        const int gx = cx_ - 3 * 36 - 18 + i * 36 + 18, gy = 362;
        const uint16_t c = i < w ? kBlue : kFaint;
        g->fillTriangle(gx - 11, gy - 16, gx + 11, gy - 16, gx, gy + 14, kBlack);
        g->fillRect(gx - 10, gy - 16, 20, 28, c);
        g->drawRect(gx - 11, gy - 17, 22, 30, kDim);
      }
      roundBtn(cx_ - 115, 300, kCard, "-1");
      roundBtn(cx_ + 115, 300, kBlue, "+1");
      g->setFont(kFontSmall);
      txt::drawCentered(g, w >= tools::kWaterGoal ? (it ? "Obiettivo raggiunto!" : "Goal reached!")
                                                  : (it ? "un bicchiere = +1" : "one glass = +1"),
                        cx_, 406, w >= tools::kWaterGoal ? kGreen : kDim);
      break;
    }
    case Tool::Dice: {
      const bool coin = tools::coinMode();
      title(coin ? (it ? "Testa o croce" : "Heads or tails") : (it ? "Dadi" : "Dice"));
      const uint32_t since = now - tools::rolledMs();
      const bool rolling = tools::rolledMs() && since < 650;
      if (coin) {
        const int face = rolling ? (int)(since / 80) % 2 + 1 : tools::die(0);
        const float squash = rolling ? fabsf(cosf(since / 60.0f)) : 1.0f;
        g->fillEllipse(cx_, 225, 90, max(6, (int)(90 * squash)), kYellow);
        g->fillEllipse(cx_, 225, 76, max(4, (int)(76 * squash)), rgb(255, 225, 90));
        if (!rolling || squash > 0.6f) {
          g->setFont(kFontHuge);
          txt::drawCentered(g, face == 1 ? (it ? "T" : "H") : (it ? "C" : "T"), cx_, 242, rgb(160, 110, 0));
        }
        if (tools::rolledMs() && !rolling) {
          g->setFont(kFontMed);
          txt::drawCentered(g, face == 1 ? (it ? "Testa!" : "Heads!") : (it ? "Croce!" : "Tails!"), cx_, 350, kWhite);
        }
      } else {
        for (int i = 0; i < 2; ++i) {
          const int v = rolling ? (int)((since / 70 + i * 3) % 6) + 1 : tools::die(i);
          const int jx = rolling ? (int)(sinf(since / 40.0f + i) * 6) : 0;
          drawDie(g, cx_ + (i ? 70 : -70) + jx, 225, 104, v);
        }
        if (tools::rolledMs() && !rolling) {
          char l[16];
          snprintf(l, sizeof(l), it ? "Totale %d" : "Total %d", tools::die(0) + tools::die(1));
          g->setFont(kFontMed);
          txt::drawCentered(g, l, cx_, 330, kWhite);
        }
      }
      if (!tools::rolledMs()) {
        g->setFont(kFontSmall);
        txt::drawCentered(g, it ? "Tocca per lanciare" : "Tap to roll", cx_, 330, kDim);
      }
      g->fillRoundRect(cx_ - 85, 368, 170, 40, 20, kCard);
      g->setFont(kFontSmallBold);
      txt::drawCentered(g, coin ? (it ? "Passa ai dadi" : "Use dice") : (it ? "Passa alla moneta" : "Use a coin"),
                        cx_, 394, kWhite);
      break;
    }
    default: break;
  }
}

// ---- Watch face (screen dimmed) ----------------------------------------------------------------
void UiRenderer::drawWatchFace(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  if (m.timeValid) {
    char date[40];
    snprintf(date, sizeof(date), "%s %u %s", (it ? kWeekIt : kWeekEn)[m.wday % 7], m.day,
             (it ? kMonthIt : kMonthEn)[(m.month + 11) % 12]);
    if (m.eventKind && m.eventPeak) {  // "Ven 25 Dic - Natale"
      strlcat(date, " - ", sizeof(date));
      strlcat(date, events::name((events::Kind)m.eventKind, it), sizeof(date));
    }
    g->setFont(kFontSmallBold);
    txt::drawCentered(g, date, cx_, 104, m.eventKind && m.eventPeak ? kPink : kDim);
  }
  char hm[6];
  if (m.timeValid) snprintf(hm, sizeof(hm), "%02u:%02u", m.hour, m.minute);
  else strcpy(hm, "--:--");
  g->setFont(kFontHuge);
  g->setTextSize(2.0f);
  txt::drawCentered(g, hm, cx_, 196, kWhite);
  g->setTextSize(1);

  int y = 236;
  if (c_.wx.valid) {
    char w[48];
    snprintf(w, sizeof(w), "%d°  %s", (int)lroundf(c_.wx.temp), weather::skyName(c_.wx.sky, it));
    g->setFont(kFontSmallBold);
    const int tw = txt::width(g, w);
    pa::drawIcon(g, skyIcon(c_.wx.sky, c_.wx.isDay), cx_ - tw / 2 - 16, y - 6, 20, skyIconColor(c_.wx.sky));
    txt::draw(g, w, cx_ - tw / 2 + 2, y, kWhite);
    y += 28;
  }
  // Next timed event today
  for (int i = 0; i < c_.eventCount; ++i) {
    const cal::Event& e = c_.events[i];
    if (e.allDay || e.start < time(nullptr) || !isToday(e.start)) continue;
    char hmE[8], line[72], shown[72];
    fmtClock(hmE, sizeof(hmE), e.start);
    snprintf(line, sizeof(line), "%s %s", hmE, e.title);
    g->setFont(kFontSmall);
    fit(g, line, shown, sizeof(shown), 300);
    pa::drawIcon(g, pa::Icon::Calendar, cx_ - txt::width(g, shown) / 2 - 16, y - 6, 16, kGreen);
    txt::drawCentered(g, shown, cx_ + 4, y, kDim);
    y += 26;
    break;
  }
  if (m.imu && m.stepsToday && y < 300) {   // today's steps
    char st[24];
    snprintf(st, sizeof(st), it ? "%u passi" : "%u steps", (unsigned)m.stepsToday);
    g->setFont(kFontSmall);
    pa::drawIcon(g, pa::Icon::Paw, cx_ - txt::width(g, st) / 2 - 14, y - 6, 16,
                 m.stepsToday >= m.stepGoal ? kYellow : kGreen);
    txt::drawCentered(g, st, cx_ + 4, y, kDim);
  }
  // Pepita, small, at the bottom
  if (s.asleep || m.night) {
    pa::drawSleeping(g, cx_ - 54, 340, 3);
    g->setFont(kFontSmall);
    txt::draw(g, "z", cx_ + 50, 336 - (int)((now / 300) % 10), kDim);
  } else {
    pa::drawSitting(g, cx_ - 32, 318, 2, now - a_.blinkStartMs < kBlinkMs ? pa::Eyes::Closed : pa::Eyes::Open,
                    pa::Mouth::Smile, m.accessory, false);
  }
  if (m.battery >= 0) {
    char b[8];
    snprintf(b, sizeof(b), "%d%%", m.battery);
    g->setFont(kFontSmall);
    txt::drawCentered(g, b, cx_, 418, m.battery < 20 ? kRed : (m.charging ? kGreen : kFaint));
  }
  if (s.notice.kind != NoticeKind::None) g->fillCircle(cx_, 60, 6, kOrange);
}

// ---- Overlays ---------------------------------------------------------------------------------------
void UiRenderer::drawOverlay(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  switch (m.overlay) {
    case Overlay::Arcade: drawArcade(g, s, m, now); break;
    case Overlay::Shop: drawShop(g, s, m, now); break;
    case Overlay::Challenges: drawChallenges(g, m, now); break;
    case Overlay::Briefing: drawBriefing(g, s, m, now); break;
    case Overlay::Answer: drawAnswer(g, s, m, now); break;
    case Overlay::NoteView: drawNoteView(g, m); break;
    case Overlay::Relax: drawRelax(g, m, now); break;
    case Overlay::Walk: drawWalk(g, s, m, now); break;
    default: break;
  }
}

// ---- Real walk with Pepita (steps from the motion sensor) -----------------------------------------
void UiRenderer::drawWalk(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  // Today's step goal around the bezel.
  const float goal = min(1.0f, m.stepsToday / (float)max<uint32_t>(1, m.stepGoal));
  g->fillArc(cx_, cy_, 228, 220, 0, 360, kFaint);
  if (goal > 0) g->fillArc(cx_, cy_, 228, 220, -90, -90 + 360 * goal, goal >= 1 ? kYellow : kGreen);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, it ? "Passeggiata" : "Walk", cx_, 74, kGreen);
  // The park: sky band, trees scrolling while you walk.
  const bool moving = m.walkLastStepMs && now - m.walkLastStepMs < 2500;
  const int top = 92, ground = 252;
  for (int y = top; y < ground; y += 8) {
    const int k = (y - top) * 40 / (ground - top);
    g->fillRect(40, y, w_ - 80, 8, rgb(14, 30 + k / 2, 64 + k));
  }
  g->fillRect(40, ground, w_ - 80, 10, rgb(50, 110, 45));
  static uint32_t scrollT = 0, lastNow = 0;
  if (moving) scrollT += min<uint32_t>(100, now - lastNow);
  lastNow = now;
  const int off = (int)((scrollT / 7) % 600);
  for (int i = 0; i < 4; ++i) {
    const int tx = 520 - ((off + i * 150) % 600);
    if (tx > 30 && tx < w_ - 30) pa::drawTree(g, tx, ground, 70 + (i % 2) * 24);
  }
  if (moving) {
    const int sc = 3, w = 36 * sc, h = 24 * sc;
    const int x = cx_ - w / 2 - 20, y = ground - h + 8;
    pa::drawRun(g, x, y, sc, (int)(now / 130));
    const int lx = x + 24 * sc, ly = y + 11 * sc;
    for (int t = 0; t < 3; ++t) g->drawLine(lx + t, ly, cx_ + 120 + t, top + 6, kRed);
  } else {
    pa::Pose pose;
    pose.tail = (int8_t)roundf(sinf(now / 90.0f) * 2);
    pose.eventHat = eventHat_;
    pa::drawSitting(g, cx_ - 64, ground - 120, 4, pa::Eyes::Big, pa::Mouth::Tongue, m.accessory, false, pose);
    for (int t = 0; t < 3; ++t) g->drawLine(cx_ + 10 + t, ground - 62, cx_ + 120 + t, top + 6, kRed);
  }
  // Numbers
  char b[32];
  snprintf(b, sizeof(b), "%u", (unsigned)m.walkSteps);
  g->setFont(kFontHuge);
  txt::drawCentered(g, b, cx_, 314, kWhite);
  g->setFont(kFontSmall);
  txt::drawCentered(g, it ? "passi" : "steps", cx_, 336, kDim);
  const uint32_t el = (now - m.walkStartMs) / 1000;
  const float km = m.walkSteps * 0.72f / 1000.0f;
  snprintf(b, sizeof(b), "%u:%02u   %.2f km", (unsigned)(el / 60), (unsigned)(el % 60), km);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, b, cx_, 362, kWhite);
  if (m.walkSteps == 0 && el < 30) {
    g->setFont(kFontSmall);
    txt::drawCentered(g, it ? "Cammina con me!" : "Walk with me!", cx_, 112, kYellow);
  }
  g->fillRoundRect(cx_ - 80, kWalkBtnY - 22, 160, 44, 22, kGreen);
  g->setFont(kFontMed);
  txt::drawCentered(g, it ? "Fine" : "Done", cx_, kWalkBtnY + 8, kBlack);
  (void)s;
}

void UiRenderer::drawArcade(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  g->setFont(kFontMed);
  txt::drawCentered(g, it ? "Sala giochi" : "Arcade", cx_, 96, kYellow);
  const games::Kind k = (games::Kind)(m.overlaySel + 1);
  const uint8_t need = games::unlockLevel(k);
  const bool locked = levelForXp(s.xp) < need;
  const float bob = sinf(now / 300.0f) * 4;
  g->fillCircle(cx_, cy_ - 40, 78, kCard);
  drawGameIcon(g, (int)k, cx_, cy_ - 40 + (int)bob, 92, locked);
  g->setFont(kFontMed);
  txt::drawCentered(g, games::name(k, it), cx_, cy_ + 72, locked ? kDim : kWhite);
  g->setFont(kFontSmall);
  char l[48];
  if (k >= games::Kind::Maze) {   // motion game badge
    const char* b = m.imu ? (it ? "inclina l'orologio" : "tilt the watch")
                          : (games::needsMotion(k) ? (it ? "serve il giroscopio" : "needs the motion sensor")
                                                   : (it ? "versione touch" : "touch version"));
    txt::drawCentered(g, b, cx_, cy_ + 160, m.imu ? kBlue : kDim);
  }
  if (locked) {
    snprintf(l, sizeof(l), it ? "Si sblocca al Lv.%u" : "Unlocks at Lv.%u", need);
    txt::drawCentered(g, l, cx_, cy_ + 100, kDim);
  } else if (!m.imu && games::needsMotion(k)) {
    txt::drawCentered(g, it ? "Sensore di movimento non trovato" : "No motion sensor found", cx_, cy_ + 100, kDim);
  } else {
    const int best = games::best(k);
    if (best) {
      if (games::lowerIsBetter(k)) snprintf(l, sizeof(l), "Record: %d ms", best);
      else snprintf(l, sizeof(l), "Record: %d", best);
    } else {
      strlcpy(l, it ? "Nessun record ancora" : "No record yet", sizeof(l));
    }
    txt::drawCentered(g, l, cx_, cy_ + 100, kDim);
    g->setFont(kFontSmallBold);
    txt::drawCentered(g, it ? "Tocca per giocare" : "Tap to play", cx_, cy_ + 132, kGreen);
  }
  drawCarouselArrows(g);
  for (int i = 0; i < games::kGameCount; ++i) {
    g->fillCircle(cx_ - (games::kGameCount - 1) * 7 + i * 14, 418, i == m.overlaySel ? 4 : 3,
                  i == m.overlaySel ? kWhite : kFaint);
  }
}

void UiRenderer::drawShop(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const progress::State pg = progress::get();
  g->setFont(kFontMed);
  txt::drawCentered(g, it ? "Negozio" : "Shop", cx_, 92, kOrange);
  char l[48];
  snprintf(l, sizeof(l), "%lu", (unsigned long)pg.coins);
  g->setFont(kFontSmallBold);
  const int cw = txt::width(g, l);
  pa::drawIcon(g, pa::Icon::Coin, cx_ - cw / 2 - 12, 112, 18, kYellow);
  txt::draw(g, l, cx_ - cw / 2 + 4, 118, kYellow);

  const int i = m.overlaySel;
  const progress::Item& item = progress::item(i);
  const bool owned = progress::owned(i);
  const int py = cy_ - 18;
  if (item.wear) {
    pa::drawSitting(g, cx_ - 64, py - 64, 4, pa::Eyes::Happy, pa::Mouth::Smile, item.wear,
                    stageForLevel(levelForXp(s.xp)) == Stage::Champion,
                    pa::Pose{(int8_t)roundf(sinf(now / 200.0f) * 2)});
  } else {
    switch (item.decor) {
      case 1: pa::drawCushion(g, cx_, py + 20, 190, 80, 1); break;
      case 2: pa::drawCushion(g, cx_, py + 20, 190, 80, 2); break;
      case 3: pa::drawRug(g, cx_, py + 20, 220, 90); break;
      case 4: pa::drawBone(g, cx_, py, 110, rgb(245, 235, 215)); break;
      case 5: pa::drawKennel(g, cx_, py + 66, 108); break;
      default: break;
    }
  }
  g->setFont(kFontMed);
  txt::drawCentered(g, it ? item.it : item.en, cx_, cy_ + 82, kWhite);
  g->setFont(kFontSmallBold);
  if (!owned) {
    snprintf(l, sizeof(l), "%u", item.price);
    const int pw = txt::width(g, l);
    pa::drawIcon(g, pa::Icon::Coin, cx_ - pw / 2 - 12, cy_ + 104, 18, kYellow);
    txt::draw(g, l, cx_ - pw / 2 + 4, cy_ + 110, pg.coins >= item.price ? kYellow : kRed);
    txt::drawCentered(g, pg.coins >= item.price ? (it ? "Tocca per comprare" : "Tap to buy")
                                                : (it ? "Servono altre crocchette" : "Not enough kibble"),
                      cx_, cy_ + 140, pg.coins >= item.price ? kGreen : kDim);
  } else if (item.wear) {
    const bool worn = settings::get().accessory == item.wear;
    txt::drawCentered(g, worn ? (it ? "Indossato" : "Wearing it") : (it ? "Tuo!" : "Yours!"), cx_, cy_ + 110,
                      worn ? kGreen : kWhite);
    txt::drawCentered(g, worn ? (it ? "Tocca per togliere" : "Tap to take off") : (it ? "Tocca per indossare" : "Tap to wear"),
                      cx_, cy_ + 140, kDim);
  } else {
    const bool on = progress::decorActive(i);
    txt::drawCentered(g, on ? (it ? "In casa" : "At home") : (it ? "In soffitta" : "In the attic"), cx_, cy_ + 110,
                      on ? kGreen : kWhite);
    txt::drawCentered(g, on ? (it ? "Tocca per togliere" : "Tap to remove") : (it ? "Tocca per mettere" : "Tap to place"),
                      cx_, cy_ + 140, kDim);
  }
  drawCarouselArrows(g);
  for (int k = 0; k < progress::shopCount(); ++k) {
    g->fillCircle(cx_ - (progress::shopCount() - 1) * 7 + k * 14, 418, k == i ? 4 : 3, k == i ? kWhite : kFaint);
  }
}

void UiRenderer::drawChallenges(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const progress::State pg = progress::get();
  g->setFont(kFontMed);
  txt::drawCentered(g, it ? "Sfide di oggi" : "Today's challenges", cx_, 100, kYellow);
  for (int i = 0; i < 3; ++i) {
    const progress::Challenge& c = pg.ch[i];
    const int y = 140 + i * 72;
    g->fillRoundRect(cx_ - 175, y, 350, 62, 18, kCard);
    if (c.done) {
      g->fillCircle(cx_ - 145, y + 31, 16, kGreen);
      pa::drawIcon(g, pa::Icon::Check, cx_ - 145, y + 31, 18, kBlack);
    } else {
      g->drawCircle(cx_ - 145, y + 31, 16, kDim);
    }
    char t[64];
    progress::challengeText(c, it, t, sizeof(t));
    g->setFont(kFontSmallBold);
    char shown[64];
    fit(g, t, shown, sizeof(shown), 280);
    txt::draw(g, shown, cx_ - 118, y + 26, c.done ? kDim : kWhite);
    const uint8_t pct = (uint8_t)min(100, c.progress * 100 / max<int>(1, c.target));
    bar(g, cx_ - 118, y + 38, 230, 10, pct, c.done ? kGreen : kYellow);
    char p[12];
    if (c.type == progress::Metric::Steps) snprintf(p, sizeof(p), "%u", (unsigned)min(c.progress, c.target) * 100);
    else snprintf(p, sizeof(p), "%u/%u", min(c.progress, c.target), c.target);
    g->setFont(kFontSmall);
    txt::draw(g, p, cx_ + 122, y + 48, kDim);
  }
  g->setFont(kFontSmallBold);
  char l[48];
  snprintf(l, sizeof(l), it ? "Serie: %u giorni" : "Streak: %u days", pg.streak);
  txt::drawCentered(g, l, cx_, 372, kOrange);
  g->setFont(kFontSmall);
  txt::drawCentered(g, pg.allDone ? (it ? "Tutte completate! Bravissimo!" : "All done! Amazing!")
                                  : (it ? "Ogni sfida +10, tutte e 3: bonus!" : "+10 each, all 3: bonus!"),
                    cx_, 398, pg.allDone ? kGreen : kDim);
  (void)now;
}

void UiRenderer::drawBriefing(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  pa::drawIcon(g, pa::Icon::Sunrise, cx_, 70, 40, kOrange);
  g->setFont(kFontMed);
  txt::drawCentered(g, it ? "Buongiorno!" : "Good morning!", cx_, 116, kWhite);
  if (m.timeValid) {
    char date[40];
    snprintf(date, sizeof(date), "%s %u %s", (it ? kWeekIt : kWeekEn)[m.wday % 7], m.day,
             (it ? kMonthIt : kMonthEn)[(m.month + 11) % 12]);
    g->setFont(kFontSmall);
    txt::drawCentered(g, date, cx_, 138, kDim);
  }
  int y = 172;
  g->setFont(kFontSmallBold);
  if (c_.wx.valid) {
    char w[64];
    snprintf(w, sizeof(w), "%s %d°/%d°  %s %u%%", weather::skyName(c_.wx.sky, it), (int)lroundf(c_.wx.tmin),
             (int)lroundf(c_.wx.tmax), it ? "pioggia" : "rain", c_.wx.rainProb);
    const int tw = txt::width(g, w);
    pa::drawIcon(g, skyIcon(c_.wx.sky, true), cx_ - tw / 2 - 16, y - 6, 20, skyIconColor(c_.wx.sky));
    txt::draw(g, w, cx_ - tw / 2 + 2, y, kWhite);
    y += 30;
  }
  int shown = 0;
  for (int i = 0; i < c_.eventCount && shown < 3; ++i) {
    const cal::Event& e = c_.events[i];
    if (!isToday(e.start)) continue;
    char hmE[12], line[80], fitd[80];
    if (e.allDay) strlcpy(hmE, it ? "Oggi" : "Today", sizeof(hmE));
    else fmtClock(hmE, sizeof(hmE), e.start);
    snprintf(line, sizeof(line), "%s  %s", hmE, e.title);
    g->setFont(kFontSmall);
    fit(g, line, fitd, sizeof(fitd), 300);
    txt::drawCentered(g, fitd, cx_, y, kGreen);
    y += 24;
    ++shown;
  }
  if (!shown) {
    g->setFont(kFontSmall);
    txt::drawCentered(g, it ? "Nessun impegno in calendario" : "Nothing on the calendar", cx_, y, kDim);
    y += 24;
  }
  char cnt[64];
  snprintf(cnt, sizeof(cnt), it ? "Da fare: %d   Spesa: %d   Promemoria: %d" : "To-do: %d  Shopping: %d  Reminders: %d",
           assist::count(assist::List::Todo), assist::count(assist::List::Shopping),
           assist::count(assist::List::Reminders));
  g->setFont(kFontSmall);
  txt::drawCentered(g, cnt, cx_, y + 4, kYellow);
  if (m.imu && m.stepsYesterday) {
    y += 24;
    snprintf(cnt, sizeof(cnt), it ? "Ieri: %u passi%s" : "Yesterday: %u steps%s", (unsigned)m.stepsYesterday,
             m.stepsYesterday >= m.stepGoal ? (it ? " - obiettivo!" : " - goal!") : "");
    txt::drawCentered(g, cnt, cx_, y + 4, kGreen);
  }
  // Pepita's encouragement
  const int py = max(y + 26, 290);
  pa::drawSitting(g, cx_ - 140, py + 6, 2, pa::Eyes::Happy, pa::Mouth::Tongue, m.accessory, false);
  if (s.thinking) {
    drawThinkingDots(g, cx_ + 20, py + 40, now);
  } else {
    g->setFont(kFontSmallBold);
    txt::wrap(g, s.last_reply, cx_ + 30, cy_, 220, py + 22, 21, 4, kWhite, 9999, true, 230);
  }
}

void UiRenderer::drawAnswer(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  pa::drawIcon(g, pa::Icon::Star, cx_, 62, 24, kYellow);
  int y = 92;
  if (s.last_said[0]) {
    g->setFont(kFontSmall);
    y = 88 + 22 * txt::wrap(g, s.last_said, cx_, cy_, 190, 92, 20, 2, kDim, 9999, true, 300);
  }
  g->drawFastHLine(cx_ - 120, y, 240, kFaint);
  g->setFont(kFontSmallBold);
  txt::wrap(g, s.answer, cx_, cy_, 212, y + 26, 23, 11, kWhite, (now - m.overlaySinceMs) * 60 / 1000);
  g->setFont(kFontSmall);
  txt::drawCentered(g, it ? "tocca per chiudere" : "tap to close", cx_, 426, kFaint);
}

void UiRenderer::drawNoteView(G* g, const UiModel& m) {
  pa::drawIcon(g, pa::Icon::Note, cx_, 80, 34, kYellow);
  g->setFont(kFontMed);
  txt::wrap(g, m.noteText, cx_, cy_, 200, 150, 30, 8, kWhite, 9999, true, 330);
  g->setFont(kFontSmall);
  txt::drawCentered(g, m.italian ? "tocca per chiudere" : "tap to close", cx_, 420, kFaint);
}

// ---- Scenery ---------------------------------------------------------------------------------------
void UiRenderer::drawSky(G* g, const UiModel& m, uint32_t now) {
  // Parallax: the far sky slides against the tilt.
  const int pdx = -(int)lroundf(parX_ * 18), pdy = -(int)lroundf(parY_ * 12);
  if (m.night) {
    av::setLight(av::lightFor(0, true, false));
    drawNightSky(g, now);
    if (pa::realistic()) {
      av::glow(cx_ + 120 + pdx, 130 + pdy, 90, 120, 130, 170, 80);  // moon halo
      drawFireflies(now);
    }
    pa::drawIcon(g, pa::Icon::Moon, cx_ + 120 + pdx, 130 + pdy, 30, rgb(240, 230, 180));
    return;
  }
  if (!m.timeValid) return;
  const float h = m.hour + m.minute / 60.0f;
  // Dark, AMOLED-friendly palettes: the top of the sky and the horizon.
  Rgb top{6, 24, 60}, hor{18, 60, 96};
  if (h < 8) {          // dawn
    top = mix({16, 10, 40}, {6, 24, 60}, (h - 5) / 3);
    hor = mix({90, 40, 40}, {18, 60, 96}, (h - 5) / 3);
  } else if (h >= 17 && h < 20) {  // sunset
    top = mix({6, 24, 60}, {24, 10, 46}, (h - 17) / 3);
    hor = mix({18, 60, 96}, {120, 50, 22}, (h - 17) / 2);
  } else if (h >= 20) {  // evening
    top = {8, 8, 28};
    hor = {36, 20, 50};
  }
  const bool storm = c_.wx.valid && c_.wx.sky == weather::Sky::Storm;
  const bool grey = c_.wx.valid && (c_.wx.sky == weather::Sky::Cloudy || c_.wx.sky == weather::Sky::Rain ||
                                    c_.wx.sky == weather::Sky::Fog || storm);
  av::setLight(av::lightFor(h, false, grey));
  if (grey) {
    top = mix(top, {28, 30, 38}, 0.6f);
    hor = mix(hor, {50, 54, 64}, 0.6f);
  }
  if (storm && now - a_.flashMs < 90) {
    top = {120, 120, 150};
    hor = {150, 150, 180};
  } else if (storm && (esp_random() % 400) == 0) {
    a_.flashMs = now;
  }
  constexpr int kHorizon = 300, kFade = 360, kStep = 6;
  for (int y = 0; y < kFade; y += kStep) {
    Rgb c = y < kHorizon ? mix(top, hor, (float)y / kHorizon) : mix(hor, {0, 0, 0}, (float)(y - kHorizon) / (kFade - kHorizon));
    g->fillRect(0, y, w_, kStep, rgb(c.r, c.g, c.b));
  }
  // Sun along an arc from 6:00 (left) to 20:00 (right).
  if (!grey && h >= 6 && h <= 20) {
    const float p = (h - 6) / 14.0f;
    const int sx = cx_ - (int)(cosf(p * kPi) * 165) + pdx, sy = 190 - (int)(sinf(p * kPi) * 80) + pdy;
    const bool warm = h < 8 || h > 17.5f;
    const uint16_t sc = warm ? rgb(255, 150, 60) : rgb(255, 220, 90);
    if (pa::realistic()) {
      av::glow(sx, sy, 80, 255, warm ? 120 : 190, warm ? 40 : 80, 110);
    } else {
      g->fillCircle(sx, sy, 22, rgb(60, 50, 30));
    }
    g->fillCircle(sx, sy, 17, sc);
  }
  // Drifting clouds when cloudy (behind the dog).
  if (grey) {
    for (int i = 0; i < 3; ++i) {
      const int span = w_ + 160;
      const int x = (int)((now / (60 + i * 25) + i * 170) % span) - 80;
      pa::drawCloud(g, x + pdx * (i + 1) / 3, 128 + i * 26 + pdy / 2, 70 + i * 16, rgb(70 + i * 8, 74 + i * 8, 86 + i * 8));
    }
  }
}

// Glowing fireflies drifting in the dark (realistic style, AMOLED: true black around them).
void UiRenderer::drawFireflies(uint32_t now) {
  static const int16_t base[][2] = {{95, 160}, {372, 128}, {352, 300}, {118, 318}, {300, 82}, {60, 240}};
  const float t = now / 1000.0f;
  for (int i = 0; i < 6; ++i) {
    const int x = base[i][0] + (int)(sinf(t * 0.35f + i * 1.3f) * 22) - (int)lroundf(parX_ * (8 + i * 3));
    const int y = base[i][1] + (int)(cosf(t * 0.27f + i * 2.1f) * 16) - (int)lroundf(parY_ * (6 + i * 2));
    const float pulse = 0.5f + 0.5f * sinf(t * (1.1f + i * 0.17f) + i);
    const uint8_t st = (uint8_t)(60 + pulse * 150);
    av::glow(x, y, 26, 110, 170, 40, st);
    av::glow(x, y, 6, 255, 255, 170, st);
  }
}

void UiRenderer::drawWeatherFx(G* g, const UiModel& m, uint32_t now) {
  const bool rain = c_.wx.valid && (c_.wx.sky == weather::Sky::Rain || c_.wx.sky == weather::Sky::Storm);
  const bool snow = c_.wx.valid && c_.wx.sky == weather::Sky::Snow;
  const bool fog = c_.wx.valid && c_.wx.sky == weather::Sky::Fog;
  const int sea = m.timeValid ? season(m.month, m.day) : -1;
  if (rain) {
    for (int i = 0; i < 38; ++i) {
      const uint32_t hsh = (uint32_t)i * 2654435761u;
      const int x = (int)(hsh % 480) - 10;
      const int y = (int)((now * (5 + (hsh >> 9) % 3) / 10 + (hsh >> 12)) % 480) - 10;
      g->drawLine(x, y, x - 4, y + 12, rgb(110, 160, 230));
    }
    return;
  }
  if (snow) {
    const int n = 36;
    for (int i = 0; i < n; ++i) {
      const uint32_t hsh = (uint32_t)i * 2246822519u;
      const float t = now / 1000.0f;
      const int x = (int)(hsh % 466) + (int)(sinf(t + i) * 10);
      const int y = (int)((now / (28 + (hsh >> 10) % 20) + (hsh >> 14)) % 480) - 10;
      g->fillCircle(x, y, 1 + (hsh >> 20) % 2, kWhite);
    }
    return;
  }
  if (fog) {
    for (int i = 0; i < 6; ++i) {
      const int y = 150 + i * 30;
      const int off = (int)((now / 40 + i * 50) % 120);
      for (int x = -120 + off; x < w_; x += 120) g->drawFastHLine(x, y, 70, rgb(70, 72, 80));
    }
    return;
  }
  if (sea == 3) {  // autumn leaves
    static const uint16_t cols[] = {rgb(230, 120, 40), rgb(200, 70, 40), rgb(190, 150, 50)};
    for (int i = 0; i < 6; ++i) {
      const uint32_t hsh = (uint32_t)i * 2654435761u;
      const float t = now / 1000.0f;
      const int x = (int)(hsh % 400) + 30 + (int)(sinf(t * 1.3f + i) * 30);
      const int y = (int)((now / (45 + i * 7) + (hsh >> 12)) % 500) - 20;
      pa::drawLeaf(g, x, y, 7, t * 2 + i, cols[i % 3]);
    }
  } else if (sea == 1) {  // spring: flowers in the grass, petals in the air
    pa::drawFlower(g, cx_ - 150, 330, 6, rgb(255, 140, 190));
    pa::drawFlower(g, cx_ - 120, 345, 5, rgb(255, 255, 255));
    pa::drawFlower(g, cx_ + 130, 338, 6, rgb(200, 160, 255));
    pa::drawFlower(g, cx_ + 158, 325, 5, rgb(255, 220, 90));
    for (int i = 0; i < 4; ++i) {
      const float t = now / 1000.0f;
      const int x = (int)((now / (30 + i * 9) + i * 120) % 520) - 30;
      const int y = 150 + i * 40 + (int)(sinf(t * 2 + i) * 14);
      g->fillEllipse(x, y, 3, 2, rgb(255, 170, 200));
    }
  } else if (sea == 2) {  // summer: a butterfly by day, fireflies in the evening
    const float t = now / 1000.0f;
    if (m.hour >= 20 || m.hour < 6) {
      for (int i = 0; i < 6; ++i) {
        const float on = sinf(t * 2 + i * 1.7f);
        if (on < 0.3f) continue;
        const int x = 70 + (i * 61) % 320 + (int)(sinf(t * 0.7f + i) * 20);
        const int y = 160 + (i * 37) % 150 + (int)(cosf(t * 0.5f + i) * 12);
        g->fillCircle(x, y, 2, rgb(220, 255, 120));
      }
    } else {
      const int bx = cx_ + (int)(sinf(t * 0.5f) * 150), by = 150 + (int)(sinf(t * 1.3f) * 30);
      const int flap = (int)(fabsf(sinf(t * 14)) * 7) + 2;
      g->fillEllipse(bx - 5, by, flap, 7, rgb(255, 170, 60));
      g->fillEllipse(bx + 5, by, flap, 7, rgb(255, 170, 60));
      g->drawFastVLine(bx, by - 5, 10, kBlack);
    }
  }
}

void UiRenderer::drawDecor(G* g, int cx, int groundY, int size) {
  const progress::State pg = progress::get();
  if (pg.rug) pa::drawRug(g, cx, groundY - 2, size + 80, 40);
  if (pg.kennel) pa::drawKennel(g, cx - size / 2 - 52, groundY, 76);
  if (pg.bone) pa::drawBone(g, cx + size / 2 + 34, groundY - 8, 34, rgb(245, 235, 215));
}

void UiRenderer::drawWeatherBadge(G* g, int cx, int baseline) {
  if (!c_.wx.valid) return;
  char t[12];
  snprintf(t, sizeof(t), "%d°", (int)lroundf(c_.wx.temp));
  g->setFont(kFontSmallBold);
  const int tw = txt::width(g, t);
  pa::drawIcon(g, skyIcon(c_.wx.sky, c_.wx.isDay), cx - tw / 2 - 12, baseline - 6, 18, skyIconColor(c_.wx.sky));
  txt::draw(g, t, cx - tw / 2 + 4, baseline, kWhite);
}

// ---- Relax: sounds for sleeping and relaxing ------------------------------------------------
void UiRenderer::drawRelaxVisual(G* g, int snd, int cx, int cy, int r, bool on, uint32_t now, bool it) {
  const float t = now / 1000.0f;
  const float speed = on ? 1.0f : 0.25f;
  g->fillCircle(cx, cy, r, rgb(14, 12, 32));
  auto chord = [&](int x) {  // half height of the circle at column x
    const int dx = x - cx;
    return dx * dx >= r * r ? 0 : (int)sqrtf((float)(r * r - dx * dx));
  };
  auto inside = [&](int x, int y, int m) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) < (r - m) * (r - m); };
  bool pepita = true;
  switch ((relax::Sound)snd) {
    case relax::Sound::Rain: {
      for (int i = 0; i < 22; ++i) {
        const int x = cx - r + 10 + (i * 53) % (2 * r - 20);
        const int span = 2 * r;
        const int y = cy - r + 20 + (int)(fmodf(t * 140 * speed + i * 97, (float)span));
        const int x2 = x - 4, y2 = y + 14;
        if (inside(x, y, 6) && inside(x2, y2, 6)) g->drawLine(x, y, x2, y2, rgb(120, 170, 255));
      }
      pa::drawCloud(g, cx, cy - r / 2 - 4, r, rgb(90, 96, 130));
      break;
    }
    case relax::Sound::Waves: {
      g->fillCircle(cx + r / 3, cy - r / 2, 10, rgb(235, 230, 200));  // moon
      av::glow(cx + r / 3, cy - r / 2, 34, 120, 120, 90, 120);
      static const uint16_t kCol[4] = {rgb(30, 60, 120), rgb(35, 80, 150), rgb(40, 105, 180), rgb(60, 140, 210)};
      for (int j = 0; j < 4; ++j) {
        const int base = cy + 2 + j * 13;
        for (int x = cx - r; x <= cx + r; x += 2) {
          const int hc = chord(x);
          if (!hc) continue;
          const float a = x * 0.045f + t * (0.9f + 0.25f * j) * speed + j * 1.7f;
          const int y = base + (int)(sinf(a) * (6 + 2 * j));
          const int top = y < cy - hc ? cy - hc : y, bot = cy + hc;
          if (bot > top) g->fillRect(x, top, 2, bot - top, kCol[j]);
        }
      }
      pepita = false;
      break;
    }
    case relax::Sound::Noise: {
      const float lv = relax::level();
      for (int k = 0; k < 6; ++k) {
        const float rr = fmodf(k * r / 6.0f + t * 18 * speed, (float)r);
        const uint8_t v = (uint8_t)(150 * (1 - rr / r));
        g->drawCircle(cx, cy, (int)rr, rgb(v * 3 / 5, v / 2, v));
      }
      av::glow(cx, cy, r - 10, 120, 90, 200, (uint8_t)(70 + 120 * lv));
      break;
    }
    case relax::Sound::Fire: {
      const int by = cy + r / 2;
      av::glow(cx, by - 30, r + 10, 255, 120, 30, on ? 190 : 100);
      for (int i = 0; i < 7; ++i) {
        const float ph = t * (5.0f + i) * speed + i * 2.3f;
        const int h = 62 + (int)(16 * sinf(ph) + 9 * sinf(ph * 2.7f)) - abs(i - 3) * 11;
        const int x = cx - 39 + i * 13;
        const int sway = (int)(6 * sinf(ph * 1.3f));
        g->fillTriangle(x - 13, by, x + 13, by, x + sway, by - h, rgb(235, 80, 25));
        g->fillTriangle(x - 9, by, x + 9, by, x + sway * 2 / 3, by - h * 3 / 4, rgb(255, 150, 40));
        g->fillTriangle(x - 5, by, x + 5, by, x + sway / 2, by - h / 2, rgb(255, 225, 110));
      }
      g->fillRoundRect(cx - 44, by - 4, 88, 12, 6, rgb(110, 60, 30));
      g->fillRoundRect(cx - 34, by + 6, 68, 10, 5, rgb(85, 45, 22));
      pepita = false;
      break;
    }
    case relax::Sound::Lullaby: {
      g->fillCircle(cx - r / 3, cy - r / 3, 18, rgb(250, 225, 140));
      g->fillCircle(cx - r / 3 + 9, cy - r / 3 - 6, 16, rgb(14, 12, 32));
      av::glow(cx - r / 3, cy - r / 3, 46, 140, 120, 60, 110);
      for (int i = 0; i < 5; ++i) {
        const float p = fmodf(t * 0.25f * speed + i * 0.2f, 1.0f);
        const int x = cx + 10 + (int)(sinf(p * 6 + i) * 14) + (i % 3 - 1) * 22;
        const int y = cy + r / 3 - (int)(p * r * 1.1f);
        if (!inside(x, y, 14)) continue;
        const uint16_t c = i % 2 ? rgb(255, 200, 230) : rgb(200, 210, 255);
        g->fillEllipse(x, y, 5, 4, c);
        g->drawFastVLine(x + 4, y - 14, 14, c);
        g->drawLine(x + 4, y - 14, x + 9, y - 10, c);
      }
      break;
    }
    default: {  // breathing guide
      int stage = 0;
      float left = 0;
      const float sz = on ? relax::breath(now, stage, left) : 0.5f;
      const int rr = (int)(r * (0.3f + 0.62f * sz));
      av::glow(cx, cy, rr + 26, 110, 90, 230, 150);
      g->fillCircle(cx, cy, rr, rgb(70, 60, 150));
      g->drawCircle(cx, cy, rr, rgb(170, 160, 255));
      g->setFont(kFontSmallBold);
      static const char* const kIt[3] = {"Inspira", "Trattieni", "Espira"};
      static const char* const kEn[3] = {"Breathe in", "Hold", "Breathe out"};
      if (on) {
        txt::drawCentered(g, it ? kIt[stage] : kEn[stage], cx, cy - 4, kWhite);
        char n[8];
        snprintf(n, sizeof(n), "%d", (int)ceilf(left));
        g->setFont(kFontMed);
        txt::drawCentered(g, n, cx, cy + 24, rgb(220, 215, 255));
      } else {
        txt::drawCentered(g, "4 - 7 - 8", cx, cy + 6, kWhite);
      }
      pepita = false;
      break;
    }
  }
  if (pepita) {  // Pepita napping along
    const int sc = 2, w = 36 * sc, h = 18 * sc;
    pa::drawSleeping(g, cx - w / 2, cy + r - h - 14, sc);
  }
  g->drawCircle(cx, cy, r, rgb(60, 54, 100));
}

void UiRenderer::drawRelax(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  drawNightSky(g, now);
  g->setFont(kFontMed);
  txt::drawCentered(g, "Relax", cx_, 96, rgb(170, 175, 255));
  const int sel = m.overlaySel % relax::kSoundCount;
  const bool same = (int)relax::sound() == sel;
  const bool on = same && relax::playing();
  drawRelaxVisual(g, sel, cx_, cy_ - 40, 80, on || (same && relax::fadingOut()), now, it);
  g->setFont(kFontMed);
  txt::drawCentered(g, relax::name((relax::Sound)sel, it), cx_, cy_ + 72, kWhite);
  g->setFont(kFontSmall);
  const char* st;
  if (on) st = it ? "Tocca per fermare" : "Tap to stop";
  else if (same && relax::fadingOut()) st = it ? "Sfuma piano..." : "Fading out...";
  else st = it ? "Tocca per ascoltare" : "Tap to listen";
  txt::drawCentered(g, st, cx_, cy_ + 100, on ? kGreen : kDim);
  // chips: sleep timer and volume
  char a[32];
  const uint16_t tm = relax::timerMin();
  if (!tm) {
    strlcpy(a, it ? "Timer: no" : "Timer: off", sizeof(a));
  } else if (relax::playing()) {
    const uint32_t r = relax::remainingS(now);
    snprintf(a, sizeof(a), "Timer %u:%02u", (unsigned)(r / 60), (unsigned)(r % 60));
  } else {
    snprintf(a, sizeof(a), "Timer %u min", tm);
  }
  g->fillRoundRect(cx_ - 148, kRelaxChipY - 20, 140, 40, 20, kCard);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, a, cx_ - 78, kRelaxChipY + 6, tm ? kYellow : kDim);
  g->fillRoundRect(cx_ + 8, kRelaxChipY - 20, 140, 40, 20, kCard);
  txt::drawCentered(g, "Vol", cx_ + 50, kRelaxChipY + 6, kDim);
  for (int i = 0; i < 3; ++i) {
    g->fillCircle(cx_ + 84 + i * 16, kRelaxChipY, 5, i < relax::volume() ? kWhite : kFaint);
  }
  drawCarouselArrows(g);
  for (int i = 0; i < relax::kSoundCount; ++i) {
    g->fillCircle(cx_ - (relax::kSoundCount - 1) * 7 + i * 14, 418, i == sel ? 4 : 3, i == sel ? kWhite : kFaint);
  }
}

// ---- Seasonal events --------------------------------------------------------------------------
void UiRenderer::drawEventScene(G* g, const UiModel& m, int cx, int groundY, int size, uint32_t now, bool front) {
  const events::Kind k = (events::Kind)m.eventKind;
  if (k == events::Kind::None) return;
  const float t = now / 1000.0f;
  const int px = cx + size / 2 + 62;  // prop on the right of the dog
  auto twinkle = [&](int i) { return 0.5f + 0.5f * sinf(t * 2.2f + i * 1.9f); };
  switch (k) {
    case events::Kind::Christmas:
    case events::Kind::NewYear: {
      if (!front) {
        // tree with blinking lights and a glowing star
        const int h = 118, base = groundY - 6;
        g->fillRect(px - 6, base - 12, 12, 14, rgb(110, 65, 35));
        for (int i = 0; i < 3; ++i) {
          const int top = base - h + i * 30, w = 30 + i * 14;
          g->fillTriangle(px, top, px - w, top + 46, px + w, top + 46, i == 1 ? rgb(30, 120, 60) : rgb(25, 105, 52));
        }
        static const uint16_t kLights[] = {rgb(255, 70, 70), rgb(255, 210, 60), rgb(90, 170, 255), rgb(255, 120, 220)};
        static const int8_t kPos[][2] = {{-14, 40}, {12, 52}, {-24, 72}, {4, 80}, {26, 92}, {-34, 104}, {-8, 108}, {20, 112}};
        for (int i = 0; i < 8; ++i) {
          const int x = px + kPos[i][0], y = base - h + kPos[i][1];
          const float tw = twinkle(i);
          const uint16_t c = kLights[i % 4];
          g->fillCircle(x, y, 3, c);
          const uint8_t r = (c >> 11) << 3, gg = ((c >> 5) & 63) << 2, b = (c & 31) << 3;
          av::glow(x, y, 12, r, gg, b, (uint8_t)(60 + 140 * tw));
        }
        const int sy = base - h - 4;
        pa::drawIcon(g, pa::Icon::Star, px, sy, 20, kYellow);
        av::glow(px, sy, 30, 255, 220, 120, (uint8_t)(110 + 60 * twinkle(9)));
        if (k == events::Kind::NewYear) {  // fireworks in the sky
          for (int f = 0; f < 2; ++f) {
            const float cyc = fmodf(t * 0.45f + f * 0.5f, 1.0f);
            const int fx = cx + (f ? -110 : 95), fy = 150 + f * 25;
            const int rr = (int)(cyc * 60);
            const uint16_t c = f ? rgb(255, 200, 80) : rgb(120, 200, 255);
            const uint8_t fade = (uint8_t)(255 * (1 - cyc));
            for (int i = 0; i < 14; ++i) {
              const float a = i * 2 * kPi / 14;
              g->fillCircle(fx + (int)(cosf(a) * rr), fy + (int)(sinf(a) * rr) + (int)(cyc * cyc * 18), 2, c);
            }
            av::glow(fx, fy, rr + 20, f ? 255 : 120, f ? 190 : 190, f ? 90 : 255, fade / 2);
          }
        }
      } else {
        // a few snow sparkles drifting down
        for (int i = 0; i < 12; ++i) {
          const float p = fmodf(t * (0.05f + 0.01f * (i % 4)) + i * 0.083f, 1.0f);
          const int x = cx - 180 + (i * 67) % 360 + (int)(sinf(t + i) * 8);
          const int y = 120 + (int)(p * (groundY - 120));
          g->fillCircle(x, y, i % 3 ? 1 : 2, rgb(225, 235, 255));
        }
      }
      break;
    }
    case events::Kind::Valentine: {
      if (!front) break;
      for (int i = 0; i < 7; ++i) {
        const float p = fmodf(t * 0.12f + i * 0.143f, 1.0f);
        const int x = cx - 150 + (i * 53) % 300 + (int)(sinf(t * 1.3f + i) * 10);
        const int y = groundY - (int)(p * (groundY - 110));
        pa::drawHeart(g, x, y, 10 + (i % 3) * 4, p > 0.8f ? rgb(150, 50, 90) : kPink);
      }
      break;
    }
    case events::Kind::Easter: {
      if (front) break;
      static const uint16_t kEgg[][2] = {{rgb(255, 170, 200), rgb(255, 255, 255)},
                                         {rgb(150, 200, 255), rgb(255, 230, 90)},
                                         {rgb(170, 230, 140), rgb(255, 140, 180)}};
      static const int8_t kAt[][2] = {{0, 0}, {22, 6}, {-22, 8}};
      for (int i = 0; i < 3; ++i) {
        const int x = px - 16 + kAt[i][0], y = groundY - 14 + kAt[i][1];
        g->fillEllipse(x, y, 12, 16, kEgg[i][0]);
        g->fillRect(x - 11, y - 2, 22, 4, kEgg[i][1]);
        g->fillCircle(x - 4, y - 8, 2, kEgg[i][1]);
        g->fillCircle(x + 4, y + 8, 2, kEgg[i][1]);
      }
      break;
    }
    case events::Kind::Halloween: {
      if (!front) {  // carved pumpkin with a candle inside
        const int y = groundY - 26;
        av::glow(px, y, 60, 255, 120, 20, (uint8_t)(90 + 60 * twinkle(3)));
        g->fillEllipse(px - 14, y, 18, 24, rgb(225, 110, 20));
        g->fillEllipse(px + 14, y, 18, 24, rgb(225, 110, 20));
        g->fillEllipse(px, y, 20, 26, rgb(245, 130, 30));
        g->fillRect(px - 3, y - 32, 6, 9, rgb(80, 120, 40));
        const uint16_t lit = rgb(255, 225, 90);
        g->fillTriangle(px - 13, y - 8, px - 5, y - 8, px - 9, y - 15, lit);
        g->fillTriangle(px + 5, y - 8, px + 13, y - 8, px + 9, y - 15, lit);
        g->fillTriangle(px - 12, y + 6, px + 12, y + 6, px, y + 14, lit);
      } else {  // bats
        for (int i = 0; i < 3; ++i) {
          const float p = fmodf(t * 0.08f + i * 0.33f, 1.0f);
          const int x = 40 + (int)(p * 390), y = 140 + i * 24 + (int)(sinf(t * 2 + i * 2) * 10);
          const int flap = (int)(sinf(t * 14 + i) * 6);
          const uint16_t c = rgb(60, 40, 80);
          g->fillCircle(x, y, 3, c);
          g->fillTriangle(x, y, x - 14, y - 4 - flap, x - 8, y + 4, c);
          g->fillTriangle(x, y, x + 14, y - 4 - flap, x + 8, y + 4, c);
        }
      }
      break;
    }
    case events::Kind::PetBirthday:
    case events::Kind::OwnerBirthday: {
      if (!front) {  // cake with candles
        const int y = groundY - 6;
        g->fillRoundRect(px - 34, y - 26, 68, 26, 6, rgb(245, 210, 225));
        g->fillRoundRect(px - 24, y - 46, 48, 22, 6, rgb(255, 245, 250));
        for (int i = 0; i < 6; ++i) g->fillCircle(px - 30 + i * 12, y - 26, 4, rgb(255, 120, 170));
        for (int i = 0; i < 3; ++i) {
          const int x = px - 12 + i * 12;
          g->fillRect(x - 2, y - 60, 4, 14, i == 1 ? rgb(120, 190, 255) : rgb(255, 220, 90));
          const int fl = (int)(sinf(t * 9 + i * 2) * 1.5f);
          g->fillEllipse(x + fl, y - 64, 3, 5, rgb(255, 200, 70));
          av::glow(x, y - 64, 16, 255, 170, 60, 170);
        }
      } else {  // confetti
        static const uint16_t kC[] = {kPink, kYellow, kBlue, kGreen, kPurple};
        for (int i = 0; i < 16; ++i) {
          const float p = fmodf(t * (0.08f + 0.02f * (i % 3)) + i * 0.0625f, 1.0f);
          const int x = cx - 190 + (i * 89) % 380 + (int)(sinf(t * 2 + i) * 10);
          const int y = 110 + (int)(p * (groundY - 110));
          g->fillRect(x, y, 4 + (i % 2) * 2, 3 + ((i + 1) % 2) * 3, kC[i % 5]);
        }
      }
      break;
    }
    default: break;
  }
}
