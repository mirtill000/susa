// -----------------------------------------------------------------------------
//  companion.cpp
// -----------------------------------------------------------------------------
#include "companion.h"

#include <M5Unified.h>

#include "assistant.h"
#include "audio_sfx.h"
#include "calendar.h"
#include "clock_service.h"
#include "config.h"
#include "progress.h"
#include "settings.h"
#include "tools.h"

namespace companion {
namespace {

constexpr uint32_t kNeedCooldownMs = 40UL * 60UL * 1000UL;   // same ask at most every 40 min
constexpr uint32_t kAskGapMs = 8UL * 60UL * 1000UL;          // any two asks >= 8 min apart
constexpr uint32_t kWalkEveryMin = 4 * 60;                   // walk wish after 4 h

bool gNight = false;
bool gEvening = false;
bool gNightKnown = false;
bool gBedtimeSaid = false;
uint32_t gLastTickMs = 0;
uint32_t gLastReminderMs = 0;
uint8_t gReminderIdx = 0;
uint32_t gLastAskMs = 0;
uint32_t gLastNeedMs[(int)Wish::Count] = {0};
int gLastYday = -1;
uint32_t gLastActiveMs = 0;
constexpr uint32_t kWelcomeAfterMs = 4UL * 3600UL * 1000UL;

Pomo gPomo = Pomo::Off;
uint32_t gPomoEndMs = 0;
uint32_t gPomoTotalS = 0;
uint8_t gPomoDone = 0;

struct Line {
  const char* it;
  const char* en;
};
const Line kReminders[] = {
    {"%s ti ricorda: bevi un bicchiere d'acqua!", "%s says: have a glass of water!"},
    {"%s dice: alzati e sgranchisciti!", "%s says: stand up and stretch!"},
    {"%s: respira, rilassa le spalle :)", "%s: breathe, relax your shoulders :)"},
    {"%s ti ricorda: riposa gli occhi!", "%s says: rest your eyes a bit!"},
};

bool italian(const Settings& st) { return st.language != "en"; }

void say(NoticeKind kind, Wish wish, const Settings& st, const char* it, const char* en) {
  char buf[PET_NOTICE_BYTES];
  snprintf(buf, sizeof(buf), italian(st) ? it : en, st.petName.c_str());
  gPet.notify(kind, wish, buf);
  sfx::play(sfx::Id::Notify);
}

bool canAsk(uint32_t now, Wish w) {
  if (gLastAskMs && now - gLastAskMs < kAskGapMs) return false;
  const uint32_t last = gLastNeedMs[(int)w];
  return last == 0 || now - last > kNeedCooldownMs;
}

void ask(uint32_t now, Wish w, const Settings& st) {
  gLastAskMs = now;
  gLastNeedMs[(int)w] = now;
  switch (w) {
    case Wish::Walk: say(NoticeKind::Ask, w, st, "Passeggiata?", "Walk time?"); break;
    case Wish::Play: say(NoticeKind::Ask, w, st, "%s vuole giocare!", "%s wants to play!"); break;
    case Wish::Food: say(NoticeKind::Ask, w, st, "Pappa? Ho fame!", "Food? I'm hungry!"); break;
    case Wish::Bath: say(NoticeKind::Ask, w, st, "Bagnetto?", "Bath time?"); break;
    case Wish::Sleep: say(NoticeKind::Ask, w, st, "Nanna?", "Nap time?"); break;
    case Wish::Vet:
      say(NoticeKind::Ask, w, st, "Non mi sento bene... veterinario?", "I feel unwell... vet?");
      break;
    default: break;
  }
}

void pomoTick(uint32_t now, bool (*post)(PetEvent, int), const Settings& st) {
  if (gPomo == Pomo::Off || (int32_t)(gPomoEndMs - now) > 0) return;
  if (gPomo == Pomo::Work) {
    gPomoDone++;
    gPomo = Pomo::Break;
    gPomoTotalS = st.pomoBreakMin * 60UL;
    gPomoEndMs = now + gPomoTotalS * 1000UL;
    gPet.addXp(10);
    say(NoticeKind::Bell, Wish::None, st, "Pausa! Ottimo lavoro!", "Break! Great work!");
    post(PetEvent::Pomodoro, gPomoDone);
  } else {
    gPomo = Pomo::Work;
    gPomoTotalS = st.pomoWorkMin * 60UL;
    gPomoEndMs = now + gPomoTotalS * 1000UL;
    say(NoticeKind::Bell, Wish::None, st, "Si torna al lavoro, forza!", "Back to work, go!");
  }
}

// Reminders, timers, calendar: they ring even at night or during Pomodoro.
void serviceAlerts(uint32_t now, const Settings& st) {
  const PetState s = gPet.snapshot();
  if (important(s.notice.kind)) return;  // one at a time: the others wait
  const bool it = italian(st);
  char buf[PET_NOTICE_BYTES];

  uint32_t totalS = 0;
  const int slot = tools::takeFinished(now, totalS);
  if (slot >= 0) {
    if (totalS >= 60) snprintf(buf, sizeof(buf), it ? "Timer di %lu min finito!" : "%lu min timer done!",
                               (unsigned long)(totalS / 60));
    else snprintf(buf, sizeof(buf), it ? "Timer di %lu s finito!" : "%lu s timer done!",
                  (unsigned long)totalS);
    gPet.notify(NoticeKind::Alarm, Wish::None, buf, slot);
    sfx::play(sfx::Id::Alarm);
    return;
  }

  assist::Item r;
  if (assist::takeDueReminder(r)) {
    gPet.notify(NoticeKind::Reminder, Wish::None, r.text, r.id);
    // A reminder coming back by itself stays silent at night.
    if (!(r.autoSnoozes > 0 && night())) sfx::play(r.autoSnoozes ? sfx::Id::Notify : sfx::Id::Alarm);
    return;
  }

  cal::Event e;
  if (cal::takeAlert(e, 10)) {
    tm lt;
    localtime_r(&e.start, &lt);
    snprintf(buf, sizeof(buf), "%02d:%02d %s", lt.tm_hour, lt.tm_min, e.title);
    gPet.notify(NoticeKind::Event, Wish::None, buf);
    sfx::play(sfx::Id::Notify);
  }
}

}  // namespace

bool important(NoticeKind k) {
  return k == NoticeKind::Reminder || k == NoticeKind::Alarm || k == NoticeKind::Event ||
         k == NoticeKind::Phone;
}

void userActive(uint32_t now, bool (*post)(PetEvent, int)) {
  const bool first = gLastActiveMs == 0;
  const bool longGap = !first && now - gLastActiveMs > kWelcomeAfterMs;
  gLastActiveMs = now;
  if (!clk::valid()) return;
  const time_t epoch = time(nullptr);
  const PetState s = gPet.snapshot();
  const bool bootGap = first && s.last_seen && epoch - (time_t)s.last_seen > 4 * 3600;
  gPet.markSeen((uint32_t)epoch);
  if ((longGap || bootGap) && !gNight) post(PetEvent::Welcome, 0);
}

void begin() { gLastReminderMs = millis(); }

bool night() { return gNight; }
bool evening() { return gEvening; }

void tick(uint32_t now, bool (*post)(PetEvent, int)) {
  if (gLastTickMs && now - gLastTickMs < 1000) return;
  gLastTickMs = now;
  const Settings st = settings::get();

  // ---- Day / night -------------------------------------------------------------
  const bool wasNight = gNight;
  gNight = clk::isNight(st.nightStart, st.nightEnd);
  gEvening = !gNight && clk::isEvening(st.nightStart);
  tm t;
  if (clk::localTime(t) && t.tm_yday != gLastYday) {
    gLastYday = t.tm_yday;
    gPomoDone = 0;
  }
  if (gNightKnown && wasNight && !gNight) {
    gBedtimeSaid = false;
    post(PetEvent::Morning, 0);
  }
  if (gEvening && !gBedtimeSaid) {
    gBedtimeSaid = true;
    say(NoticeKind::Bell, Wish::Sleep, st, "Tra poco è ora della nanna...", "Bedtime soon...");
  }
  gNightKnown = clk::valid();

  pomoTick(now, post, st);
  progress::newDayIfNeeded();
  serviceAlerts(now, st);
  if (gNight) return;  // no nagging at night
  if (gPomo == Pomo::Work) return;  // don't disturb a focus session

  const PetState s = gPet.snapshot();
  if (s.notice.kind != NoticeKind::None) return;

  // ---- Daily gift when Pepita loves you (bond >= 60) --------------------------------
  const int day = clk::dayNumber();
  if (day >= 0 && s.bond >= 60 && (uint32_t)day != s.last_gift_day && clk::localTime(t) &&
      t.tm_hour >= 11 && !s.sick && now - s.last_interaction_ms < 30UL * 60000UL) {
    gPet.modify([day](PetState& ps) { ps.last_gift_day = (uint32_t)day; });
    sfx::play(sfx::Id::Gift);
    post(PetEvent::Gift, 0);
    return;
  }

  // ---- Affectionate reminders ----------------------------------------------------
  if (st.reminderMin && now - gLastReminderMs > st.reminderMin * 60000UL) {
    gLastReminderMs = now;
    Line l = kReminders[gReminderIdx++ % (sizeof(kReminders) / sizeof(kReminders[0]))];
    char water[PET_NOTICE_BYTES];
    if (gReminderIdx % 4 == 1) {
      // Water reminders know how much you drank today.
      if (tools::water() >= tools::kWaterGoal) return;
      snprintf(water, sizeof(water),
               italian(st) ? "%%s: bevi un bicchiere d'acqua! (%u/%u)" : "%%s: have a glass of water! (%u/%u)",
               tools::water(), tools::kWaterGoal);
      l = {water, water};
    }
    say(NoticeKind::Bell, Wish::None, st, l.it, l.en);
    return;
  }

  // ---- Needs -> questions ------------------------------------------------------------
  Wish need = Wish::None;
  if (s.sick) need = Wish::Vet;
  else if (s.hunger > 75) need = Wish::Food;
  else if (s.hygiene < 25) need = Wish::Bath;
  else if (s.energy > 35 && s.age_minutes - s.last_walk_age > kWalkEveryMin) need = Wish::Walk;
  else if (s.happiness < 40 && s.energy > 25) need = Wish::Play;
  else if (s.wish != Wish::None && s.wish != Wish::Sleep) need = s.wish;  // Claude's idea
  if (need != Wish::None && canAsk(now, need)) {
    ask(now, need, st);
    gPet.setWish(Wish::None);
  }
}

void pomoToggle(uint32_t now) {
  const Settings st = settings::get();
  if (gPomo != Pomo::Off) {
    gPomo = Pomo::Off;
    return;
  }
  gPomo = Pomo::Work;
  gPomoTotalS = st.pomoWorkMin * 60UL;
  gPomoEndMs = now + gPomoTotalS * 1000UL;
}

Pomo pomoState() { return gPomo; }
uint32_t pomoTotalS() { return gPomoTotalS; }
uint8_t pomoDoneToday() { return gPomoDone; }
uint32_t pomoRemainingS(uint32_t now) {
  if (gPomo == Pomo::Off) return 0;
  const int32_t ms = (int32_t)(gPomoEndMs - now);
  return ms > 0 ? (uint32_t)(ms + 999) / 1000 : 0;
}

PetEvent answer(Wish wish, bool yes) {
  gPet.clearNotice();
  if (!yes) {
    gPet.modify([](PetState& s) {
      s.happiness = s.happiness > 3 ? s.happiness - 3 : 0;
    });
    return PetEvent::Count;
  }
  switch (wish) {
    case Wish::Walk: return PetEvent::Walk;
    case Wish::Play: return PetEvent::Play;
    case Wish::Food: return PetEvent::Feed;
    case Wish::Bath: return PetEvent::Bath;
    case Wish::Vet: return PetEvent::Vet;
    case Wish::Sleep:
      gPet.modify([](PetState& s) {
        s.mood = Mood::Sleepy;
        s.last_interaction_ms = millis();
      });
      return PetEvent::Count;
    default: return PetEvent::Count;
  }
}

}  // namespace companion
