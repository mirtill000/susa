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
constexpr int kRelaxChipY = 420;   // v3.8: timer / volume chips under the play pill
constexpr int kRelaxPillY = 364;
constexpr int kAgendaY0 = 187;
constexpr int kAgendaRowH = 52;
constexpr int kAgendaTabY = 129;   // centre of the tab tiles
constexpr int kAgendaTabW = 66;
constexpr int kToolDX = 89, kToolY0 = 165, kToolY1 = 326, kToolR = 79;   // tools grid
constexpr int kSwBtnY = 361, kSwBtnDX = 115;                              // stopwatch buttons
constexpr int kSetY0 = 154, kSetRowH = 54, kSetRows = 5;                  // settings rows (v3.8)
constexpr int kTrickCount = 7, kTrickW = 84, kTrickH = 84;                // tricks: round buttons (v3.8)

// v3.8 mockup "Trucchi": round glass buttons, 4 on the first row, 3 below.
void trickPos(int i, int cx, int& x, int& y) {
  if (i < 4) {
    y = 196;
    x = cx + (int)((i - 1.5f) * 92);
  } else {
    y = 314;
    x = cx + (i - 5) * 96;
  }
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
      else if (abs(y - kRelaxPillY) < 30 && abs(x - cx_) < 70) r.hit = Hit::Center;
      else if (abs(y - kRelaxChipY) < 24 && abs(x - cx_) < 150) {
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
    pa::Pose pose;
    pose.eventHat = eventHat_;
    pa::drawSitting(g, cx_ - 32, 318, 2, now - a_.blinkStartMs < kBlinkMs ? pa::Eyes::Closed : pa::Eyes::Open,
                    pa::Mouth::Smile, m.accessory, false, pose);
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

// v3.8, mockup "Tutte le schermate": a cover ("Sala giochi", ball and bone,
// "Gioca"), then one card per game with the same layout.
void UiRenderer::drawArcade(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const int n = games::kGameCount;
  if (m.overlayCover) {
    drawRoom(g, m, now, true);
    kit::headTitle(g, cx_, 72, ic::Id::HdrGamepad, it ? "Sala giochi" : "Arcade");
    aa::shadow(296, 330, 70, 12, 170);
    ic::draw(ic::Id::BeachBall, 300, 250);
    aa::shadow(140, 352, 66, 9, 150);
    ic::draw(ic::Id::BoneBig, 136, 314);
    kit::pinkPill(g, cx_, 398, it ? "Gioca" : "Play", 56, 170);
    kit::sceneDots(cx_, 457, 3, 0);
    return;
  }
  const games::Kind k = (games::Kind)(m.overlaySel + 1);
  const uint8_t lvl = levelForXp(s.xp);
  const uint8_t need = games::unlockLevel(k);
  const bool locked = lvl < need;
  if (k == games::Kind::Dig) gameBg(g, (int)backdrop::Id::Meadow);
  else drawRoom(g, m, now, true);
  // header: icon + game name (Inter 34 when it fits, else 28)
  const ic::Id hic = k == games::Kind::Simon ? ic::Id::HdrTrophy : (k == games::Kind::Dig ? ic::Id::HdrBone : ic::Id::HdrGamepad);
  g->setFont(kFHead);
  const char* name = games::name(k, it);
  kit::headTitle(g, cx_, 72, hic, name, txt::width(g, name) + ic::width(hic) + 14 > 330 ? kFTitle : kFHead);
  // illustration
  const int iy = 222;
  if (k == games::Kind::Simon) {
    ic::draw(ic::Id::MemoryCards, cx_, iy + 4);
  } else if (k == games::Kind::Dig) {
    ic::draw(ic::Id::BoneB, cx_ - 92, iy - 30);
    ic::draw(ic::Id::BoneA, cx_ + 20, iy + 40);
    ic::draw(ic::Id::BoneC, cx_ + 108, iy - 14);
    ic::draw(ic::Id::BoneB, cx_ - 40, iy + 96);
  } else {
    aa::shadow(cx_, iy + 92, 80, 10, 150);
    aa::disc(cx_, iy, 86, aa::rgb(96, 62, 120), aa::rgb(44, 26, 60), 235);
    aa::ring(cx_, iy, 86, 2.2f, aa::rgb(200, 150, 240), 200);
    drawGameIcon(g, (int)k, cx_, iy, 96, locked);
  }
  // record / lock line
  char l[48];
  g->setFont(kFSmallB);
  if (locked) {
    snprintf(l, sizeof(l), it ? "Si sblocca al Lv.%u" : "Unlocks at Lv.%u", need);
  } else if (!m.imu && games::needsMotion(k)) {
    strlcpy(l, it ? "Serve il sensore di movimento" : "Needs the motion sensor", sizeof(l));
  } else {
    const int best = games::best(k);
    if (!best) strlcpy(l, it ? "Nessun record ancora" : "No record yet", sizeof(l));
    else if (games::lowerIsBetter(k)) snprintf(l, sizeof(l), "Record: %d ms", best);
    else snprintf(l, sizeof(l), "Record: %d", best);
  }
  const int lw = txt::width(g, l) + 34;
  shade(cx_ - lw / 2, 326, lw, 30, 15, 120);
  txt::drawCentered(g, l, cx_, 347, locked ? rgb(200, 196, 210) : kWhite);
  if (locked) {
    ic::draw(ic::Id::Lock, cx_, 398);
  } else {
    kit::pinkPill(g, cx_, 398, k == games::Kind::Simon ? (it ? "Inizia" : "Start") : (it ? "Gioca" : "Play"), 56, 170);
  }
  kit::arrows(g, cx_, iy, 200, rgb(230, 220, 240));
  kit::sceneDots(cx_, 457, 3, m.overlaySel * 3 / n);
}

void UiRenderer::drawShop(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const progress::State pg = progress::get();
  if (m.overlayCover) {   // v3.8 mockup: pink paw, the little shop, "Entra"
    drawRoom(g, m, now, true);
    ic::draw(ic::Id::PawBig, cx_, 62);
    aa::shadow(cx_, 330, 160, 14, 170);
    ic::draw(ic::Id::ShopFront, cx_, 208);
    kit::pinkPill(g, cx_, 398, it ? "Entra" : "Enter", 56, 170);
    kit::sceneDots(cx_, 457, 3, 0);
    return;
  }
  kit::headTitle(g, cx_, 72, ic::Id::Bag, it ? "Negozio" : "Shop");
  char l[48];
  snprintf(l, sizeof(l), "%lu", (unsigned long)pg.coins);
  g->setFont(kFSmallB);
  const int cw = txt::width(g, l) + 50;
  aa::rrect(cx_ - cw / 2, 88, cw, 30, 15, aa::rgb(40, 34, 22), aa::rgb(26, 22, 14));
  aa::rrectStroke(cx_ - cw / 2, 88, cw, 30, 15, 1.8f, aa::rgb(200, 160, 60));
  ic::draw(ic::Id::Coin, cx_ - cw / 2 + 19, 103);
  txt::draw(g, l, cx_ - cw / 2 + 36, 109, rgb(250, 214, 72));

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
  g->setFont(kFBig);
  txt::drawCentered(g, it ? item.it : item.en, cx_, cy_ + 92, kWhite);
  const int pillY = 398;
  g->setFont(kFSmallB);
  if (!owned) {
    snprintf(l, sizeof(l), "%u", item.price);
    const int pw = txt::width(g, l);
    const bool afford = pg.coins >= item.price;
    ic::draw(ic::Id::Coin, cx_ - pw / 2 - 12, cy_ + 113);
    txt::draw(g, l, cx_ - pw / 2 + 8, cy_ + 119, afford ? rgb(250, 214, 72) : kRed);
    if (afford) kit::pinkPill(g, cx_, pillY, it ? "Compra" : "Buy", 54, 170);
    else ic::draw(ic::Id::Lock, cx_, pillY);
  } else if (item.wear) {
    const bool worn = settings::get().accessory == item.wear;
    txt::drawCentered(g, worn ? (it ? "Indossato" : "Wearing it") : (it ? "Tuo!" : "Yours!"), cx_, cy_ + 119,
                      worn ? kGreen : kWhite);
    kit::pinkPill(g, cx_, pillY, worn ? (it ? "Togli" : "Take off") : (it ? "Indossa" : "Wear"), 54, 170);
  } else {
    const bool on = progress::decorActive(i);
    txt::drawCentered(g, on ? (it ? "In casa" : "At home") : (it ? "In soffitta" : "In the attic"), cx_, cy_ + 119,
                      on ? kGreen : kWhite);
    kit::pinkPill(g, cx_, pillY, on ? (it ? "Togli" : "Remove") : (it ? "Metti" : "Place"), 54, 170);
  }
  kit::arrows(g, cx_, cy_ - 10, 200, rgb(230, 220, 240));
  kit::sceneDots(cx_, 457, 3, i * 3 / max(1, progress::shopCount()));
}

// v3.8, mockup "Attività di oggi": title and four glass rows with yellow
// checkboxes (the three daily challenges + the bonus for all three).
void UiRenderer::drawChallenges(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const progress::State pg = progress::get();
  g->fillScreen(kBlack);
  g->setFont(kFHead);
  txt::drawCentered(g, it ? "Attività di oggi" : "Today's activities", cx_, 86, kWhite);
  for (int i = 0; i < 4; ++i) {
    const int y = 144 + i * 72;
    const int half = min(192, kit::chord(226, cy_, y + 28) - 10);
    aa::rrect(cx_ - half, y, 2 * half, 56, 18, aa::rgb(46, 42, 52), aa::rgb(34, 31, 40));
    aa::rrectStroke(cx_ - half, y, 2 * half, 56, 18, 1.2f, aa::rgb(70, 66, 78));
    char t[64], shown[64];
    bool done;
    if (i < 3) {
      const progress::Challenge& c = pg.ch[i];
      progress::challengeText(c, it, t, sizeof(t));
      done = c.done;
    } else {
      strlcpy(t, it ? "Tutte e 3: bonus!" : "All 3: bonus!", sizeof(t));
      done = pg.allDone;
    }
    ic::draw(done ? ic::Id::CheckOn : ic::Id::CheckOff, cx_ - half + 34, y + 28);
    g->setFont(kFBig);
    fit(g, t, shown, sizeof(shown), 2 * half - (i < 3 && !done ? 120 : 76));
    txt::draw(g, shown, cx_ - half + 64, y + 36, kWhite);
    if (i < 3 && !done) {   // little progress counter at the right
      const progress::Challenge& c = pg.ch[i];
      char p[12];
      if (c.type == progress::Metric::Steps) snprintf(p, sizeof(p), "%u", (unsigned)min(c.progress, c.target) * 100);
      else snprintf(p, sizeof(p), "%u/%u", min(c.progress, c.target), c.target);
      g->setFont(kFTiny);
      txt::draw(g, p, cx_ + half - 18 - txt::width(g, p), y + 34, kDim);
    }
  }
  kit::sceneDots(cx_, 448, 3, 0);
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
// v3.8 scene chrome as in the mockup "Tutte le schermate": care scenes get a
// big icon + title on top, the pink action pill and three dots; tricks keep the
// status bar and show "mic + name" at the bottom.
void UiRenderer::drawSceneHeader(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const bool bubble = now - a_.replyShownMs < kReplyFreshMs && a_.replySeq != 0;
  if (s.activity == Activity::Trick) {
    g->setFont(kFHead);
    const char* name = trickLabel(s.trick, it);
    const int tw = txt::width(g, name), iw = ic::width(ic::Id::MicPink);
    const int x0 = cx_ - (tw + iw + 12) / 2;
    ic::draw(ic::Id::MicPink, x0 + iw / 2, 425);
    txt::draw(g, name, x0 + iw + 12, 437, kWhite);
    return;
  }
  ic::Id icon = ic::Id::HdrPaw;
  const char* title = "";
  const char* action = nullptr;   // pill text; "" = play triangle, nullptr = no pill
  char buf[32];
  switch (s.activity) {
    case Activity::Eat: icon = ic::Id::HdrBowl; title = it ? "Mangia" : "Eat";
      action = it ? "Dai da mangiare" : "Feed her"; break;
    case Activity::Play: icon = ic::Id::HdrBall; title = it ? "Gioca" : "Play"; action = ""; break;
    case Activity::Walk: icon = ic::Id::HdrPaw; title = it ? "Passeggiata" : "Walk"; action = it ? "Parti" : "Go"; break;
    case Activity::Bath: icon = ic::Id::HdrDrop; title = it ? "Bagnetto" : "Bath";
      snprintf(buf, sizeof(buf), it ? "Lava %s" : "Wash %s", m.petName);
      action = buf; break;
    case Activity::Vet: icon = ic::Id::HdrMedic; title = it ? "Veterinario" : "Vet"; action = it ? "Visita" : "Check-up"; break;
    case Activity::Welcome: icon = ic::Id::HdrHouse; title = it ? "Bentornato" : "Welcome back"; break;
    case Activity::Gift: icon = ic::Id::HdrGift; title = it ? "Regalo" : "Gift"; break;
    default: return;
  }
  if (!bubble) kit::headTitle(g, cx_, 72, icon, title);
  if (action) kit::pinkPill(g, cx_, 398, action[0] ? action : nullptr, 58, action[0] ? 150 : 200);
  kit::sceneDots(cx_, 457, 3, 0);
}

// "Level Up!" celebration: rays, arched title, Pepita, ribbon with the level.
// v3.8, mockup "Progressi": level, XP bar, XP numbers.
void UiRenderer::drawProgress(G* g, const PetState& s, const UiModel& m) {
  const bool it = m.italian;
  g->fillScreen(kBlack);
  kit::headTitle(g, cx_, 78, ic::Id::HdrBars, it ? "Progressi" : "Progress");
  const uint8_t lvl = levelForXp(s.xp);
  char t[32];
  snprintf(t, sizeof(t), "Lv.%u", lvl);
  g->setFont(kFLv);
  txt::drawCentered(g, t, cx_, 200, rgb(250, 214, 72));
  const uint32_t a = xpForLevel(lvl), b = xpForLevel(lvl + 1);
  const float f = min(1.0f, (float)(s.xp - a) / max<uint32_t>(1, b - a));
  aa::rrect(58, 244, 350, 28, 14, aa::rgb(70, 68, 76), aa::rgb(56, 54, 62));
  if (f > 0) aa::rrect(58, 244, max(28.0f, 350 * f), 28, 14, aa::rgb(255, 176, 204), aa::rgb(240, 110, 156));
  snprintf(t, sizeof(t), "%lu / %lu XP", (unsigned long)(s.xp - a), (unsigned long)(b - a));
  g->setFont(kFHead);
  txt::drawCentered(g, t, cx_, 322, kWhite);
}

// v3.8, mockup "Level Up!": arched serif title, Pepita in a warm glow,
// confetti, pink ribbon with the new level.
void UiRenderer::drawLevelUp(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  g->fillScreen(rgb(20, 12, 10));
  const uint32_t age = now - a_.levelUpMs;
  av::glow(cx_, 230, 190, 255, 170, 80, 150);
  av::glow(cx_, 230, 110, 255, 200, 120, 90);
  // confetti: short tilted dashes and little stars, fixed layout like the mockup
  static const int16_t kC[][4] = {{88, 150, 30, 0}, {70, 214, -20, 1}, {104, 270, 60, 2}, {64, 300, 10, 0}, {120, 120, -40, 1},
                                  {378, 140, -30, 0}, {398, 206, 20, 1}, {360, 262, -60, 2}, {404, 296, 40, 0},
                                  {344, 112, 50, 1}, {150, 330, 30, 2}, {318, 330, -30, 1}};
  static const uint32_t kCol[3] = {aa::rgb(255, 214, 70), aa::rgb(255, 120, 170), aa::rgb(110, 220, 210)};
  for (auto& c : kC) {
    const float a = c[2] * kPi / 180;
    aa::line(c[0] - sinf(a) * 9, c[1] - cosf(a) * 9, c[0] + sinf(a) * 9, c[1] + cosf(a) * 9, 5, kCol[c[3]]);
  }
  ic::draw(ic::Id::Sparkle, 96, 180);
  ic::draw(ic::Id::SparkleSmall, 380, 176);
  // Pepita, happy
  pa::Pose pose;
  pose.eventHat = eventHat_;
  const int sc = 8, size = 32 * sc;
  if (m.pixelArt || !rnd::draw("levelup"))   // v3.9: Pepita of the mockup, at its place
    pa::drawSitting(g, cx_ - size / 2, 104, sc, pa::Eyes::Happy, pa::Mouth::Tongue, m.accessory,
                    stageForLevel(levelForXp(s.xp)) == Stage::Champion, pose);
  // arched "Level Up!"
  const char* t = "Level Up!";
  g->setFont(kFSerifBig);
  const int n = strlen(t);
  int total = 0, wch[12];
  for (int i = 0; i < n; ++i) {
    char c[2] = {t[i], 0};
    wch[i] = txt::width(g, c) + (t[i] == ' ' ? 4 : 1);
    total += wch[i];
  }
  const float R = 230.0f;
  float x = -total / 2.0f;
  for (int i = 0; i < n; ++i) {
    char c[2] = {t[i], 0};
    const float mid = x + wch[i] / 2.0f;
    const float a = mid / R;
    const int px = cx_ + (int)(sinf(a) * R) - wch[i] / 2;
    const int py = 104 + (int)((1 - cosf(a)) * R);
    for (int dx = -2; dx <= 2; ++dx)
      for (int dy = -2; dy <= 3; ++dy)
        if (dx || dy) txt::draw(g, c, px + dx, py + dy, rgb(70, 36, 10));
    txt::draw(g, c, px, py, rgb(255, 236, 184));
    x += wch[i];
  }
  // ribbon with the level
  ic::draw(ic::Id::Ribbon, cx_, 384);
  char lv[12];
  snprintf(lv, sizeof(lv), "Lv.%u", levelForXp(s.xp));
  g->setFont(kFHead);
  txt::drawCentered(g, lv, cx_ + 1, 392, rgb(150, 40, 80));
  txt::drawCentered(g, lv, cx_, 390, kWhite);
  kit::sceneDots(cx_, 457, 3, 0);
  (void)age;
}

// Weather page: city, big icon and temperature over a skyline at the time of day.
// v3.8, mockup "Meteo & contesto": status bar, city, sun + big temperature,
// the Duomo in the evening light, the sky in words.
void UiRenderer::drawWeather(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  const float hr = m.timeValid ? m.hour + m.minute / 60.0f : 12.0f;
  const bool night = m.night || hr < 6.0f || hr >= 21.0f;
  const bool grey = c_.wx.valid && c_.wx.sky != weather::Sky::Clear && c_.wx.sky != weather::Sky::Unknown;
  // painted sky: deep blue -> violet -> warm horizon (sunset palette of the mockup)
  Rgb top{26, 22, 64}, mid{110, 70, 130}, hor{250, 150, 100};
  if (night) { top = {4, 6, 22}; mid = {20, 20, 52}; hor = {50, 40, 80}; }
  else if (hr >= 8.0f && hr < 17.0f) { top = {40, 90, 170}; mid = {110, 160, 220}; hor = {230, 200, 170}; }
  if (grey) {
    const Rgb gt = night ? Rgb{14, 16, 24} : Rgb{60, 64, 80}, gh = night ? Rgb{30, 32, 40} : Rgb{150, 150, 160};
    top = mix(top, gt, 0.6f); mid = mix(mid, gt, 0.5f); hor = mix(hor, gh, 0.6f);
  }
  for (int y = 0; y < 340; y += 2) {
    const float t = y / 340.0f;
    const Rgb c = t < 0.55f ? mix(top, mid, t / 0.55f) : mix(mid, hor, (t - 0.55f) / 0.45f);
    g->fillRect(0, y, w_, 2, rgb(c.r, c.g, c.b));
  }
  if (!night && !grey) av::glow(cx_, 330, 200, 255, 170, 90, 120);
  if (night && !grey) {
    for (int i = 0; i < 18; ++i) {
      const uint8_t v = (uint8_t)(120 + (i * 37) % 120);
      g->drawPixel(40 + (i * 97) % 390, 70 + (i * 53) % 200, rgb(v, v, v));
    }
  }
  // piazza: dark, fading to black
  for (int y = 340; y < h_; y += 2) {
    const float t = (float)(y - 340) / (h_ - 340);
    g->fillRect(0, y, w_, 2, kit::mix(rgb(54, 34, 44), kBlack, min(1.0f, t * 1.3f)));
  }
  // low skyline either side of the cathedral, a few lit windows
  static const uint8_t kH[12] = {44, 30, 52, 36, 24, 40, 34, 48, 26, 42, 30, 50};
  const uint16_t bc = night ? rgb(16, 12, 28) : rgb(70, 42, 58);
  for (int i = 0; i < 12; ++i) {
    const int x = (i < 6 ? 0 : 340) + (i % 6) * 22, hb = kH[i];
    g->fillRect(x, 342 - hb, 21, hb, bc);
    for (int wy = 346 - hb; wy < 334; wy += 9)
      for (int wx = x + 4; wx < x + 18; wx += 7)
        if (((wx * 7 + wy * 13 + i) % 5) < 2) g->fillRect(wx, wy, 3, 4, rgb(255, 206, 120));
  }
  ic::draw(ic::Id::Duomo, cx_, 258);
  for (int i = 0; i < 7; ++i) av::glow(70 + i * 54, 350, 10, 255, 190, 110, 90);   // piazza lamps
  if (c_.wx.valid && (c_.wx.sky == weather::Sky::Rain || c_.wx.sky == weather::Sky::Storm ||
                      c_.wx.sky == weather::Sky::Snow)) {
    drawWeatherFx(g, m, now);
  }
  drawStatusBar(g, m, 58);
  const char* city = c_.wx.city[0] ? c_.wx.city : (it ? "Meteo" : "Weather");
  g->setFont(kFTitle);
  txt::drawCentered(g, city, cx_ + 1, 106, kBlack);
  txt::drawCentered(g, city, cx_, 104, kWhite);
  if (!c_.wx.valid) {
    g->setFont(kFSmallB);
    txt::drawCentered(g, it ? "Meteo non disponibile" : "No weather yet", cx_, 160, kWhite);
    g->setFont(kFSmall);
    txt::wrap(g, it ? "Imposta la città nel pannello web e collega il Wi-Fi" : "Set your city in the web panel and connect Wi-Fi",
              cx_, cy_, 190, 400, 22, 2, rgb(230, 230, 240), 9999, true, 300);
    return;
  }
  char t[12];
  snprintf(t, sizeof(t), "%d°", (int)lroundf(c_.wx.temp));
  g->setFont(kFLv);
  const bool hasDeg = false;
  (void)hasDeg;
  // "18" in the big font, the degree sign drawn as a ring
  char num[8];
  snprintf(num, sizeof(num), "%d", (int)lroundf(c_.wx.temp));
  const int tw = txt::width(g, num) + 16;
  const int x0 = cx_ - (tw + 66) / 2;
  const bool clear = c_.wx.sky == weather::Sky::Clear;
  if (clear && !night) ic::draw(ic::Id::SunBig, x0 + 26, 156);
  else if (clear) ic::draw(ic::Id::MoonSmall, x0 + 26, 156);
  else pa::drawIcon(g, skyIcon(c_.wx.sky, !night), x0 + 26, 156, 48, skyIconColor(c_.wx.sky));
  txt::draw(g, num, x0 + 66, 176, kWhite);
  aa::ring(x0 + 66 + tw - 8, 140, 6, 3, aa::rgb(255, 255, 255));
  char sky[32];
  if (c_.wx.sky == weather::Sky::Clear) strlcpy(sky, it ? "Cielo sereno" : "Clear sky", sizeof(sky));
  else strlcpy(sky, weather::skyName(c_.wx.sky, it), sizeof(sky));
  g->setFont(kFTitle);
  txt::drawCentered(g, sky, cx_, 404, kWhite);
}

// v3.8, mockup "Impostazioni": status bar, gear + title, glass rows with
// line icons, purple toggle for audio, chevrons.
void UiRenderer::drawSettings(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  g->fillScreen(kBlack);
  drawStatusBar(g, m, 58);
  kit::headTitle(g, cx_, 124, ic::Id::GearSmall, it ? "Impostazioni" : "Settings", kFTitle);
  static const char* const kBright[2][3] = {{"Bassa", "Media", "Alta"}, {"Low", "Medium", "High"}};
  static const char* const kLang[3] = {"IT", "EN", "IT+EN"};
  struct Row {
    ic::Id icon;
    const char* label;
  } rows[kSetRows] = {{ic::Id::Speaker, "Audio"},
                      {ic::Id::Bright, it ? "Luminosità" : "Brightness"},
                      {ic::Id::Wifi, "Wi-Fi"},
                      {ic::Id::Globe, it ? "Lingua" : "Language"},
                      {ic::Id::Info, "Info"}};
  auto chevron = [&](float x, float y) {
    aa::line(x - 4, y - 7, x + 3, y, 2.6f, aa::rgb(230, 228, 236));
    aa::line(x + 3, y, x - 4, y + 7, 2.6f, aa::rgb(230, 228, 236));
  };
  for (int i = 0; i < kSetRows; ++i) {
    const int y = kSetY0 + i * kSetRowH;
    const int h = kSetRowH - 10;
    const int half = min(188, kit::chord(228, cy_, y + h / 2 + (i > 2 ? h / 2 : -h / 2)) - 8);
    aa::rrect(cx_ - half, y, 2 * half, h, h / 2.0f, aa::rgb(48, 44, 56), aa::rgb(34, 32, 42));
    aa::rrectStroke(cx_ - half, y, 2 * half, h, h / 2.0f, 1.2f, aa::rgb(78, 74, 88));
    const int mid = y + h / 2;
    ic::draw(rows[i].icon, cx_ - half + 28, mid);
    g->setFont(kFBody);
    txt::draw(g, rows[i].label, cx_ - half + 54, mid + 7, kWhite);
    const int rx = cx_ + half - 22;
    char v[40];
    switch (i) {
      case 0: {   // purple toggle
        const bool onA = !m.muted;
        aa::rrect(rx - 40, mid - 13, 48, 26, 13, onA ? aa::rgb(150, 120, 240) : aa::rgb(80, 78, 88),
                  onA ? aa::rgb(120, 90, 220) : aa::rgb(66, 64, 74));
        aa::disc(onA ? rx - 3 : rx - 27, mid, 10, aa::rgb(255, 255, 255), aa::rgb(230, 230, 236));
        break;
      }
      case 1:
        g->setFont(kFTiny);
        txt::draw(g, kBright[it ? 0 : 1][min<int>(2, m.brightLevel)], rx - 6 - txt::width(g, kBright[it ? 0 : 1][min<int>(2, m.brightLevel)]),
                  mid + 5, kDim);
        chevron(rx + 4, mid);
        break;
      case 2:
        g->setFont(kFTiny);
        if (m.wifiOn) {
          char t[48];
          if (m.wifiKnown > 1) snprintf(t, sizeof(t), "%s +%u", m.wifiSsid, (unsigned)(m.wifiKnown - 1));
          else strlcpy(t, m.wifiSsid, sizeof(t));
          fit(g, t, v, sizeof(v), half - 60);
        } else if (m.wifiKnown > 1) {
          char t[32];
          snprintf(t, sizeof(t), it ? "%u reti salvate" : "%u saved", (unsigned)m.wifiKnown);
          fit(g, t, v, sizeof(v), half - 60);
        } else {
          fit(g, it ? "non connesso" : "offline", v, sizeof(v), half - 60);
        }
        txt::draw(g, v, rx - 8 - txt::width(g, v), mid + 5, m.wifiOn ? kDim : kRed);
        chevron(rx + 4, mid);
        break;
      case 3:
        g->setFont(kFSmallB);
        txt::draw(g, kLang[min<int>(2, m.langMode)], rx - 8 - txt::width(g, kLang[min<int>(2, m.langMode)]), mid + 6, kWhite);
        chevron(rx + 4, mid);
        break;
      default:
        snprintf(v, sizeof(v), "v%s", FW_VERSION);
        g->setFont(kFTiny);
        txt::draw(g, v, rx - 8 - txt::width(g, v), mid + 5, kDim);
        chevron(rx + 4, mid);
        break;
    }
  }
  (void)now;
}

// v3.8, mockup "Trucchi": status bar, title, round glass buttons with white
// icons (the last one done glows yellow), hint to say them out loud.
void UiRenderer::drawTricks(G* g, const PetState& s, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  drawRoom(g, m, now, true);
  shade(0, 0, w_, h_, 0, 150);
  drawStatusBar(g, m, 58);
  g->setFont(kFHead);
  txt::drawCentered(g, it ? "Trucchi" : "Tricks", cx_, 128, kWhite);
  static const ic::Id kIc[kTrickCount] = {ic::Id::TrkSit, ic::Id::TrkPaw, ic::Id::TrkRoll, ic::Id::TrkJump,
                                          ic::Id::TrkBark, ic::Id::TrkSpin, ic::Id::TrkDead};
  const int last = s.trick >= 1 && s.trick <= kTrickCount ? s.trick - 1 : 1;
  for (int i = 0; i < kTrickCount; ++i) {
    int bx, by;
    trickPos(i, cx_, bx, by);
    const float r = kTrickW / 2.0f;
    if (i == last) {
      aa::disc(bx, by, r + 6, aa::rgb(255, 210, 80), aa::rgb(255, 180, 40), 60);
      aa::disc(bx, by, r, aa::rgb(62, 52, 40), aa::rgb(40, 34, 28), 235);
      aa::ring(bx, by, r, 3.0f, aa::rgb(255, 214, 80));
    } else {
      aa::disc(bx, by, r, aa::rgb(66, 60, 74), aa::rgb(40, 36, 46), 225);
      aa::ring(bx, by, r, 1.6f, aa::rgb(130, 124, 140), 200);
    }
    ic::draw(kIc[i], bx, by);
    g->setFont(kFTiny);
    txt::drawCentered(g, trickLabel(i + 1, it), bx, by + (int)r + 18, rgb(220, 216, 228));
  }
  ic::draw(ic::Id::MicPink, cx_ - 92, 400);
  g->setFont(kFSmall);
  txt::draw(g, it ? "o tieni premuto A" : "or hold A", cx_ - 70, 406, rgb(220, 216, 228));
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

bool UiRenderer::drawRoom(G* g, const UiModel& m, uint32_t now, bool bare) {
  if (!sprite_) return false;
  const backdrop::Id id = bare && !m.night && !m.dnd ? backdrop::Id::RoomScene : roomVariant(m);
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
    const bool eve = id == backdrop::Id::RoomEve || id == backdrop::Id::RoomScene;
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
  g->setFont(kFBig);
  const int tw = txt::width(g, t);
  const int x0 = cx - (tw + 34) / 2 + 4;
  const bool clear = c_.wx.sky == weather::Sky::Clear || c_.wx.sky == weather::Sky::Unknown;
  if (clear) ic::draw(c_.wx.isDay ? ic::Id::SunSmall : ic::Id::MoonSmall, x0 + 13, baseline - 8);
  else ic::draw(ic::Id::CloudSmall, x0 + 13, baseline - 8);
  txt::draw(g, t, x0 + 34, baseline, kWhite);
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

// v3.8, mockup "Relax": title, round picture of the sound, name, play pill.
void UiRenderer::drawRelax(G* g, const UiModel& m, uint32_t now) {
  const bool it = m.italian;
  g->fillScreen(kBlack);
  kit::headTitle(g, cx_, 72, ic::Id::MoonSmall, "Relax");
  const int sel = m.overlaySel % relax::kSoundCount;
  const bool same = (int)relax::sound() == sel;
  const bool on = same && relax::playing();
  const int dy = 196;
  const bool live = on || (same && relax::fadingOut());
  if (sel == (int)relax::Sound::Breath && !live) {
    // mockup "Relax": sunset over the sea in the round picture
    const int r = 86, hz = dy + 16;
    for (int y = dy - r; y <= dy + r; ++y) {
      const int half = (int)sqrtf((float)(r * r - (y - dy) * (y - dy)));
      Rgb c;
      if (y < hz) {
        const float t = (float)(y - (dy - r)) / (hz - (dy - r));
        c = t < 0.6f ? mix(Rgb{58, 52, 128}, Rgb{196, 110, 150}, t / 0.6f) : mix(Rgb{196, 110, 150}, Rgb{255, 170, 100}, (t - 0.6f) / 0.4f);
      } else {
        c = mix(Rgb{60, 56, 110}, Rgb{16, 18, 44}, (float)(y - hz) / (dy + r - hz));
      }
      g->drawFastHLine(cx_ - half, y, 2 * half + 1, rgb(c.r, c.g, c.b));
    }
    av::glow(cx_, hz, 70, 255, 190, 110, 130);
    aa::disc(cx_, hz, 30, aa::rgb(255, 236, 140), aa::rgb(255, 170, 70));
    for (int y = hz; y <= dy + r; ++y) {   // the sea covers the lower half of the sun
      const int half = (int)sqrtf((float)(r * r - (y - dy) * (y - dy)));
      const Rgb c = mix(Rgb{60, 56, 110}, Rgb{16, 18, 44}, (float)(y - hz) / (dy + r - hz));
      g->drawFastHLine(cx_ - half, y, 2 * half + 1, rgb(c.r, c.g, c.b));
    }
    for (int i = 0; i < 6; ++i) {   // reflection
      const float w = 54 - i * 8, y = hz + 5 + i * 7;
      aa::line(cx_ - w / 2, y, cx_ + w / 2, y, 2.6f, aa::rgb(255, 190, 110), (uint8_t)(230 - i * 30));
    }
  } else {
    drawRelaxVisual(g, sel, cx_, dy, 86, live, now, it);
  }
  aa::ring(cx_, dy, 87, 2.0f, aa::rgb(120, 100, 150), 200);
  g->setFont(kFBig);
  char l1[48], l2[48];
  const int nl = kit::split2(g, relax::name((relax::Sound)sel, it), l1, l2, sizeof(l1), 300);
  txt::drawCentered(g, l1, cx_, nl == 2 ? 312 : 322, kWhite);
  if (nl == 2) txt::drawCentered(g, l2, cx_, 338, kWhite);
  if (on) {   // pink pill with pause bars / play triangle
    const int w = 110, h = 46;
    aa::rrect(cx_ - w / 2, kRelaxPillY - h / 2, w, h, h / 2, aa::rgb(238, 132, 166), aa::rgb(196, 76, 116));
    aa::rrect(cx_ - 11, kRelaxPillY - 12, 8, 24, 2, aa::rgb(255, 255, 255), aa::rgb(255, 255, 255));
    aa::rrect(cx_ + 3, kRelaxPillY - 12, 8, 24, 2, aa::rgb(255, 255, 255), aa::rgb(255, 255, 255));
  } else {
    kit::pinkPill(g, cx_, kRelaxPillY, nullptr, 46, 110);
  }
  // chips: sleep timer and volume
  char a[32];
  const uint16_t tm = relax::timerMin();
  if (!tm) strlcpy(a, it ? "Timer: no" : "Timer: off", sizeof(a));
  else if (relax::playing()) {
    const uint32_t r = relax::remainingS(now);
    snprintf(a, sizeof(a), "%u:%02u", (unsigned)(r / 60), (unsigned)(r % 60));
  } else snprintf(a, sizeof(a), "%u min", tm);
  for (int k = 0; k < 2; ++k) {
    const float x = cx_ + (k ? 8 : -118);
    aa::rrect(x, kRelaxChipY - 16, 110, 32, 16, aa::rgb(44, 40, 52), aa::rgb(32, 30, 40));
    aa::rrectStroke(x, kRelaxChipY - 16, 110, 32, 16, 1.2f, k == 0 && tm ? aa::rgb(242, 204, 64) : aa::rgb(76, 72, 86));
  }
  g->setFont(kFTiny);
  txt::drawCentered(g, a, cx_ - 63, kRelaxChipY + 5, tm ? rgb(250, 214, 72) : kDim);
  txt::draw(g, "Vol", cx_ + 24, kRelaxChipY + 5, kDim);
  for (int i = 0; i < 3; ++i)
    aa::disc(cx_ + 72 + i * 14, kRelaxChipY, 4.5f, i < relax::volume() ? aa::rgb(255, 255, 255) : aa::rgb(80, 78, 88),
             i < relax::volume() ? aa::rgb(230, 230, 236) : aa::rgb(70, 68, 78));
  kit::arrows(g, cx_, dy, 196, rgb(230, 220, 240));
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
