// -----------------------------------------------------------------------------
//  ui_screens.cpp - v3 screens: agenda (notes, shopping, to-dos, reminders,
//  calendar), wrist tools, watch face, arcade room, shop, daily challenges,
//  morning briefing, answers to questions, and the living home scenery
//  (sky by time of day, seasons, real weather, home decor).
// -----------------------------------------------------------------------------
#include <algorithm>
#include <math.h>

#include "avatar.h"
#include "backdrop.h"
#include "config.h"
#include "intents.h"
#include "games.h"
#include "pet_art.h"
#include "events.h"
#include "progress.h"
#include "relax.h"
#include "settings.h"
#include "ui_renderer.h"
#include "ui_kit.h"
#include "ui_style.h"
#include "ui_text.h"
#include "ui_aa.h"

using namespace uistyle;

namespace {

constexpr int kWalkBtnY = 414;
constexpr int kRelaxChipY = 384;
constexpr int kAgendaY0 = 187;
constexpr int kAgendaRowH = 52;
constexpr int kAgendaTabY = 129;   // centre of the tab tiles
constexpr int kAgendaTabW = 66;
constexpr int kToolDX = 89, kToolY0 = 165, kToolY1 = 326, kToolR = 79;   // tools grid
constexpr int kSwBtnY = 361, kSwBtnDX = 115;                              // stopwatch buttons
constexpr int kSetY0 = 124, kSetRowH = 50, kSetRows = 5;                  // settings rows
constexpr int kTrickCount = 7, kTrickW = 150, kTrickH = 42;               // tricks grid

void trickPos(int i, int cx, int& x, int& y) {
  y = 140 + (i / 2) * 52;
  x = (i == 6) ? cx : cx + (i % 2 ? 80 : -80);
}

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
      if (abs(y - kWalkBtnY) < 30 && abs(x - cx_) < 80) r.hit = Hit::Center;
      return r;
    }
    if (m.overlay == Overlay::Settings) {
      if (y < 105) r.hit = Hit::Back;
      else if (y >= kSetY0 && y < kSetY0 + kSetRows * kSetRowH && abs(x - cx_) < 170) {
        r.hit = Hit::Item;
        r.index = (y - kSetY0) / kSetRowH;
      }
      return r;
    }
    if (m.overlay == Overlay::Tricks) {
      if (y < 105) {
        r.hit = Hit::Back;
        return r;
      }
      for (int i = 0; i < kTrickCount; ++i) {
        int bx, by;
        trickPos(i, cx_, bx, by);
        if (abs(x - bx) < kTrickW / 2 + 4 && abs(y - by) < kTrickH / 2 + 4) {
          r.hit = Hit::Item;
          r.index = i + 1;   // intents::Trick
        }
      }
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
    const int tabsHalf = (kAgendaTabs * (kAgendaTabW + 4)) / 2;
    if (abs(y - kAgendaTabY) < 41 && x < cx_ - tabsHalf) r.hit = Hit::Prev;
    else if (abs(y - kAgendaTabY) < 41 && x > cx_ + tabsHalf) r.hit = Hit::Next;
    else if (abs(y - kAgendaTabY) < 41) {
      r.hit = Hit::Chip;
      r.index = constrain((x - (cx_ - tabsHalf)) / (kAgendaTabW + 4), 0, kAgendaTabs - 1);
    }
    else if (y >= kAgendaY0 && y < kAgendaY0 + kAgendaRows * kAgendaRowH && x > 30 && x < w_ - 30) {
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
        const int bx = cx_ + (i % 2 ? kToolDX : -kToolDX), by = i / 2 ? kToolY1 : kToolY0;
        if (inCircle(x, y, bx, by, kToolR + 4)) {
          r.hit = Hit::Item;
          r.index = i;
        }
      }
      return r;
    }
    if (y < 80) {
      r.hit = Hit::Back;
      return r;
    }
    switch (m.tool) {
      case Tool::Stopwatch:
        if (inCircle(x, y, cx_ - kSwBtnDX, kSwBtnY, 46)) r.hit = Hit::BtnLeft;
        else if (inCircle(x, y, cx_, kSwBtnY, 46)) r.hit = Hit::Center;
        else if (inCircle(x, y, cx_ + kSwBtnDX, kSwBtnY, 46)) r.hit = Hit::BtnRight;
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
        if (inCircle(x, y, cx_ - 125, 230, 42)) r.hit = Hit::BtnLeft;
        else if (inCircle(x, y, cx_ + 125, 230, 42)) r.hit = Hit::BtnRight;
        else if (inCircle(x, y, cx_, 214, 80)) r.hit = Hit::BtnRight;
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
  kit::arrows(g, cx_, cy_ - 10, 182, rgb(200, 180, 230));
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
  static const ic::Id kTabIcon[] = {ic::Id::TabNote, ic::Id::TabCart, ic::Id::TabCheck, ic::Id::TabBell,
                                    ic::Id::TabCalendar};
  static const char* const kShortIt[] = {"Note", "Spesa", "Da fare", "Promem.", "Calend."};
  static const char* const kShortEn[] = {"Notes", "Shop", "To-do", "Remind.", "Calend."};
  const uint8_t tab = m.agendaTab;
  kit::title(g, cx_, 58, ic::Id::CalendarPink, "Agenda");
  // Tab tiles
  const int step = kAgendaTabW + 4;
  const int tx0 = cx_ - (kAgendaTabs * step - 4) / 2;
  for (int i = 0; i < kAgendaTabs; ++i) {
    const int x = tx0 + i * step, y = kAgendaTabY - 41;
    const bool sel = i == tab;
    if (sel) {
      aa::rrect(x, y, kAgendaTabW, 82, 14, aa::rgb(152, 106, 238), aa::rgb(112, 72, 200));
      aa::rrectStroke(x, y, kAgendaTabW, 82, 14, 2.2f, aa::rgb(198, 164, 255));
    } else {
      aa::rrect(x, y, kAgendaTabW, 82, 14, aa::rgb(44, 40, 50), aa::rgb(32, 29, 37));
      aa::rrectStroke(x, y, kAgendaTabW, 82, 14, 1.2f, aa::rgb(66, 62, 74), 200);
    }
    ic::draw(kTabIcon[i], x + kAgendaTabW / 2, y + 29, sel || i != 2 ? 255 : 210);
    g->setFont(kFTiny);
    txt::drawCentered(g, it ? kShortIt[i] : kShortEn[i], x + kAgendaTabW / 2, y + 66, kWhite);
  }
  aa::tri(33, kAgendaTabY, 47, kAgendaTabY - 11, 47, kAgendaTabY + 11, aa::rgb(184, 152, 244));
  aa::tri(w_ - 33, kAgendaTabY, w_ - 47, kAgendaTabY - 11, w_ - 47, kAgendaTabY + 11, aa::rgb(184, 152, 244));

  if (c_.itemCount == 0) {
    g->setFont(kFSmall);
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
    txt::wrap(g, hint, cx_, cy_, 196, 236, 26, 4, kDim, 9999, true, 320);
    return;
  }

  for (int i = 0; i < c_.itemCount; ++i) {
    const int y = kAgendaY0 + i * kAgendaRowH;
    const int mid = y + 23;
    const int half = min(198, min(kit::chord(238, cy_, y), kit::chord(238, cy_, y + 46)));
    const int x0 = cx_ - half, x1 = cx_ + half;
    aa::rrect(x0, y, x1 - x0, 46, 23, aa::rgb(60, 52, 68), aa::rgb(46, 40, 54));
    char line[128], shown[128];
    int tx = x0 + 70;
    if (tab < 4) {
      const assist::Item& itx = c_.items[i];
      const bool done = itx.done;
      if (tab == 0) ic::draw(ic::Id::TabNote, x0 + 32, mid);
      else ic::draw(done ? ic::Id::Done : ic::Id::Ring, x0 + 32, mid);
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
      g->setFont(kFBody);
      fit(g, line, shown, sizeof(shown), x1 - tx - 20);
      const uint16_t tc = done ? rgb(164, 158, 172) : kWhite;
      txt::draw(g, shown, tx, mid + 7, tc);
      if (done) aa::line(tx, mid, tx + txt::width(g, shown), mid, 1.8f, aa::rgb(170, 164, 178));
    } else {
      const cal::Event& e = c_.events[c_.scroll + i];
      char when[16];
      if (e.allDay) strlcpy(when, it ? "giorno" : "all day", sizeof(when));
      else fmtClock(when, sizeof(when), e.start);
      const bool today = isToday(e.start);
      g->setFont(kFTiny);
      txt::drawCentered(g, today ? (it ? "oggi" : "today") : (it ? "dom." : "tmrw"), x0 + 44, mid - 3,
                        today ? kGreen : kDim);
      g->setFont(kFSmallB);
      txt::drawCentered(g, when, x0 + 44, mid + 15, kWhite);
      tx = x0 + 88;
      g->setFont(kFBody);
      fit(g, e.title, shown, sizeof(shown), x1 - tx - 20);
      txt::draw(g, shown, tx, mid + 7, kWhite);
    }
  }
  if (c_.listTotal > kAgendaRows) {
    char more[24];
    snprintf(more, sizeof(more), "%d-%d / %d", c_.scroll + 1, c_.scroll + c_.itemCount, c_.listTotal);
    g->setFont(kFTiny);
    txt::drawCentered(g, more, cx_, 418, kDim);
  }
}

// ---- Tools page ----------------------------------------------------------------------------------
void UiRenderer::drawTools(G* g, const UiModel& m, uint32_t now) {
  using tools::Tool;
  const bool it = m.italian;
  if (m.tool == Tool::None) {
    kit::title(g, cx_, 58, ic::Id::Wrench, it ? "Strumenti" : "Tools");
    struct B {
      ic::Id icon;
      int iconDy;
      uint32_t top, bottom, border;
      const char* it;
      const char* en;
    } b[4] = {{ic::Id::ToolStopwatch, -26, aa::rgb(70, 44, 98), aa::rgb(36, 22, 54), aa::rgb(132, 94, 186), "Cronometro", "Stopwatch"},
              {ic::Id::ToolChef, -30, aa::rgb(86, 50, 42), aa::rgb(46, 24, 20), aa::rgb(166, 104, 86), "Timer cucina", "Timers"},
              {ic::Id::ToolDrop, -30, aa::rgb(40, 58, 102), aa::rgb(20, 28, 56), aa::rgb(88, 122, 196), "Acqua", "Water"},
              {ic::Id::ToolDice, -30, aa::rgb(100, 38, 72), aa::rgb(54, 18, 40), aa::rgb(186, 76, 132), "Dadi", "Dice"}};
    for (int i = 0; i < 4; ++i) {
      const int bx = cx_ + (i % 2 ? kToolDX : -kToolDX), by = i / 2 ? kToolY1 : kToolY0;
      aa::disc(bx, by, kToolR, b[i].top, b[i].bottom);
      aa::ring(bx, by, kToolR, 2.2f, b[i].border, 220);
      ic::draw(b[i].icon, bx, by + b[i].iconDy);
      const char* label = it ? b[i].it : b[i].en;
      if (i == 1 && it) {   // two lines inside the circle
        g->setFont(kFLabel);
        txt::drawCentered(g, "Timer", bx, by + 27, kWhite);
        txt::drawCentered(g, "cucina", bx, by + 51, kWhite);
      } else {
        g->setFont(i >= 2 ? kFBig : kFLabel);
        txt::drawCentered(g, label, bx, by + (i >= 2 ? 36 : 35), kWhite);
      }
    }
    // Small live badges
    if (tools::swRunning()) aa::disc(cx_ - kToolDX + 56, kToolY0 - 56, 7, aa::rgb(90, 230, 120), aa::rgb(60, 200, 90));
    int active = 0;
    for (int i = 0; i < tools::kTimers; ++i) active += tools::timer(i).active;
    if (active) aa::disc(cx_ + kToolDX + 56, kToolY0 - 56, 7, aa::rgb(255, 180, 70), aa::rgb(240, 140, 30));
    return;
  }

  auto title = [&](pa::Icon icon, uint16_t c, const char* t) {
    kit::header(g, cx_, 96, icon, c, t);
    g->setFont(kFontMed);
    const int ax = std::max(110, txt::width(g, t) / 2 + 50);
    g->fillTriangle(cx_ - ax, 88, cx_ - ax + 12, 80, cx_ - ax + 12, 96, kDim);
  };

  switch (m.tool) {
    case Tool::Stopwatch: {
      kit::title(g, cx_, 60, ic::Id::StopwatchPink, it ? "Cronometro" : "Stopwatch");
      const uint32_t ms = tools::swMs(now);
      char t[24];
      snprintf(t, sizeof(t), "%02lu:%02lu.%lu", (unsigned long)(ms / 60000), (unsigned long)(ms / 1000 % 60),
               (unsigned long)(ms / 100 % 10));
      g->setFont(kFDigits);
      txt::drawCentered(g, t, cx_, 157, kWhite);
      uint32_t laps[5];
      const int n = tools::swLaps(laps, 3);
      const int cx0 = 59, cy0 = 178, cw = 350, rowH = 41;
      aa::rrect(cx0, cy0, cw, 128, 22, aa::rgb(40, 32, 52), aa::rgb(28, 22, 36));
      aa::rrectStroke(cx0, cy0, cw, 128, 22, 1.2f, aa::rgb(64, 52, 80), 200);
      if (n == 0) {
        g->setFont(kFSmall);
        txt::drawCentered(g, it ? "Premi Giro per segnare un tempo" : "Tap Lap to mark a time", cx_, cy0 + 70, kDim);
      }
      for (int i = 0; i < n; ++i) {
        const int ry = cy0 + 2 + i * rowH;
        if (i == 0) aa::rrect(cx0 + 1, ry, cw - 2, rowH, 20, aa::rgb(88, 62, 124), aa::rgb(66, 44, 98));
        else if (i >= 2) aa::line(cx0 + 16, ry + 1, cx0 + cw - 16, ry + 1, 1.4f, aa::rgb(88, 70, 112));
        char lab[16];
        snprintf(lab, sizeof(lab), "%s %d", it ? "Giro" : "Lap", n - i);
        snprintf(t, sizeof(t), "%02lu:%02lu.%lu", (unsigned long)(laps[i] / 60000),
                 (unsigned long)(laps[i] / 1000 % 60), (unsigned long)(laps[i] / 100 % 10));
        g->setFont(kFBody);
        txt::draw(g, lab, cx0 + 30, ry + 28, kWhite);
        txt::draw(g, t, cx0 + cw - 26 - txt::width(g, t), ry + 28, kWhite);
      }
      const bool run = tools::swRunning();
      const int lx = cx_ - kSwBtnDX, rx = cx_ + kSwBtnDX;
      aa::disc(lx, kSwBtnY, 44, aa::rgb(66, 42, 92), aa::rgb(40, 24, 58));
      aa::ring(lx, kSwBtnY, 44, 2.6f, aa::rgb(160, 112, 224));
      aa::disc(cx_, kSwBtnY, 46, aa::rgb(84, 84, 90), aa::rgb(46, 46, 50));
      aa::ring(cx_, kSwBtnY, 46, 2.6f, aa::rgb(162, 162, 168));
      if (run) {
        aa::disc(rx, kSwBtnY, 44, aa::rgb(226, 78, 78), aa::rgb(150, 30, 34));
        aa::ring(rx, kSwBtnY, 44, 3, aa::rgb(255, 128, 128));
        ic::draw(ic::Id::PauseWhite, rx, kSwBtnY);
      } else {
        aa::disc(rx, kSwBtnY, 44, aa::rgb(54, 172, 74), aa::rgb(24, 108, 38));
        aa::ring(rx, kSwBtnY, 44, 3, aa::rgb(104, 238, 124));
        ic::draw(ic::Id::Play, rx + 2, kSwBtnY);
      }
      g->setFont(kFBody);
      txt::drawCentered(g, it ? "Giro" : "Lap", lx, kSwBtnY + 7, kWhite);
      txt::drawCentered(g, it ? "Azzera" : "Reset", cx_, kSwBtnY + 7, kWhite);
      break;
    }
    case Tool::Timers: {
      title(pa::Icon::Chef, kOrange, it ? "Timer cucina" : "Kitchen timers");
      for (int i = 0; i < 6; ++i) {
        const int bx = cx_ + (i % 3 - 1) * 104, by = 150 + (i / 3) * 54;
        char l[10];
        snprintf(l, sizeof(l), "%u min", kTimerPresetsS[i] / 60);
        kit::chip(g, bx, by, 92, 44, l, kOrange, kWhite);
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
        kit::card(g, cx_ - 140, by - 18, 280, 36, 18);
        const float frac = t.totalS ? (float)s / t.totalS : 0;
        kit::gradRect(g, cx_ - 140, by - 18, max(36, (int)(280 * frac)), 36, 18, rgb(200, 120, 50), rgb(130, 66, 24));
        g->setFont(kFontMed);
        txt::drawCentered(g, l, cx_ - 10, by + 8, kWhite);
        pa::drawIcon(g, pa::Icon::Cross, cx_ + 116, by, 14, kWhite);
      }
      g->setFont(kFontSmall);
      if (!shown) txt::drawCentered(g, it ? "Tocca una durata per avviare" : "Tap a duration to start", cx_, 300, kDim);
      break;
    }
    case Tool::Water: {
      title(pa::Icon::Drop, kBlue, it ? "Acqua di oggi" : "Water today");
      const uint8_t w = tools::water();
      const bool goal = w >= tools::kWaterGoal;
      kit::gradDisc(g, cx_, 214, 74, goal ? rgb(50, 120, 80) : rgb(50, 96, 170), goal ? rgb(20, 60, 40) : rgb(20, 40, 90));
      pa::drawIcon(g, pa::Icon::Drop, cx_, 200, 70, goal ? rgb(160, 255, 190) : rgb(160, 215, 255));
      char l[16];
      snprintf(l, sizeof(l), "%u/%u", w, tools::kWaterGoal);
      g->setFont(kFontMed);
      txt::drawCentered(g, l, cx_, 262, kWhite);
      for (int i = 0; i < tools::kWaterGoal; ++i) {  // glasses
        const int gx = cx_ - 3 * 34 - 17 + i * 34 + 17, gy = 352;
        const bool full = i < w;
        g->fillTriangle(gx - 11, gy - 15, gx + 11, gy - 15, gx + 8, gy + 13, full ? kBlue : rgb(50, 44, 62));
        g->fillTriangle(gx - 11, gy - 15, gx - 8, gy + 13, gx + 8, gy + 13, full ? kBlue : rgb(50, 44, 62));
        if (full) g->drawFastHLine(gx - 9, gy - 9, 18, rgb(170, 220, 255));
      }
      kit::roundButtonText(g, cx_ - 125, 230, 32, rgb(80, 74, 92), "-1");
      kit::roundButtonText(g, cx_ + 125, 230, 32, kBlue, "+1");
      g->setFont(kFontSmall);
      txt::drawCentered(g, goal ? (it ? "Obiettivo raggiunto!" : "Goal reached!") : (it ? "un bicchiere = +1" : "one glass = +1"),
                        cx_, 398, goal ? kGreen : kDim);
      break;
    }
    case Tool::Dice: {
      const bool coin = tools::coinMode();
      title(coin ? pa::Icon::Coin : pa::Icon::Dice, coin ? kYellow : kPink,
            coin ? (it ? "Testa o croce" : "Heads or tails") : (it ? "Dadi" : "Dice"));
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
        txt::drawCentered(g, m.imu ? (it ? "Tocca o scuoti per lanciare" : "Tap or shake to roll")
                                   : (it ? "Tocca per lanciare" : "Tap to roll"), cx_, 330, kDim);
      }
      kit::chip(g, cx_, 388, 190, 40, coin ? (it ? "Passa ai dadi" : "Use dice") : (it ? "Passa alla moneta" : "Use a coin"),
                kPink, kWhite);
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
    case Overlay::Settings: drawSettings(g, m, now); break;
    case Overlay::Tricks: drawTricks(g, s, m, now); break;
    default: break;
  }
}

// ---- Real walk with Pepita (steps from the motion sensor) -----------------------------------------
void UiRenderer::drawWalk(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const bool park = sprite_ && backdrop::blit(backdrop::Id::Park, (uint16_t*)sprite_->getBuffer(), w_, h_);
  if (!park) kit::pageBg(g, cx_, cy_, w_ / 2);
  av::setLight(av::lightFor(15, false, false));
  // Today's step goal around the bezel.
  const float goal = min(1.0f, m.stepsToday / (float)max<uint32_t>(1, m.stepGoal));
  g->fillArc(cx_, cy_, 230, 222, 0, 360, rgb(40, 34, 30));
  if (goal > 0) g->fillArc(cx_, cy_, 230, 222, -90, -90 + 360 * goal, goal >= 1 ? kGreen : kYellow);
  g->setFont(kFontMed);
  const char* title = it ? "Passeggiata" : "Walk";
  const int tw = txt::width(g, title);
  g->fillRoundRect(cx_ - tw / 2 - 30, 50, tw + 56, 32, 16, rgb(30, 22, 20));
  pa::drawIcon(g, pa::Icon::Paw, cx_ - tw / 2 - 8, 65, 20, kPink);
  txt::draw(g, title, cx_ - tw / 2 + 10, 74, kWhite);
  const bool moving = m.walkLastStepMs && now - m.walkLastStepMs < 2500;
  const int ground = 284;
  // leaves blowing on the path while you walk
  static uint32_t scrollT = 0, lastNow = 0;
  if (moving) scrollT += min<uint32_t>(100, now - lastNow);
  lastNow = now;
  static const uint16_t kLeaf[] = {rgb(230, 120, 40), rgb(200, 70, 40), rgb(230, 170, 60)};
  for (int i = 0; i < 6; ++i) {
    const int x = 420 - (int)((scrollT / (5 + i % 3) + i * 90) % 400);
    const int y = ground - 10 + (i * 17) % 40;
    pa::drawLeaf(g, x, y, 5, scrollT / 300.0f + i, kLeaf[i % 3]);
  }
  if (moving) {
    const int sc = 4, w = 36 * sc, h = 24 * sc;
    const int x = cx_ - w / 2 - 10, y = ground - h;
    pa::drawRun(g, x, y, sc, (int)(now / 130));
    const int lx = x + 24 * sc, ly = y + 11 * sc;
    for (int t = 0; t < 3; ++t) g->drawLine(lx + t, ly, cx_ + 150 + t, 110, kRed);
  } else {
    pa::Pose pose;
    pose.tail = (int8_t)roundf(sinf(now / 90.0f) * 2);
    pose.eventHat = eventHat_;
    pa::drawSitting(g, cx_ - 64, ground - 124, 4, pa::Eyes::Big, pa::Mouth::Tongue, m.accessory, false, pose);
    for (int t = 0; t < 3; ++t) g->drawLine(cx_ + 6 + t, ground - 64, cx_ + 150 + t, 110, kRed);
  }
  if (m.walkSteps == 0 && now - m.walkStartMs < 30000) {
    kit::chip(g, cx_, 108, 190, 32, it ? "Cammina con me!" : "Walk with me!", kYellow, kWhite);
  }
  // Numbers
  char b[32];
  snprintf(b, sizeof(b), "%u", (unsigned)m.walkSteps);
  g->setFont(kFontHuge);
  txt::drawCentered(g, b, cx_, 332, kWhite);
  g->setFont(kFontSmall);
  txt::drawCentered(g, it ? "passi" : "steps", cx_, 352, rgb(220, 210, 200));
  const uint32_t el = (now - m.walkStartMs) / 1000;
  const float km = m.walkSteps * 0.72f / 1000.0f;
  snprintf(b, sizeof(b), "%u:%02u  -  %.2f km", (unsigned)(el / 60), (unsigned)(el % 60), km);
  kit::chip(g, cx_, 378, 180, 30, b, kYellow, kWhite);
  kit::pill(g, cx_, kWalkBtnY, 120, 34, it ? "Fine" : "Done");
  (void)s;
}

void UiRenderer::drawArcade(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  kit::header(g, cx_, 92, pa::Icon::Gamepad, kPink, it ? "Sala giochi" : "Arcade");
  const int n = games::kGameCount;
  const games::Kind k = (games::Kind)(m.overlaySel + 1);
  const uint8_t lvl = levelForXp(s.xp);
  const uint8_t need = games::unlockLevel(k);
  const bool locked = lvl < need;
  const int ty = 186;
  // neighbours, smaller and dimmer
  for (int side = -1; side <= 1; side += 2) {
    const games::Kind nk = (games::Kind)((m.overlaySel + side + n) % n + 1);
    const int x = cx_ + side * 106;
    kit::card(g, x - 36, ty - 36, 72, 72, 18);
    drawGameIcon(g, (int)nk, x, ty, 44, lvl < games::unlockLevel(nk));
  }
  const float bob = sinf(now / 300.0f) * 3;
  if (locked) kit::card(g, cx_ - 52, ty - 52, 104, 104, 24, false);
  else kit::gradRect(g, cx_ - 52, ty - 52, 104, 104, 24, rgb(120, 70, 150), rgb(60, 32, 84));
  g->drawRoundRect(cx_ - 52, ty - 52, 104, 104, 24, locked ? kit::kGlassEdge : rgb(210, 150, 255));
  drawGameIcon(g, (int)k, cx_, ty + (int)bob, 66, locked);
  g->setFont(kFontMed);
  txt::drawCentered(g, games::name(k, it), cx_, 278, locked ? kDim : kWhite);
  g->setFont(kFontSmall);
  char l[48];
  if (k >= games::Kind::Maze) {   // motion game badge
    const char* b = m.imu ? (it ? "inclina l'orologio" : "tilt the watch")
                          : (games::needsMotion(k) ? (it ? "serve il giroscopio" : "needs the motion sensor")
                                                   : (it ? "versione touch" : "touch version"));
    g->setFont(kFontTiny);
    txt::drawCentered(g, b, cx_, 396, m.imu ? kBlue : kDim);
    g->setFont(kFontSmall);
  }
  if (locked) {
    snprintf(l, sizeof(l), it ? "Si sblocca al Lv.%u" : "Unlocks at Lv.%u", need);
    pa::drawIcon(g, pa::Icon::Lock, cx_ - txt::width(g, l) / 2 - 14, 296, 16, kDim);
    txt::drawCentered(g, l, cx_ + 8, 302, kDim);
  } else if (!m.imu && games::needsMotion(k)) {
    txt::drawCentered(g, it ? "Sensore di movimento non trovato" : "No motion sensor found", cx_, 302, kDim);
  } else {
    const int best = games::best(k);
    if (best) {
      if (games::lowerIsBetter(k)) snprintf(l, sizeof(l), "Record: %d ms", best);
      else snprintf(l, sizeof(l), "Record: %d", best);
    } else {
      strlcpy(l, it ? "Nessun record ancora" : "No record yet", sizeof(l));
    }
    txt::drawCentered(g, l, cx_, 302, kDim);
    kit::pill(g, cx_, 346, 140, 40, it ? "Gioca!" : "Play!", kit::kPinkBtn, kit::kPinkBtnLo, kWhite, kFontMed);
  }
  kit::arrows(g, cx_, ty, 196, rgb(200, 180, 230));
  kit::dots(g, cx_, 422, n, m.overlaySel, kPink);
}

void UiRenderer::drawShop(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const progress::State pg = progress::get();
  kit::header(g, cx_, 92, pa::Icon::Shop, kPink, it ? "Negozio" : "Shop");
  char l[48];
  snprintf(l, sizeof(l), "%lu", (unsigned long)pg.coins);
  g->setFont(kFontSmallBold);
  const int cw = txt::width(g, l) + 46;
  g->fillRoundRect(cx_ - cw / 2, 106, cw, 28, 14, kit::kGlass);
  g->drawRoundRect(cx_ - cw / 2, 106, cw, 28, 14, rgb(120, 96, 40));
  pa::drawIcon(g, pa::Icon::Coin, cx_ - cw / 2 + 17, 120, 18, kYellow);
  txt::draw(g, l, cx_ - cw / 2 + 31, 126, kYellow);

  const int i = m.overlaySel;
  const progress::Item& item = progress::item(i);
  const bool owned = progress::owned(i);
  const int py = cy_ - 16;
  g->fillEllipse(cx_, py + 70, 96, 15, rgb(40, 30, 50));
  g->fillEllipse(cx_, py + 70, 70, 10, rgb(56, 42, 68));
  if (item.wear) {
    pa::drawSitting(g, cx_ - 64, py - 60, 4, pa::Eyes::Happy, pa::Mouth::Smile, item.wear,
                    stageForLevel(levelForXp(s.xp)) == Stage::Champion,
                    pa::Pose{(int8_t)roundf(sinf(now / 200.0f) * 2)});
  } else {
    switch (item.decor) {
      case 1: pa::drawCushion(g, cx_, py + 30, 190, 80, 1); break;
      case 2: pa::drawCushion(g, cx_, py + 30, 190, 80, 2); break;
      case 3: pa::drawRug(g, cx_, py + 40, 220, 90); break;
      case 4: pa::drawBone(g, cx_, py + 20, 110, rgb(245, 235, 215)); break;
      case 5: pa::drawKennel(g, cx_, py + 70, 108); break;
      default: break;
    }
  }
  g->setFont(kFontMed);
  txt::drawCentered(g, it ? item.it : item.en, cx_, cy_ + 86, kWhite);
  const int pillY = cy_ + 146;
  if (!owned) {
    snprintf(l, sizeof(l), "%u", item.price);
    g->setFont(kFontSmallBold);
    const int pw = txt::width(g, l);
    const bool afford = pg.coins >= item.price;
    pa::drawIcon(g, pa::Icon::Coin, cx_ - pw / 2 - 12, cy_ + 106, 18, kYellow);
    txt::draw(g, l, cx_ - pw / 2 + 4, cy_ + 112, afford ? kYellow : kRed);
    if (afford) kit::pill(g, cx_, pillY, 140, 38, it ? "Compra" : "Buy");
    else kit::pill(g, cx_, pillY, 200, 34, it ? "Servono crocchette" : "Not enough kibble", kit::kGlassHi, kit::kGlass, kDim);
  } else if (item.wear) {
    const bool worn = settings::get().accessory == item.wear;
    g->setFont(kFontSmallBold);
    txt::drawCentered(g, worn ? (it ? "Indossato" : "Wearing it") : (it ? "Tuo!" : "Yours!"), cx_, cy_ + 112,
                      worn ? kGreen : kWhite);
    kit::pill(g, cx_, pillY, 140, 38, worn ? (it ? "Togli" : "Take off") : (it ? "Indossa" : "Wear"));
  } else {
    const bool on = progress::decorActive(i);
    g->setFont(kFontSmallBold);
    txt::drawCentered(g, on ? (it ? "In casa" : "At home") : (it ? "In soffitta" : "In the attic"), cx_, cy_ + 112,
                      on ? kGreen : kWhite);
    kit::pill(g, cx_, pillY, 140, 38, on ? (it ? "Togli" : "Remove") : (it ? "Metti" : "Place"));
  }
  kit::arrows(g, cx_, cy_ - 10, 182, rgb(200, 180, 230));
  kit::dots(g, cx_, 424, progress::shopCount(), i, kPink);
}

void UiRenderer::drawChallenges(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const progress::State pg = progress::get();
  kit::header(g, cx_, 96, pa::Icon::Calendar, kPink, it ? "Attività di oggi" : "Today's activities");
  for (int i = 0; i < 3; ++i) {
    const progress::Challenge& c = pg.ch[i];
    const int y = 130 + i * 66;
    const int half = min(180, kit::chord(220, cy_, y + 28));
    kit::card(g, cx_ - half, y, 2 * half, 56, 18, false);
    kit::checkbox(g, cx_ - half + 30, y + 28, 22, c.done);
    char t[64], shown[64];
    progress::challengeText(c, it, t, sizeof(t));
    g->setFont(kFontSmallBold);
    fit(g, t, shown, sizeof(shown), 2 * half - 120);
    txt::draw(g, shown, cx_ - half + 54, y + 25, c.done ? kDim : kWhite);
    kit::bar(g, cx_ - half + 54, y + 34, 2 * half - 128, 8, (float)c.progress / max<int>(1, c.target),
             c.done ? kGreen : kYellow);
    char p[12];
    if (c.type == progress::Metric::Steps) snprintf(p, sizeof(p), "%u", (unsigned)min(c.progress, c.target) * 100);
    else snprintf(p, sizeof(p), "%u/%u", min(c.progress, c.target), c.target);
    g->setFont(kFontTiny);
    txt::draw(g, p, cx_ + half - 64, y + 43, kDim);
  }
  char l[48];
  snprintf(l, sizeof(l), it ? "Serie: %u giorni" : "Streak: %u days", pg.streak);
  g->setFont(kFontSmallBold);
  const int w = txt::width(g, l);
  pa::drawIcon(g, pa::Icon::Flame, cx_ - w / 2 - 6, 352, 20, kOrange);
  txt::draw(g, l, cx_ - w / 2 + 10, 359, kOrange);
  g->setFont(kFontSmall);
  txt::drawCentered(g, pg.allDone ? (it ? "Tutte completate! Bravissimo!" : "All done! Amazing!")
                                  : (it ? "Ogni attività +10, tutte e 3: bonus!" : "+10 each, all 3: bonus!"),
                    cx_, 388, pg.allDone ? kGreen : kDim);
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

// ---- v3.4 screens ----------------------------------------------------------------------------------
namespace {
const char* trickLabel(int t, bool it) {
  static const char* const kIt[] = {"", "Seduta", "Zampa", "Rotola", "Salta", "Abbaia", "Gira", "Fai il morto"};
  static const char* const kEn[] = {"", "Sit", "Paw", "Roll over", "Jump", "Speak", "Spin", "Play dead"};
  return t > 0 && t < 8 ? (it ? kIt[t] : kEn[t]) : "";
}
}  // namespace

// Title + caption while Pepita eats, plays, bathes... on the home screen.
void UiRenderer::drawSceneHeader(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const bool bubble = now - a_.replyShownMs < kReplyFreshMs && a_.replySeq != 0;
  pa::Icon icon = pa::Icon::Paw;
  uint16_t ic = kPink;
  const char* title = "";
  const char* caption = "";
  char buf[32];
  switch (s.activity) {
    case Activity::Eat: icon = pa::Icon::Bowl; ic = rgb(240, 96, 86); title = it ? "Mangia" : "Eating";
      caption = it ? "Buon appetito!" : "Enjoy your meal!"; break;
    case Activity::Play: icon = pa::Icon::Ball; ic = kYellow; title = it ? "Gioca" : "Play";
      caption = it ? "Prendi la pallina!" : "Catch the ball!"; break;
    case Activity::Walk: icon = pa::Icon::Tree; ic = kGreen; title = it ? "Passeggiata" : "Walk";
      caption = it ? "Che bella giornata!" : "What a nice day!"; break;
    case Activity::Bath: icon = pa::Icon::Drop; ic = kBlue; title = it ? "Bagnetto" : "Bath time";
      caption = it ? "Splash splash!" : "Splish splash!"; break;
    case Activity::Vet: icon = pa::Icon::Medic; ic = kRed; title = it ? "Veterinario" : "Vet";
      caption = it ? "Visita in corso" : "Check-up"; break;
    case Activity::Welcome: icon = pa::Icon::Heart; ic = kPink; title = it ? "Che bello!" : "Welcome back!";
      caption = it ? "Finalmente insieme" : "Together again"; break;
    case Activity::Gift: icon = pa::Icon::Gift; ic = kPink; title = it ? "Regalo" : "Gift";
      caption = it ? "Che sorpresa!" : "What a surprise!"; break;
    case Activity::Trick:
      icon = pa::Icon::Mic; ic = kPurple;
      snprintf(buf, sizeof(buf), "%s!", trickLabel(s.trick, it));
      title = buf;
      caption = it ? (m.female ? "Bravissima!" : "Bravissimo!") : "Good dog!";
      break;
    default: return;
  }
  if (!bubble) {
    g->setFont(kFontMed);
    const int tw = txt::width(g, title);
    pa::drawIcon(g, icon, cx_ - tw / 2 - 10, 99, 24, ic);
    txt::draw(g, title, cx_ - tw / 2 + 9, 108, kBlack);
    txt::draw(g, title, cx_ - tw / 2 + 8, 107, kWhite);
  }
  kit::pillAuto(g, cx_, 430, caption, 150, 38);   // under the rug, clear of her paws
}

// "Level Up!" celebration: rays, arched title, Pepita, ribbon with the level.
void UiRenderer::drawLevelUp(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  kit::pageBg(g, cx_, cy_, w_ / 2);
  const uint32_t age = now - a_.levelUpMs;
  const int ry = 222;
  // rotating rays
  const float rot = now / 2500.0f;
  for (int i = 0; i < 16; ++i) {
    const float a0 = rot + i * kPi / 8, a1 = a0 + kPi / 22;
    g->fillTriangle(cx_, ry, cx_ + (int)(cosf(a0) * 260), ry + (int)(sinf(a0) * 260), cx_ + (int)(cosf(a1) * 260),
                    ry + (int)(sinf(a1) * 260), i % 2 ? rgb(46, 30, 26) : rgb(64, 42, 24));
  }
  av::glow(cx_, ry, 130, 255, 190, 80, 110);
  // sparkles
  static const uint16_t kSp[] = {kYellow, kPink, kGreen, kBlue, kOrange};
  for (int i = 0; i < 10; ++i) {
    const float a = i * 0.63f + now / 1800.0f;
    const int r = 120 + (i * 37) % 60;
    const int x = cx_ + (int)(cosf(a) * r), y = ry + (int)(sinf(a) * r * 0.8f);
    const float tw = 0.5f + 0.5f * sinf(now / 200.0f + i);
    if (tw > 0.35f) pa::drawIcon(g, pa::Icon::Star, x, y, 10 + (int)(tw * 8), kSp[i % 5]);
  }
  // Pepita jumping for joy
  const float hop = fabsf(sinf(age / 260.0f)) * 14;
  pa::Pose pose;
  pose.tail = (int8_t)roundf(sinf(now / 70.0f) * 2);
  pose.eventHat = eventHat_;
  const int sc = 4, size = 32 * sc;
  pa::drawSitting(g, cx_ - size / 2, ry - size / 2 - 6 - (int)hop, sc, pa::Eyes::Happy, pa::Mouth::Tongue,
                  m.accessory, stageForLevel(levelForXp(s.xp)) == Stage::Champion, pose);
  // arched "Level Up!"
  const char* t = "Level Up!";
  g->setFont(kFontHuge);
  const int n = strlen(t);
  int total = 0;
  int wch[12];
  for (int i = 0; i < n; ++i) {
    char c[2] = {t[i], 0};
    wch[i] = txt::width(g, c) + (t[i] == ' ' ? 6 : 2);
    total += wch[i];
  }
  const float R = 210.0f;
  float x = -total / 2.0f;
  const float pop = age < 400 ? age / 400.0f : 1.0f;
  for (int i = 0; i < n; ++i) {
    char c[2] = {t[i], 0};
    const float mid = x + wch[i] / 2.0f;
    const float a = mid / R;   // radians along the arc
    const int px = cx_ + (int)(sinf(a) * R) - wch[i] / 2;
    const int py = 108 + (int)((1 - cosf(a)) * R) - (int)((1 - pop) * 30);
    txt::draw(g, c, px + 2, py + 3, rgb(120, 60, 0));
    txt::draw(g, c, px, py, kYellow);
    x += wch[i];
  }
  // ribbon
  const int by = 300;
  for (int side = -1; side <= 1; side += 2) {   // ribbon tails with a notch
    const int x0 = cx_ + side * 96, x1 = cx_ + side * 132, xm = cx_ + side * 118;
    g->fillTriangle(x0, by - 4, x1, by - 4, xm, by + 11, rgb(150, 40, 90));
    g->fillTriangle(x0, by - 4, xm, by + 11, x0, by + 28, rgb(150, 40, 90));
    g->fillTriangle(xm, by + 11, x1, by + 28, x0, by + 28, rgb(150, 40, 90));
  }
  kit::gradRect(g, cx_ - 104, by - 14, 208, 40, 6, rgb(255, 120, 170), rgb(200, 50, 110));
  char lv[12];
  snprintf(lv, sizeof(lv), "Lv.%u", levelForXp(s.xp));
  g->setFont(kFontBig);
  txt::drawCentered(g, lv, cx_, by + 18, kWhite);
  char line[48];
  g->setFont(kFontSmallBold);
  if (it) snprintf(line, sizeof(line), "%s %s!", m.female ? "Brava" : "Bravo", m.petName);
  else snprintf(line, sizeof(line), "Well done %s!", m.petName);
  txt::drawCentered(g, line, cx_, 356, kWhite);
  g->setFont(kFontSmall);
  if (it) snprintf(line, sizeof(line), "Hai raggiunto il livello %u!", levelForXp(s.xp));
  else snprintf(line, sizeof(line), "You reached level %u!", levelForXp(s.xp));
  txt::drawCentered(g, line, cx_, 380, rgb(230, 220, 240));
  g->setFont(kFontTiny);
  txt::drawCentered(g, it ? "tocca per continuare" : "tap to continue", cx_, 414, kDim);
}

// Weather page: city, big icon and temperature over a skyline at the time of day.
void UiRenderer::drawWeather(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const float hr = m.timeValid ? m.hour + m.minute / 60.0f : 12.0f;
  const bool night = m.night || hr < 6.0f || hr >= 21.0f;
  const bool grey = c_.wx.valid && c_.wx.sky != weather::Sky::Clear;
  Rgb top{24, 50, 110}, hor{240, 160, 110};
  if (night) { top = {4, 6, 22}; hor = {30, 30, 70}; }
  else if (hr >= 8.0f && hr < 17.0f) { top = {30, 80, 160}; hor = {140, 190, 230}; }
  if (grey) { top = mix(top, night ? Rgb{14, 16, 24} : Rgb{70, 76, 90}, 0.6f); hor = mix(hor, night ? Rgb{30, 32, 40} : Rgb{150, 154, 166}, 0.6f); }
  for (int y = 0; y < 330; y += 4) {
    const Rgb c = mix(top, hor, (float)y / 330);
    g->fillRect(0, y, w_, 4, rgb(c.r, c.g, c.b));
  }
  if (night && !grey) {
    for (int i = 0; i < 18; ++i) {
      const float tw = 0.5f + 0.5f * sinf(now / 700.0f + i * 1.3f);
      const uint8_t v = (uint8_t)(80 + tw * 150);
      g->drawPixel(40 + (i * 97) % 390, 70 + (i * 53) % 200, rgb(v, v, v));
    }
  }
  // skyline
  static const uint8_t kB[] = {60, 90, 70, 120, 80, 150, 100, 70, 130, 95, 60, 110, 85, 140, 75, 100, 65, 90};
  const uint16_t bc = night ? rgb(12, 10, 26) : rgb(36, 30, 56);
  int x = 0;
  for (int i = 0; i < 18; ++i) {
    const int bw = 22 + (i * 7) % 12, bh = kB[i];
    g->fillRect(x, 330 - bh, bw, bh + 140, bc);
    if (i == 5 || i == 13) {   // spires
      g->fillTriangle(x + bw / 2 - 6, 330 - bh, x + bw / 2 + 6, 330 - bh, x + bw / 2, 330 - bh - 30, bc);
    }
    for (int wy = 330 - bh + 8; wy < 320; wy += 12) {
      for (int wx = x + 4; wx < x + bw - 4; wx += 8) {
        if (((wx * 13 + wy * 7 + i) % 5) < (night ? 2 : 1)) g->fillRect(wx, wy, 3, 4, rgb(255, 210, 120));
      }
    }
    x += bw;
    if (x > w_) break;
  }
  g->fillRect(0, 330, w_, h_ - 330, bc);
  // vignette to black at the bottom
  for (int y = 330; y < h_; y += 4) g->fillRect(0, y, w_, 4, kit::mix(bc, kBlack, (float)(y - 330) / (h_ - 330)));
  if (c_.wx.valid && (c_.wx.sky == weather::Sky::Rain || c_.wx.sky == weather::Sky::Storm ||
                      c_.wx.sky == weather::Sky::Snow)) {
    drawWeatherFx(g, m, now);
  }
  g->setFont(kFontMed);
  const char* city = c_.wx.city[0] ? c_.wx.city : (it ? "Meteo" : "Weather");
  txt::drawCentered(g, city, cx_ + 1, 93, kBlack);
  txt::drawCentered(g, city, cx_, 92, kWhite);
  if (!c_.wx.valid) {
    g->setFont(kFontSmallBold);
    txt::drawCentered(g, it ? "Meteo non disponibile" : "No weather yet", cx_, 200, kWhite);
    g->setFont(kFontSmall);
    txt::wrap(g, it ? "Imposta la città nel pannello web e collega il Wi-Fi" : "Set your city in the web panel and connect Wi-Fi",
              cx_, cy_, 190, 232, 24, 3, rgb(220, 220, 235), 9999, true, 300);
    return;
  }
  const pa::Icon ic = skyIcon(c_.wx.sky, !night);
  char t[12];
  snprintf(t, sizeof(t), "%d°", (int)lroundf(c_.wx.temp));
  g->setFont(kFontHuge);
  g->setTextSize(1.4f);
  const int tw = txt::width(g, t);
  const int ix = cx_ - (tw + 96) / 2 + 36;
  if (ic == pa::Icon::Sun && pa::realistic()) av::glow(ix, 168, 70, 255, 200, 80, 120);
  pa::drawIcon(g, ic, ix, 168, 70, skyIconColor(c_.wx.sky));
  txt::draw(g, t + 0, ix + 50, 196, kWhite);
  g->setTextSize(1);
  g->setFont(kFontMed);
  txt::drawCentered(g, weather::skyName(c_.wx.sky, it), cx_ + 1, 371, kBlack);
  txt::drawCentered(g, weather::skyName(c_.wx.sky, it), cx_, 370, kWhite);
  char l[48];
  snprintf(l, sizeof(l), "%d° / %d°   %s %u%%", (int)lroundf(c_.wx.tmin), (int)lroundf(c_.wx.tmax),
           it ? "pioggia" : "rain", c_.wx.rainProb);
  g->setFont(kFontSmall);
  txt::drawCentered(g, l, cx_, 398, rgb(220, 214, 230));
}

// On-device settings: audio, brightness, Wi-Fi, language, info.
void UiRenderer::drawSettings(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  kit::header(g, cx_, 96, pa::Icon::Gear, rgb(200, 196, 214), it ? "Impostazioni" : "Settings");
  static const char* const kBright[2][3] = {{"Bassa", "Media", "Alta"}, {"Low", "Medium", "High"}};
  static const char* const kLang[3] = {"IT", "EN", "IT+EN"};
  struct Row {
    pa::Icon icon;
    const char* label;
  } rows[kSetRows] = {{pa::Icon::Speaker, "Audio"},
                      {pa::Icon::Bright, it ? "Luminosità" : "Brightness"},
                      {pa::Icon::Wifi, "Wi-Fi"},
                      {pa::Icon::Globe, it ? "Lingua" : "Language"},
                      {pa::Icon::Info, "Info"}};
  for (int i = 0; i < kSetRows; ++i) {
    const int y = kSetY0 + i * kSetRowH;
    const int half = min(160, kit::chord(222, cy_, y + 21) - 6);
    kit::card(g, cx_ - half, y + 2, 2 * half, kSetRowH - 8, (kSetRowH - 8) / 2);
    const int mid = y + 2 + (kSetRowH - 8) / 2;
    pa::drawIcon(g, rows[i].icon, cx_ - half + 26, mid, 20, kWhite);
    g->setFont(kFontSmallBold);
    txt::draw(g, rows[i].label, cx_ - half + 46, mid + 6, kWhite);
    const int rx = cx_ + half - 18;
    char v[40];
    switch (i) {
      case 0: kit::toggle(g, rx - 18, mid, !m.muted); break;
      case 1:
        for (int k = 0; k < 3; ++k) g->fillCircle(rx - 70 + k * 12, mid, 4, k <= m.brightLevel ? kYellow : kFaint);
        g->setFont(kFontTiny);
        txt::draw(g, kBright[it ? 0 : 1][min<int>(2, m.brightLevel)], rx - 40, mid + 5, kDim);
        break;
      case 2:
        g->setFont(kFontTiny);
        if (m.wifiOn) {
          char t[48];
          if (m.wifiKnown > 1) snprintf(t, sizeof(t), "%s +%u", m.wifiSsid, (unsigned)(m.wifiKnown - 1));
          else strlcpy(t, m.wifiSsid, sizeof(t));
          fit(g, t, v, sizeof(v), half - 40);
        } else if (m.wifiKnown > 1) {
          char t[32];
          snprintf(t, sizeof(t), it ? "%u reti salvate" : "%u saved", (unsigned)m.wifiKnown);
          fit(g, t, v, sizeof(v), half - 40);
        } else {
          fit(g, it ? "non connesso" : "offline", v, sizeof(v), half - 40);
        }
        txt::draw(g, v, rx - 6 - txt::width(g, v), mid + 5, m.wifiOn ? kDim : kRed);
        g->fillTriangle(rx + 2, mid, rx - 4, mid - 6, rx - 4, mid + 6, kDim);
        break;
      case 3:
        g->setFont(kFontSmallBold);
        txt::draw(g, kLang[min<int>(2, m.langMode)], rx - 6 - txt::width(g, kLang[min<int>(2, m.langMode)]), mid + 6, kYellow);
        g->fillTriangle(rx + 2, mid, rx - 4, mid - 6, rx - 4, mid + 6, kDim);
        break;
      default:
        snprintf(v, sizeof(v), "v%s", FW_VERSION);
        g->setFont(kFontTiny);
        txt::draw(g, v, rx - txt::width(g, v), mid + 5, kDim);
        break;
    }
  }
  g->setFont(kFontTiny);
  char l[48];
  if (m.wifiOn && m.ip[0]) snprintf(l, sizeof(l), it ? "Altro su caviebuddy.local (%s)" : "More at caviebuddy.local (%s)", m.ip);
  else strlcpy(l, it ? "Wi-Fi: tocca per configurare" : "Wi-Fi: tap to set up", sizeof(l));
  txt::drawCentered(g, l, cx_, 396, kDim);
  (void)now;
}

// Tricks: tap one and Pepita does it (or hold A and say it).
void UiRenderer::drawTricks(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  kit::header(g, cx_, 96, pa::Icon::Paw, kPink, it ? "Trucchi" : "Tricks");
  static const uint16_t kC[] = {kYellow, kPink, kOrange, kGreen, kBlue, kPurple, rgb(200, 196, 214)};
  for (int i = 0; i < kTrickCount; ++i) {
    int bx, by;
    trickPos(i, cx_, bx, by);
    kit::card(g, bx - kTrickW / 2, by - kTrickH / 2, kTrickW, kTrickH, kTrickH / 2);
    g->fillCircle(bx - kTrickW / 2 + 22, by, 13, kit::scale(kC[i], 0.35f));
    pa::drawIcon(g, pa::Icon::Paw, bx - kTrickW / 2 + 22, by, 16, kC[i]);
    g->setFont(kFontSmallBold);
    txt::draw(g, trickLabel(i + 1, it), bx - kTrickW / 2 + 42, by + 6, kWhite);
  }
  kit::gradDisc(g, cx_, 362, 26, rgb(150, 96, 230), rgb(80, 40, 140));
  pa::drawIcon(g, pa::Icon::Mic, cx_, 362, 26, kWhite);
  g->setFont(kFontTiny);
  txt::drawCentered(g, it ? "oppure tieni premuto A e dillo!" : "or hold A and say it!", cx_, 408, kDim);
  (void)s;
  (void)now;
}

// ---- Pepita's living room (v3.4) ------------------------------------------------------------------
namespace {
// Window pane in screen coordinates (tools/room_lab/build_rooms.py WIN).
constexpr int kWinX0 = 270, kWinY0 = 104, kWinX1 = 364, kWinY1 = 188;
constexpr uint16_t kWinFrame = pa::rgb(214, 202, 184);
}  // namespace

backdrop::Id UiRenderer::roomVariant(const UiModel& m) const {
  if (m.night || m.dnd) return backdrop::Id::RoomNight;
  if (!m.timeValid) return backdrop::Id::RoomDay;
  const float h = m.hour + m.minute / 60.0f;
  if (h >= 7.0f && h < 18.0f) return backdrop::Id::RoomDay;
  return backdrop::Id::RoomEve;   // lamp on before bedtime and at dawn
}

bool UiRenderer::drawRoom(G* g, const UiModel& m, uint32_t now) {
  if (!sprite_) return false;
  const backdrop::Id id = roomVariant(m);
  const int offX = (int)lroundf(parX_ * 10), offY = (int)lroundf(parY_ * 8);
  if (!backdrop::blit(id, (uint16_t*)sprite_->getBuffer(), w_, h_, offX, offY)) return false;
  const float hr = m.timeValid ? m.hour + m.minute / 60.0f : 12.0f;
  const bool grey = c_.wx.valid && (c_.wx.sky == weather::Sky::Cloudy || c_.wx.sky == weather::Sky::Rain ||
                                    c_.wx.sky == weather::Sky::Fog || c_.wx.sky == weather::Sky::Storm);
  // Light on Pepita: the warm table lamp (day and evening), moonlight at night.
  (void)hr;
  (void)grey;
  if (id == backdrop::Id::RoomNight) {
    av::setLight(av::lightFor(0, true, false));
  } else {
    av::Light l;
    const bool eve = id == backdrop::Id::RoomEve;
    l.tr = 255, l.tg = eve ? 226 : 236, l.tb = eve ? 196 : 214;
    l.rr = 255, l.rg = eve ? 150 : 170, l.rb = eve ? 70 : 100;
    av::setLight(l);
  }
  return true;   // v3.6: no window in the room (the weather is in the status bar)
}

// The real sky of the moment through the window: time of day, sun or moon,
// clouds, rain, snow, fog, lightning, falling leaves in autumn.
void UiRenderer::drawWindow(G* g, const UiModel& m, int dx, int dy, uint32_t now) {
  const int x0 = kWinX0 + dx, y0 = kWinY0 + dy, w = kWinX1 - kWinX0 + 1, h = kWinY1 - kWinY0 + 1;
  const float hr = m.timeValid ? m.hour + m.minute / 60.0f : 12.0f;
  const bool night = m.night || hr < 6.0f || hr >= 21.0f;
  Rgb top{70, 130, 200}, hor{170, 205, 235};
  if (night) {
    top = {6, 10, 30};
    hor = {22, 30, 62};
  } else if (hr < 8.0f) {
    top = mix({40, 40, 90}, {70, 130, 200}, (hr - 6) / 2);
    hor = mix({250, 160, 120}, {170, 205, 235}, (hr - 6) / 2);
  } else if (hr >= 17.0f) {
    top = mix({70, 130, 200}, {40, 30, 90}, (hr - 17) / 4);
    hor = mix({170, 205, 235}, {250, 140, 80}, (hr - 17) / 2.5f);
  }
  const bool storm = c_.wx.valid && c_.wx.sky == weather::Sky::Storm;
  const bool rain = c_.wx.valid && (c_.wx.sky == weather::Sky::Rain || storm);
  const bool snow = c_.wx.valid && c_.wx.sky == weather::Sky::Snow;
  const bool fog = c_.wx.valid && c_.wx.sky == weather::Sky::Fog;
  const bool grey = c_.wx.valid && (c_.wx.sky == weather::Sky::Cloudy || rain || fog);
  if (grey) {
    top = mix(top, night ? Rgb{20, 22, 30} : Rgb{120, 128, 140}, 0.7f);
    hor = mix(hor, night ? Rgb{30, 32, 40} : Rgb{160, 165, 175}, 0.7f);
  }
  if (storm && now - a_.flashMs < 90) {
    top = {220, 220, 240};
    hor = {240, 240, 255};
  } else if (storm && (esp_random() % 300) == 0) {
    a_.flashMs = now;
  }
  for (int i = 0; i < h; ++i) {
    const Rgb c = mix(top, hor, (float)i / (h - 1));
    g->drawFastHLine(x0, y0 + i, w, rgb(c.r, c.g, c.b));
  }
  g->setClipRect(x0, y0, w, h);
  // distant rooftops
  static const uint8_t roofs[] = {22, 30, 18, 34, 26, 20, 28, 16, 24, 32};
  const uint16_t roofC = night ? rgb(14, 14, 26) : (grey ? rgb(90, 92, 104) : rgb(96, 110, 140));
  for (int i = 0; i < 10; ++i) {
    const int bx = x0 + i * w / 10, bh = roofs[i] / 2 + 6;
    g->fillRect(bx, y0 + h - bh, w / 10 + 1, bh, roofC);
    if (night && (i * 7 + 3) % 3 == 0) g->fillRect(bx + 3, y0 + h - bh + 4, 2, 3, rgb(255, 210, 120));
  }
  if (night) {
    for (int i = 0; i < 9; ++i) {
      const int sx = x0 + (i * 37 + 11) % w, sy = y0 + (i * 23 + 7) % (h - 30);
      const float tw = 0.5f + 0.5f * sinf(now / 600.0f + i * 1.9f);
      const uint8_t v = (uint8_t)(90 + tw * 140);
      if (!grey) g->drawPixel(sx, sy, rgb(v, v, v));
    }
    if (!grey) {
      g->fillCircle(x0 + w - 26, y0 + 24, 11, rgb(245, 238, 200));
      g->fillCircle(x0 + w - 21, y0 + 20, 10, rgb(top.r, top.g, top.b));   // crescent
    }
  } else if (!grey) {
    // sun along the window from 6:00 (left) to 20:00 (right)
    const float p = constrain((hr - 6.0f) / 14.0f, 0.0f, 1.0f);
    const int sx = x0 + 10 + (int)(p * (w - 20)), sy = y0 + h - 20 - (int)(sinf(p * kPi) * (h - 40));
    const bool warm = hr < 8.0f || hr > 17.5f;
    g->fillCircle(sx, sy, 15, warm ? rgb(255, 190, 120) : rgb(255, 245, 200));
    g->fillCircle(sx, sy, 10, warm ? rgb(255, 150, 60) : rgb(255, 230, 120));
  }
  if (grey) {
    for (int i = 0; i < 2; ++i) {
      const int span = w + 80;
      const int cxl = x0 - 40 + (int)((now / (90 + i * 40) + i * 60) % span);
      pa::drawCloud(g, cxl, y0 + 22 + i * 22, 44 + i * 10, night ? rgb(40, 42, 54) : rgb(200, 204, 214));
    }
  }
  if (rain) {
    for (int i = 0; i < 16; ++i) {
      const uint32_t hsh = (uint32_t)i * 2654435761u;
      const int x = x0 + (int)(hsh % (w + 10));
      const int y = y0 + (int)((now * (5 + (hsh >> 9) % 3) / 10 + (hsh >> 12)) % (h + 12)) - 12;
      g->drawLine(x, y, x - 2, y + 8, night ? rgb(90, 110, 160) : rgb(230, 240, 255));
    }
  } else if (snow) {
    for (int i = 0; i < 18; ++i) {
      const uint32_t hsh = (uint32_t)i * 2246822519u;
      const int x = x0 + (int)(hsh % w) + (int)(sinf(now / 1000.0f + i) * 4);
      const int y = y0 + (int)((now / (30 + (hsh >> 10) % 20) + (hsh >> 14)) % (h + 6)) - 3;
      g->fillCircle(x, y, 1 + (hsh >> 20) % 2, kWhite);
    }
  } else if (fog) {
    for (int i = 0; i < 4; ++i) g->fillRect(x0, y0 + 20 + i * 18, w, 6, rgb(190, 192, 200));
  } else if (m.timeValid && season(m.month, m.day) == 3) {   // autumn leaves blowing past
    static const uint16_t cols[] = {rgb(230, 120, 40), rgb(200, 70, 40), rgb(190, 150, 50)};
    for (int i = 0; i < 3; ++i) {
      const uint32_t hsh = (uint32_t)i * 2654435761u;
      const float t = now / 1000.0f;
      const int x = x0 + (int)((now / (40 + i * 13) + hsh % w) % (w + 20)) - 10;
      const int y = y0 + (int)((now / (55 + i * 9) + (hsh >> 12)) % (h + 20)) - 10 + (int)(sinf(t * 2 + i) * 6);
      pa::drawLeaf(g, x, y, 5, t * 3 + i, cols[i]);
    }
  }
  g->clearClipRect();
  // mullions
  g->fillRect(x0 + w / 2 - 2, y0, 4, h, kWinFrame);
  g->fillRect(x0, y0 + h / 2 - 2, w, 4, kWinFrame);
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
  kit::header(g, cx_, 92, pa::Icon::Moon, rgb(190, 180, 255), "Relax");
  const int sel = m.overlaySel % relax::kSoundCount;
  const bool same = (int)relax::sound() == sel;
  const bool on = same && relax::playing();
  g->drawCircle(cx_, cy_ - 40, 86, rgb(90, 70, 130));
  g->drawCircle(cx_, cy_ - 40, 87, rgb(60, 46, 90));
  drawRelaxVisual(g, sel, cx_, cy_ - 40, 80, on || (same && relax::fadingOut()), now, it);
  g->setFont(kFontMed);
  txt::drawCentered(g, relax::name((relax::Sound)sel, it), cx_, cy_ + 76, kWhite);
  const char* st;
  if (on) st = it ? "Ferma" : "Stop";
  else if (same && relax::fadingOut()) st = it ? "Sfuma piano..." : "Fading out...";
  else st = it ? "Ascolta" : "Listen";
  kit::pill(g, cx_, cy_ + 106, 130, 34, st, on ? rgb(110, 90, 200) : kit::kPinkBtn, on ? rgb(70, 54, 140) : kit::kPinkBtnLo);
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
  kit::chip(g, cx_ - 76, kRelaxChipY, 140, 38, a, tm ? kYellow : kit::kGlassEdge, tm ? kYellow : kDim);
  kit::chip(g, cx_ + 76, kRelaxChipY, 140, 38, "", kit::kGlassEdge, kDim);
  g->setFont(kFontSmallBold);
  txt::drawCentered(g, "Vol", cx_ + 42, kRelaxChipY + 6, kDim);
  for (int i = 0; i < 3; ++i) {
    g->fillCircle(cx_ + 78 + i * 16, kRelaxChipY, 5, i < relax::volume() ? kWhite : kFaint);
  }
  kit::arrows(g, cx_, cy_ - 40, 186, rgb(200, 180, 230));
  kit::dots(g, cx_, 426, relax::kSoundCount, sel, rgb(190, 180, 255));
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
