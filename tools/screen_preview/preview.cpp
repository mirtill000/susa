#include <M5Unified.h>
#include "ui_renderer.h"
#include "games.h"
#include "settings.h"
extern uint32_t gFakeMs;
static UiRenderer ui;

static void save(const char* name) {
  // Emulate the round panel: paint outside the circle dark grey.
  M5Canvas out; out.setColorDepth(16); out.createSprite(466, 466);
  M5.Display.pushSprite(&out, 0, 0);
  for (int y = 0; y < 466; ++y) for (int x = 0; x < 466; ++x) {
    int dx = x - 233, dy = y - 233;
    if (dx * dx + dy * dy > 233 * 233) out.drawPixel(x, y, 0x2104);
  }
  char path[128]; snprintf(path, sizeof(path), "shots/%s.ppm", name);
  FILE* f = fopen(path, "wb"); fprintf(f, "P6 466 466 255\n");
  for (int y = 0; y < 466; ++y) for (int x = 0; x < 466; ++x) {
    auto c = out.readPixelRGB(x, y); uint8_t b[3] = {c.R8(), c.G8(), c.B8()}; fwrite(b, 1, 3, f);
  }
  fclose(f);
}

static PetState base() {
  PetState s; s.hunger = 30; s.happiness = 80; s.energy = 70; s.hygiene = 75; s.xp = 8 * 16 + 5; // Lv.5
  s.mood = Mood::Idle; s.net = NetStatus::Online; s.reply_seq = 0;
  strcpy(s.last_reply, "Ciao! Oggi è proprio una bella giornata, andiamo al parco? Così corro un po'!");
  return s;
}
static UiModel model() {
  UiModel m; m.timeValid = true; m.hour = 10; m.minute = 42; m.battery = 76; m.wifiOn = true; m.accessory = 1;
  return m;
}
static void shot(const char* name, PetState s, UiModel m, uint32_t advance = 400) {
  gFakeMs += 20000;
  ui.render(s, m, gFakeMs);           // first frame registers reply/notice seq
  gFakeMs += advance;
  ui.render(s, m, gFakeMs);
  save(name);
}

int main() {
  M5.Display.setColorDepth(16);
  M5.Display.createSprite(466, 466);
  settings::begin();
  gPet.begin();
  ui.begin();
  PetState s = base(); UiModel m = model();
  shot("01_home", s, m);
  s.mood = Mood::Happy; s.happiness = 95; shot("02_happy", s, m);
  s = base(); s.mood = Mood::Hungry; s.hunger = 85; shot("03_hungry", s, m);
  s = base(); s.asleep = true; s.mood = Mood::Sleepy; m.night = true; m.hour = 23; m.minute = 15; shot("04_sleep_night", s, m);
  m = model();
  auto scene = [&](const char* n, Activity a) { PetState t = base(); t.activity = a; t.activity_until_ms = gFakeMs + 20000 + 8000; t.reply_seq = 0; shot(n, t, m); };
  scene("05_play", Activity::Play); scene("06_walk", Activity::Walk); scene("07_bath", Activity::Bath); scene("08_eat", Activity::Eat);
  s = base(); s.reply_seq = 7; strcpy(s.last_said, "Oggi ho portato a spasso il mio gatto Leo"); shot("09_conversation", s, m, 4000);
  s = base(); s.reply_seq = 0; s.thinking = true; shot("09b_thinking", s, m);
  s = base(); m.page = Page::Needs; s.energy = 15; shot("10_needs", s, m);
  s = base(); m.page = Page::Memory; strcpy(s.facts[0], "Il tuo gatto si chiama Leo"); strcpy(s.facts[1], "Ti piace la pizza"); strcpy(s.facts[2], "Compleanno: 12 maggio"); s.fact_count = 3; s.best_catch = 14; s.best_reflex_ms = 245; shot("11_memory", s, m);
  s = base(); m.page = Page::Timer; m.pomo = companion::Pomo::Work; m.pomoRemainS = 17 * 60 + 23; m.pomoTotalS = 25 * 60; m.pomoDone = 2; shot("12_timer", s, m);
  s = base(); m.page = Page::Style; m.styleSel = 2; shot("13_style", s, m);
  m.styleSel = 4; shot("13b_style_locked", s, m);
  m = model(); m.menuOpen = true; shot("14_menu", s, m);
  m = model(); s = base(); s.notice.kind = NoticeKind::Ask; s.notice.wish = Wish::Walk; strcpy(s.notice.text, "Passeggiata?"); s.notice.seq = 3; shot("15_notice_ask", s, m, 2000);
  s.notice.kind = NoticeKind::Bell; s.notice.wish = Wish::None; strcpy(s.notice.text, "Pepita vuole giocare!"); s.notice.seq = 4; shot("16_notice_bell", s, m, 2000);
  s = base(); m.voiceRecording = true; m.voiceLevel = 0.6f; m.voiceProgress = 0.4f;
  for (int i = 0; i < 20; ++i) { gFakeMs += 70; ui.render(s, m, gFakeMs); }
  save("17_voice");
  m = model();
  games::start(games::Kind::Catch, gFakeMs, 466, 466); games::Input in; in.touching = true; in.x = 260;
  for (int i = 0; i < 160; ++i) { gFakeMs += 33; games::update(gFakeMs, in); }
  ui.render(s, m, gFakeMs); save("18_catch");
  games::quit(); games::start(games::Kind::Reflex, gFakeMs, 466, 466); games::Input none;
  for (int i = 0; i < 400 && !games::view().ballShown; ++i) { gFakeMs += 33; games::update(gFakeMs, none); }
  ui.render(s, m, gFakeMs); save("19_reflex"); games::quit();
  m.setupMode = true; strcpy(m.apSsid, "CavieBuddy-3F2A"); strcpy(m.apPass, "40718263"); shot("20_setup", s, m);
  m = model(); s = base(); s.xp = 8 * 20 * 20; m.accessory = 4; s.mood = Mood::Happy; shot("21_champion_beanie", s, m);
  m.accessory = 3; s.xp = 8 * 10 * 10; s.mood = Mood::Idle; shot("22_adult_bandana", s, m);
  m.accessory = 2; s.xp = 0; shot("23_puppy_bowtie", s, m);
  return 0;
}
