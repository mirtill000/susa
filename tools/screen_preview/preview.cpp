// Renders every CavieBuddy screen to shots/*.ppm with the real UI code (see build.sh).
#include <M5Unified.h>

#include <vector>

#include "assistant.h"
#include "calendar.h"
#include "clock_service.h"
#include "events.h"
#include "games.h"
#include "motion.h"
#include "intents.h"
#include "progress.h"
#include "settings.h"
#include "tools.h"
#include "relax.h"
#include "ui_renderer.h"
#include "weather.h"

extern uint32_t gFakeMs;
namespace preview {
extern weather::Now wx;
extern std::vector<cal::Event> events;
extern std::vector<assist::Item> items;
}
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
  s.mood = Mood::Idle; s.net = NetStatus::Online; s.reply_seq = 0; s.bond = 72;
  strcpy(s.last_reply, "Ciao! Oggi è proprio una bella giornata, andiamo al parco? Così corro un po'!");
  return s;
}
static UiModel model() {
  UiModel m; m.timeValid = true; m.hour = 10; m.minute = 42; m.battery = 76; m.wifiOn = true; m.accessory = 1;
  m.month = 12; m.day = 19; m.wday = 6;
  return m;
}
static void shot(const char* name, PetState s, UiModel m, uint32_t advance = 400) {
  gFakeMs += 20000;
  ui.render(s, m, gFakeMs);           // first frame registers reply/notice seq
  gFakeMs += advance;
  ui.render(s, m, gFakeMs);
  save(name);
}
static PetState inScene(Activity a, uint32_t since, uint8_t trick = 0) {
  PetState t = base();
  t.activity = a;
  t.trick = trick;
  t.activity_until_ms = gFakeMs + 20000 + 400 + ACTIVITY_SCENE_MS - since;
  return t;
}
static void playGame(const char* name, games::Kind k, int frames, games::Input in, int tapEvery = 0) {
  games::quit();
  games::start(k, gFakeMs, 466, 466);
  games::Input none;
  for (int i = 0; i < 80; ++i) { gFakeMs += 33; games::update(gFakeMs, none); }  // intro
  for (int i = 0; i < frames; ++i) {
    gFakeMs += 33;
    games::Input x = in;
    x.tapped = tapEvery && i % tapEvery == 0;
    games::update(gFakeMs, x);
  }
  ui.render(base(), model(), gFakeMs);
  save(name);
}

int main() {
  M5.Display.setColorDepth(16);
  M5.Display.createSprite(466, 466);
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();
  settings::begin();
  gPet.begin();
  progress::begin();
  tools::begin();
  ui.begin();

  // Fake world: weather, calendar, notebook, coins and decor.
  preview::wx.valid = true; preview::wx.sky = weather::Sky::Clear; preview::wx.temp = 14; preview::wx.tmin = 6;
  preview::wx.tmax = 15; preview::wx.rainProb = 10; strcpy(preview::wx.city, "Milano");
  const time_t now = time(nullptr);
  tm lt; localtime_r(&now, &lt);
  auto at = [&](int dayOff, int h, int mi) { return clk::localEpoch(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday + dayOff, h, mi); };
  cal::Event e;
  e.start = at(0, 23, 30); strcpy(e.title, "Call con il team di Tokyo"); preview::events.push_back(e);
  e.start = at(1, 9, 30); strcpy(e.title, "Dentista"); preview::events.push_back(e);
  e.start = at(1, 0, 0); e.allDay = true; strcpy(e.title, "Compleanno di Giulia"); preview::events.push_back(e);
  assist::add(assist::List::Shopping, "Latte");
  assist::add(assist::List::Shopping, "Uova");
  int pane = assist::add(assist::List::Shopping, "Pane integrale");
  assist::add(assist::List::Shopping, "Crocchette per Pepita");
  assist::toggle(pane);
  assist::add(assist::List::Todo, "Chiamare il medico");
  assist::add(assist::List::Todo, "Pagare la bolletta della luce");
  assist::add(assist::List::Notes, "Il codice del cancello è 4521");
  assist::add(assist::List::Notes, "Idea regalo per Giulia: un libro di cucina giapponese");
  assist::add(assist::List::Reminders, "Chiamare Marco", at(0, 18, 0));
  assist::add(assist::List::Reminders, "Portare fuori la spazzatura", at(1, 8, 15));
  progress::addCoins(400);
  progress::buyOrToggle(6);  // rug
  progress::buyOrToggle(7);  // toy bone
  progress::buyOrToggle(0);  // party hat (owned)
  progress::buyOrToggle(3);  // raincoat
  settings::setAccessory(1);
  progress::track(progress::Metric::Games, 1);
  progress::newDayIfNeeded();

  PetState s = base(); UiModel m = model();
  shot("01_home", s, m);
  s.mood = Mood::Happy; s.happiness = 95; shot("02_happy_tail", s, m, 130);
  s = base(); s.mood = Mood::Hungry; s.hunger = 85; m.hour = 18; m.minute = 5; shot("03_hungry_sunset", s, m);
  m = model(); s = base(); s.asleep = true; s.mood = Mood::Sleepy; m.night = true; m.hour = 23; m.minute = 15; shot("04_sleep_night", s, m);
  m = model();
  auto scene = [&](const char* n, Activity a) { shot(n, inScene(a, 1500), m); };
  scene("05_play", Activity::Play); scene("06_walk", Activity::Walk); scene("07_bath", Activity::Bath); scene("08_eat", Activity::Eat);
  s = base(); s.reply_seq = 7; strcpy(s.last_said, "Oggi ho portato a spasso il mio gatto Leo"); shot("09_conversation", s, m, 4000);

  // Tricks, health, welcome, gift
  shot("10_trick_paw", inScene(Activity::Trick, 1200, (uint8_t)Trick::Paw), m);
  shot("11_trick_roll", inScene(Activity::Trick, 300, (uint8_t)Trick::Roll), m);
  shot("12_trick_jump", inScene(Activity::Trick, 400, (uint8_t)Trick::Jump), m);
  shot("13_trick_bark", inScene(Activity::Trick, 300, (uint8_t)Trick::Bark), m);
  shot("14_trick_dead", inScene(Activity::Trick, 1500, (uint8_t)Trick::PlayDead), m);
  s = base(); s.sick = true; s.mood = Mood::Alert; shot("15_sick", s, m);
  shot("16_vet", inScene(Activity::Vet, 3500), m);
  shot("17_welcome", inScene(Activity::Welcome, 350), m);
  shot("18_gift", inScene(Activity::Gift, 1500), m);

  // Weather and seasons
  preview::wx.sky = weather::Sky::Rain; preview::wx.temp = 9; shot("19_rain_raincoat", base(), m);
  preview::wx.sky = weather::Sky::Snow; preview::wx.temp = -1; m.accessory = 7; shot("20_snow_scarf", base(), m);
  preview::wx.sky = weather::Sky::Cloudy; preview::wx.temp = 12; m.month = 10; m.day = 20; m.accessory = 5; shot("21_autumn_hat", base(), m);
  preview::wx.sky = weather::Sky::Clear; preview::wx.temp = 21; m.month = 4; m.day = 25; m.hour = 7; m.minute = 10; m.accessory = 6; shot("22_spring_dawn_crown", base(), m);
  preview::wx.temp = 14; m = model();

  // Pages
  s = base(); m.page = Page::Needs; s.energy = 15; shot("23_needs", s, m);
  m.page = Page::Agenda; m.agendaTab = 1; shot("24_agenda_shopping", base(), m);
  m.agendaTab = 3; shot("25_agenda_reminders", base(), m);
  m.agendaTab = 4; shot("26_agenda_calendar", base(), m);
  m.agendaTab = 0; shot("27_agenda_notes", base(), m);
  m.page = Page::Tools; m.tool = tools::Tool::None; tools::swToggle(gFakeMs); shot("28_tools", base(), m);
  gFakeMs += 83400; tools::swLap(gFakeMs); gFakeMs += 12000; tools::swLap(gFakeMs);
  m.tool = tools::Tool::Stopwatch; shot("29_stopwatch", base(), m);
  tools::timerStart(600, gFakeMs); tools::timerStart(180, gFakeMs + 60000);
  m.tool = tools::Tool::Timers; shot("30_kitchen_timers", base(), m);
  tools::waterAdd(5); m.tool = tools::Tool::Water; shot("31_water", base(), m);
  tools::roll(gFakeMs - 5000, false); m.tool = tools::Tool::Dice; shot("32_dice", base(), m);
  m = model(); m.page = Page::Timer; m.pomo = companion::Pomo::Work; m.pomoRemainS = 17 * 60 + 23; m.pomoTotalS = 25 * 60; m.pomoDone = 2; shot("33_pomodoro", base(), m);
  s = base(); m = model(); m.page = Page::Memory; strcpy(s.facts[0], "Il tuo gatto si chiama Leo"); strcpy(s.facts[1], "Ti piace la pizza"); strcpy(s.facts[2], "Compleanno: 12 maggio"); s.fact_count = 3; s.tricks_done = 12; shot("34_memory", s, m);
  m.page = Page::Style; m.styleSel = 8; shot("35_style_raincoat", base(), m);
  m.styleSel = 6; shot("36_style_shop_locked", base(), m);
  m = model(); m.menuOpen = true; shot("37_menu", base(), m);

  // Notices
  m = model(); s = base(); s.notice.kind = NoticeKind::Ask; s.notice.wish = Wish::Walk; strcpy(s.notice.text, "Passeggiata?"); s.notice.seq = 3; shot("38_notice_ask", s, m, 2000);
  s.notice.kind = NoticeKind::Reminder; strcpy(s.notice.text, "Chiamare Marco"); s.notice.seq = 4; shot("39_notice_reminder", s, m, 2000);
  s.notice.kind = NoticeKind::Phone; strcpy(s.notice.text, "WhatsApp: Giulia - Stasera pizza alle 20? Porto io il dolce!"); s.notice.seq = 5; shot("40_notice_phone", s, m, 2000);
  s.notice.kind = NoticeKind::Alarm; strcpy(s.notice.text, "Timer di 10 min finito!"); s.notice.seq = 6; shot("41_notice_timer", s, m, 2000);
  s.notice.kind = NoticeKind::Event; strcpy(s.notice.text, "09:30 Dentista"); s.notice.seq = 7; shot("42_notice_event", s, m, 2000);
  s.notice.kind = NoticeKind::Ask; s.notice.wish = Wish::Vet; strcpy(s.notice.text, "Non mi sento bene... veterinario?"); s.notice.seq = 8; shot("43_notice_vet", s, m, 2000);

  // Panels
  m = model(); m.overlay = Overlay::Arcade; m.overlaySel = 3; shot("44_arcade", base(), m);
  m.overlaySel = 6; shot("45_arcade_locked", base(), m);
  m.overlay = Overlay::Shop; m.overlaySel = 1; shot("46_shop_crown", base(), m);
  m.overlaySel = 8; shot("47_shop_kennel", base(), m);
  m.overlay = Overlay::Challenges; shot("48_challenges", base(), m);
  s = base(); strcpy(s.last_reply, "Che bella giornata! Dopo il dentista ci facciamo una passeggiata?");
  m.overlay = Overlay::Briefing; shot("49_briefing", s, m);
  s = base(); strcpy(s.last_said, "Quanto dista la Luna dalla Terra?");
  strcpy(s.answer, "In media circa 384.400 km. Varia tra 363.000 km al perigeo e 405.000 km all'apogeo, perché l'orbita è un po' ellittica. La luce impiega circa 1,3 secondi ad arrivare!");
  m.overlay = Overlay::Answer; m.overlaySinceMs = gFakeMs; shot("50_answer", s, m, 9000);
  m = model(); m.watchFace = true; shot("51_watch_face", base(), m);

  // Voice
  s = base(); m = model(); m.voiceRecording = true; m.voiceLevel = 0.6f; m.voiceProgress = 0.4f;
  for (int i = 0; i < 20; ++i) { gFakeMs += 70; ui.render(s, m, gFakeMs); }
  save("52_voice");

  // Games
  m = model();
  games::Input drag; drag.touching = true; drag.x = 260;
  playGame("53_catch", games::Kind::Catch, 160, drag);
  games::Input none;
  playGame("54_orbit", games::Kind::Orbit, 50, none, 45);
  playGame("55_simon", games::Kind::Simon, 30, none);
  {  // dig: a few holes
    games::quit(); games::start(games::Kind::Dig, gFakeMs, 466, 466);
    for (int i = 0; i < 80; ++i) { gFakeMs += 33; games::update(gFakeMs, none); }
    const int pts[][2] = {{1, 1}, {3, 2}, {2, 4}};
    for (auto& p : pts) {
      games::Input t; t.tapped = true; t.x = 233 - 140 + p[0] * 56 + 28; t.y = 233 - 140 + 10 + p[1] * 56 + 28;
      gFakeMs += 200; games::update(gFakeMs, t);
    }
    ui.render(base(), m, gFakeMs); save("56_dig");
  }
  {  // runner: a bot that jumps in time
    games::quit(); games::start(games::Kind::Runner, gFakeMs, 466, 466);
    for (int i = 0; i < 80; ++i) { gFakeMs += 33; games::update(gFakeMs, none); }
    for (int i = 0; i < 150; ++i) {
      gFakeMs += 33;
      games::Input t;
      for (const auto& o : games::view().obs)
        if (o.active && o.type != 2 && o.x > games::kRunnerDogX + 30 && o.x < games::kRunnerDogX + 75) t.tapped = true;
      games::update(gFakeMs, t);
    }
    ui.render(base(), m, gFakeMs); save("57_runner");
  }
  playGame("58_rhythm", games::Kind::Rhythm, 120, none);
  games::quit(); games::start(games::Kind::Runner, gFakeMs, 466, 466); ui.render(base(), m, gFakeMs + 500); save("59_game_intro");
  games::quit();
  m.setupMode = true; strcpy(m.apSsid, "CavieBuddy-3F2A"); strcpy(m.apPass, "40718263"); shot("60_setup", base(), m);
  m = model(); s = base(); s.xp = 8 * 20 * 20; m.accessory = 4; s.mood = Mood::Happy; shot("61_champion_beanie", s, m);
  m.accessory = 2; s.xp = 0; s.mood = Mood::Idle; shot("62_puppy_bowtie", s, m);

  // v3.2: smooth blink, drowsy lids, springy ears
  m = model(); s = base();
  auto film = [&](const char* name, PetState st, UiModel mm, int frames, uint32_t blinkOff = 0) {
    for (int i = 0; i < frames; ++i) { gFakeMs += 33; ui.render(st, mm, gFakeMs); }
    if (blinkOff) { ui.blinkAt(gFakeMs + 33 - blinkOff); gFakeMs += 33; ui.render(st, mm, gFakeMs); }
    save(name);
  };
  film("63_blink_third", s, m, 30, 20);
  film("64_blink_two_thirds", s, m, 30, 55);
  s.mood = Mood::Sleepy; film("65_sleepy_lids", s, m, 10);
  s = base();
  {  // tap bounce: frames until the ears fly up
    m.bounceMs = gFakeMs + 33;
    film("66_ears_bounce", s, m, 9);
    film("67_ears_land", s, m, 6);
    m.bounceMs = 0;
  }
  {
    PetState j = inScene(Activity::Trick, 0, (uint8_t)Trick::Jump);
    j.activity_until_ms = gFakeMs + ACTIVITY_SCENE_MS;
    film("68_ears_jump_top", j, m, 14);
  }

  // Relax sounds
  m = model(); m.overlay = Overlay::Relax; m.hour = 23; m.minute = 5; m.night = true;
  relax::start(relax::Sound::Rain, gFakeMs); relax::cycleTimer(gFakeMs); relax::cycleTimer(gFakeMs);
  m.overlaySel = 0; shot("69_relax_rain", base(), m);
  relax::start(relax::Sound::Waves, gFakeMs); m.overlaySel = 1; shot("70_relax_waves", base(), m);
  relax::start(relax::Sound::Fire, gFakeMs); m.overlaySel = 3; shot("71_relax_fire", base(), m);
  relax::start(relax::Sound::Lullaby, gFakeMs); m.overlaySel = 4; shot("72_relax_lullaby", base(), m);
  relax::start(relax::Sound::Breath, gFakeMs + 20000); m.overlaySel = 5; shot("73_relax_breath", base(), m, 2500);
  relax::stop(gFakeMs, false); m.overlaySel = 2; shot("74_relax_noise_off", base(), m);
  m = model(); m.menuOpen = true; shot("75_menu_relax", base(), m);

  // Seasonal events
  auto ev = [&](const char* name, events::Kind k, bool peak, uint8_t acc, Mood mood, int hour) {
    UiModel e = model();
    e.eventKind = (uint8_t)k; e.eventPeak = peak; e.eventHat = events::hat(k); e.accessory = acc;
    e.hour = hour; e.night = hour >= 22 || hour < 7;
    PetState p = base(); p.mood = mood;
    film(name, p, e, 20);
  };
  ev("76_event_christmas", events::Kind::Christmas, false, 7, Mood::Happy, 18);
  ev("77_event_newyear", events::Kind::NewYear, true, 0, Mood::Happy, 23);
  ev("78_event_halloween", events::Kind::Halloween, true, 0, Mood::Curious, 20);
  ev("79_event_easter", events::Kind::Easter, true, 1, Mood::Happy, 11);
  ev("80_event_valentine", events::Kind::Valentine, true, 2, Mood::Happy, 12);
  ev("81_event_birthday", events::Kind::PetBirthday, true, 1, Mood::Happy, 16);
  { UiModel e = model(); e.watchFace = true; e.eventKind = (uint8_t)events::Kind::Christmas; e.eventHat = (uint8_t)pa::EventHat::Santa; e.eventPeak = true; e.day = 25; e.wday = 5; shot("82_watch_face_christmas", base(), e); }

  // v3.3: motion games, parallax, gestures, real walk
  m = model(); m.imu = true; m.overlay = Overlay::Arcade;
  s = base(); s.xp = 8 * 20 * 20;   // everything unlocked
  m.overlaySel = (int)games::Kind::Maze - 1; shot("83_arcade_maze", s, m);
  m.imu = false; m.overlaySel = (int)games::Kind::Says - 1; shot("84_arcade_says_no_imu", s, m);
  auto playFn = [&](const char* name, games::Kind k, int frames, auto bot) {
    games::quit();
    games::start(k, gFakeMs, 466, 466);
    games::Input none; none.imu = true;
    for (int i = 0; i < 80; ++i) { gFakeMs += 33; games::update(gFakeMs, none); }
    for (int i = 0; i < frames; ++i) {
      gFakeMs += 33;
      games::Input x; x.imu = true;
      bot(x, i);
      games::update(gFakeMs, x);
    }
    UiModel mm = model(); mm.imu = true;
    ui.render(base(), mm, gFakeMs);
    save(name);
  };
  playFn("85_game_maze", games::Kind::Maze, 45, [](games::Input& i, int) { i.tx = 0.5f; i.ty = 0.1f; });
  playFn("86_game_balance", games::Kind::Balance, 300, [](games::Input& i, int) {
    const games::View& v = games::view(); i.tx = max(-1.0f, min(1.0f, v.angle * 2.2f + v.angVel * 0.9f - 0.05f)); });
  playFn("87_game_sled", games::Kind::Sled, 75, [](games::Input& i, int f) { i.tx = sinf(f / 15.0f) * 0.5f; });
  playFn("88_game_frisbee_aim", games::Kind::Frisbee, 25, [](games::Input& i, int) { i.imu = false; i.touching = true; });
  playFn("89_game_frisbee_flight", games::Kind::Frisbee, 30, [](games::Input& i, int f) {
    if (f == 2) { i.gestures = motion::kFlick; i.flick = 0.55f; } });
  playFn("90_game_frisbee_catch", games::Kind::Frisbee, 52, [](games::Input& i, int f) {
    const games::View& v = games::view();
    if (f == 2) { i.gestures = motion::kFlick; i.flick = ((v.zoneMin + v.zoneMax) / 2 - v.windM) / 48; } });
  playFn("91_game_says", games::Kind::Says, 40, [](games::Input& i, int) {});
  playFn("92_game_says_wrong", games::Kind::Says, 50, [](games::Input& i, int f) { if (f > 30) i.tx = 0.8f; });
  playFn("93_game_fireflies", games::Kind::Fireflies, 120, [](games::Input& i, int f) { i.tx = sinf(f / 20.0f) * 0.5f; i.ty = cosf(f / 26.0f) * 0.4f; });
  playFn("94_game_steady", games::Kind::Steady, 400, [](games::Input& i, int) {
    const games::View& v = games::view(); i.tx = -v.driftX + 0.12f; i.ty = -v.driftY - 0.05f; });
  {
    games::quit(); games::start(games::Kind::Balance, gFakeMs, 466, 466);
    UiModel mm = model(); mm.imu = true; ui.render(base(), mm, gFakeMs + 500); save("95_game_intro_balance");
    games::quit();
  }
  // Home parallax and gestures
  gFakeMs += 3000; ui.render(base(), model(), gFakeMs);   // let any idle quirk finish
  m = model(); m.imu = true; m.tiltX = -1; m.tiltY = 0.4f; film("96_parallax_left", base(), m, 8);
  m.tiltX = 1; m.tiltY = -0.4f; m.hour = 22; m.night = true; s = base(); film("97_parallax_right_night", s, m, 8);
  m = model(); m.imu = true; s = base();
  m.shakeOffMs = gFakeMs + 33; film("98_shake_off_water", inScene(Activity::Bath, 2500), m, 12);
  m.shakeOffMs = 0; m.calledMs = gFakeMs + 33; film("99_double_tap_called", s, m, 8);
  // Real walk
  m = model(); m.imu = true; m.overlay = Overlay::Walk; m.walkStartMs = gFakeMs - 754000; m.walkSteps = 1284;
  m.walkLastStepMs = gFakeMs + 20000; m.stepsToday = 4210; m.stepGoal = 6000;
  shot("100_walk_live", base(), m);
  m.walkStartMs = gFakeMs + 20000 - 6000; m.walkSteps = 0; m.walkLastStepMs = 0; m.stepsToday = 6420;
  shot("101_walk_start_goal", base(), m);
  m = model(); m.imu = true; m.watchFace = true; m.stepsToday = 7350; m.stepGoal = 6000; shot("102_watch_face_steps", base(), m);
  m = model(); m.imu = true; m.overlay = Overlay::Briefing; m.stepsYesterday = 8120; m.stepGoal = 6000;
  s = base(); strcpy(s.last_reply, "Ieri 8000 passi, che campionessa! Oggi pausa al parco?");
  shot("103_briefing_steps", s, m);
  // v3.4: glass look, room by time of day, new screens
  m = model(); m.hour = 21; m.minute = 10; shot("104_home_evening_lamp", base(), m);
  m = model(); m.hour = 13; m.minute = 0; preview::wx.sky = weather::Sky::Rain; shot("105_home_rain", base(), m);
  preview::wx.sky = weather::Sky::Clear;
  m = model(); m.page = Page::Weather; shot("106_weather_page", base(), m);
  m.hour = 19; m.minute = 30; shot("107_weather_sunset", base(), m);
  m = model(); m.pixelArt = true; shot("119_home_pixel_art", base(), m);
  m = model(); m.battery = 12; shot("120_home_low_battery", base(), m);
  m = model(); m.overlay = Overlay::Settings; m.wifiOn = true; strcpy(m.wifiSsid, "Casa-WiFi"); m.wifiKnown = 3; strcpy(m.ip, "192.168.1.42");
  shot("108_settings", base(), m);
  m = model(); m.overlay = Overlay::Tricks; shot("109_tricks", base(), m);
  m = model(); s = base(); s.xp = 5 * 20 * 6; ui.showLevelUp(gFakeMs + 20001); shot("110_level_up", s, m, 900);
  ui.dismissLevelUp();
  shot("111_scene_eat_header", inScene(Activity::Eat, 1200), model());
  m = model(); m.page = Page::Timer; shot("112_pomodoro_idle", base(), m);
  m = model(); m.menuOpen = true; m.night = true; m.hour = 23; shot("113_menu_night", base(), m);

  // v3.5: games restyle (reflex, intro, result)
  {
    m = model();
    games::Input none;
    games::quit(); games::start(games::Kind::Reflex, gFakeMs, 466, 466);
    for (int i = 0; i < 80; ++i) { gFakeMs += 33; games::update(gFakeMs, none); }
    for (int i = 0; i < 10; ++i) { gFakeMs += 33; games::update(gFakeMs, none); }
    ui.render(base(), m, gFakeMs); save("114_game_reflex_wait");
    for (int i = 0; i < 400 && !games::view().ballShown; ++i) { gFakeMs += 33; games::update(gFakeMs, none); }
    gFakeMs += 66; games::update(gFakeMs, none);
    ui.render(base(), m, gFakeMs); save("115_game_reflex_now");
    // a full round of Catch with a bot under the balls -> result screen
    games::quit(); games::start(games::Kind::Catch, gFakeMs, 466, 466);
    for (int i = 0; i < 80; ++i) { gFakeMs += 33; games::update(gFakeMs, none); }
    for (int i = 0; i < 1000 && games::view().phase == games::Phase::Running; ++i) {
      gFakeMs += 33;
      games::Input t; t.touching = true; t.x = 233;
      float best = -1;
      for (const auto& b : games::view().balls) if (b.active && b.y > best) { best = b.y; t.x = (int)b.x; }
      games::update(gFakeMs, t);
    }
    ui.render(base(), m, gFakeMs + 900); save("116_game_result");
    games::quit(); games::start(games::Kind::Catch, gFakeMs, 466, 466); ui.render(base(), m, gFakeMs + 500); save("117_game_intro_catch");
    games::quit(); games::start(games::Kind::Fireflies, gFakeMs, 466, 466); ui.render(base(), m, gFakeMs + 500); save("118_game_intro_fireflies");
    games::quit();
  }
  // v3.7: the "Vita quotidiana" pages with the data of the mockup
  {
    PetState t = base(); UiModel mm = model();
    t.happiness = 90; t.hunger = 30; t.energy = 60; t.hygiene = 85; t.bond = 100;
    mm.page = Page::Needs; shot("121_mock_needs", t, mm);
    for (auto it = preview::items.begin(); it != preview::items.end();)
      it = it->list == assist::List::Todo ? preview::items.erase(it) : it + 1;
    assist::add(assist::List::Todo, "Portare Pepita a spasso");
    preview::items.back().done = true;
    assist::add(assist::List::Todo, "Rispondere alle mail");
    assist::add(assist::List::Todo, "Comprare regalo Anna");
    assist::add(assist::List::Todo, "Preparare valigia weekend");
    mm.page = Page::Agenda; mm.agendaTab = 2; shot("122_mock_agenda_todo", t, mm);
    tools::swReset();
    mm.page = Page::Tools; mm.tool = tools::Tool::None; shot("123_mock_tools", t, mm);
    const uint32_t t0 = gFakeMs + 20000;   // shot() adds 20 s before rendering
    tools::swToggle(t0 - 136200);
    tools::swLap(t0 - 136200 + 32700); tools::swLap(t0 - 136200 + 64800); tools::swLap(t0);
    tools::swToggle(t0);
    mm.tool = tools::Tool::Stopwatch; shot("124_mock_stopwatch", t, mm, 0);
    mm = model(); mm.page = Page::Timer; mm.pomo = companion::Pomo::Work; mm.pomoRemainS = 17 * 60 + 23;
    mm.pomoTotalS = 25 * 60; mm.pomoDone = 1; shot("125_mock_pomodoro", t, mm);
    mm = model(); mm.page = Page::Memory;
    strcpy(t.facts[0], "Ama le passeggiate al parco"); strcpy(t.facts[1], "Adora i biscotti alla mela");
    strcpy(t.facts[2], "Ha un po\u2019 paura del temporale"); strcpy(t.facts[3], "Si emoziona quando torni");
    t.fact_count = 4; t.tricks_done = 12; shot("126_mock_memory", t, mm);
  }
  // v3.8: every screen of the mockup "Tutte le schermate" (18°, 10:42, no quirks)
  {
    preview::wx.sky = weather::Sky::Clear; preview::wx.temp = 18;
    UiModel mm = model();
    const Mood moods[] = {Mood::Idle, Mood::Happy, Mood::Curious, Mood::Hungry, Mood::Sleepy, Mood::Alert, Mood::Idle};
    const char* names[] = {"127_m_normale", "128_m_felice", "129_m_curiosa", "130_m_affamata", "131_m_stanca",
                           "132_m_allerta", "133_m_malata"};
    for (int i = 0; i < 7; ++i) {
      PetState t = base(); t.mood = moods[i]; t.sick = i == 6; t.asleep = i == 4;
      ui.holdQuirks(gFakeMs);
      shot(names[i], t, mm, 50);
    }
    const Activity acts[] = {Activity::Eat, Activity::Play, Activity::Walk, Activity::Bath, Activity::Vet,
                             Activity::Welcome, Activity::Gift};
    const char* an[] = {"134_m_mangia", "135_m_gioca", "136_m_passeggiata", "137_m_bagnetto", "138_m_veterinario",
                        "139_m_bentornato", "140_m_regalo"};
    for (int i = 0; i < 7; ++i) shot(an[i], inScene(acts[i], 1200), mm, 0);
    const char* tn[] = {"141_m_seduta", "142_m_zampa", "143_m_rotola", "144_m_salta", "145_m_abbaia", "146_m_gira",
                        "147_m_morto"};
    for (int i = 0; i < 7; ++i) shot(tn[i], inScene(Activity::Trick, 1200, (uint8_t)(i + 1)), mm, 0);
    // pages and panels of the mockup
    UiModel o = model();
    o.overlay = Overlay::Arcade; o.overlayCover = true; shot("148_m_sala_giochi", base(), o);
    o.overlayCover = false; o.overlaySel = (int)games::Kind::Simon - 1; shot("149_m_memory", base(), o);
    o.overlaySel = (int)games::Kind::Dig - 1; shot("150_m_trova_osso", base(), o);
    o.overlay = Overlay::Shop; o.overlayCover = true; shot("151_m_negozio", base(), o);
    o.overlayCover = false; o.overlaySel = 1; shot("152_m_negozio_item", base(), o);
    o = model(); o.page = Page::Timer; shot("153_m_pomodoro", base(), o);
    o.overlay = Overlay::Challenges; shot("154_m_attivita", base(), o);
    o = model(); o.page = Page::Progress; shot("155_m_progressi", base(), o);
    { PetState lv = base(); lv.xp = 5 * 20 * 6; ui.showLevelUp(gFakeMs + 20001); shot("156_m_level_up", lv, model(), 900); ui.dismissLevelUp(); }
    o = model(); o.page = Page::Weather; o.hour = 19; o.minute = 30; shot("157_m_meteo", base(), o);
    o = model(); o.overlay = Overlay::Settings; o.wifiOn = true; strcpy(o.wifiSsid, "Casa-WiFi"); shot("158_m_impostazioni", base(), o);
    o = model(); o.overlay = Overlay::Tricks; { PetState t = base(); t.trick = 2; shot("159_m_trucchi", t, o); }
    o = model(); o.overlay = Overlay::Relax; o.overlaySel = 5; shot("160_m_relax", base(), o);
    o = model(); o.voiceRecording = true; o.voiceLevel = 0.7f; o.voiceProgress = 0.83f; shot("161_m_parla", base(), o);
    o = model(); o.menuOpen = true; shot("162_m_menu", base(), o);
    o.menuPage = 1; shot("163_m_menu_2", base(), o);
    o = model(); o.page = Page::Style; o.styleSel = 0; shot("164_m_accessori", base(), o);
    o.styleSel = 8; o.accessory = 8; shot("165_m_stile", base(), o);
    o.styleSel = 5; o.accessory = 0; shot("166_m_stile_festa", base(), o);
    ev("167_m_natale", events::Kind::Christmas, false, 0, Mood::Idle, 18);
    preview::wx.temp = 14;
  }

  // v3.10: frames of the asset-pack animations (f_* -> docs/anim_*.gif, not in the sheet)
  {
    UiModel e = model();
    PetState st = base();
    st.mood = Mood::Idle;
    gFakeMs = (gFakeMs / 1000 + 1) * 1000;
    char nm[32];
    for (int i = 0; i < 4; ++i) {   // idle: 3 fps
      ui.render(st, e, gFakeMs + i * 334);
      snprintf(nm, sizeof(nm), "f_idle_%d", i);
      save(nm);
    }
    games::quit(); games::start(games::Kind::Catch, gFakeMs, 466, 466);
    for (int i = 0; i < 120; ++i) { gFakeMs += 33; games::update(gFakeMs, none); }
    gFakeMs = (gFakeMs / 1000 + 1) * 1000;
    for (int i = 0; i < 6; ++i) {   // run: 10 fps
      gFakeMs += 100;
      games::update(gFakeMs, none);
      ui.render(base(), e, gFakeMs);
      snprintf(nm, sizeof(nm), "f_run_%d", i);
      save(nm);
    }
    games::quit();
  }
  return 0;
}
