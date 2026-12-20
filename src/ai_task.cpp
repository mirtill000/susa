// -----------------------------------------------------------------------------
//  ai_task.cpp
// -----------------------------------------------------------------------------
#include "ai_task.h"

#include <WiFi.h>
#include <esp_heap_caps.h>

#include "assistant.h"
#include "audio_sfx.h"
#include "calendar.h"
#include "claude_client.h"
#include "clock_service.h"
#include "companion.h"
#include "config.h"
#include "diary.h"
#include "intents.h"
#include "motion.h"
#include "progress.h"
#include "relax.h"
#include "settings.h"
#include "voice.h"
#include "weather.h"
#include "web_portal.h"

namespace ai {
namespace {

struct EventMsg {
  PetEvent ev;
  int value;
  char game[8];
};

constexpr uint32_t kWifiRetryMs = 15000;

QueueHandle_t gQueue = nullptr;
TaskHandle_t gTask = nullptr;
ClaudeClient* gClaude = nullptr;

uint32_t gSettingsRev = 0;
Settings gCfg;
uint32_t gLastCallMs = 0;
uint32_t gBackoffUntilMs = 0;
uint32_t gLastCheckInMs = 0;
uint32_t gLastWifiAttemptMs = 0;
uint32_t gLastStatsMs = 0;
uint32_t gCalls = 0, gFallbacks = 0, gSttCalls = 0;
int gLastHttp = 0;
String gLastError;
bool gWasConnected = false;
char gTyped[PET_SAID_BYTES] = {0};   // postText(); value == 1 marks it

void setNet(NetStatus n) {
  gPet.modify([n](PetState& s) { s.net = n; });
}

// All known networks in one string: a change means "reconnect".
String wifiSignature(const Settings& c) {
  String ss[kMaxWifi], pp[kMaxWifi];
  const int n = settings::wifiList(c, ss, pp);
  String sig;
  for (int i = 0; i < n; ++i) sig += ss[i] + '\n' + pp[i] + '\n';
  return sig;
}

void reloadSettings() {
  gSettingsRev = settings::revision();
  const String oldNets = wifiSignature(gCfg);
  gCfg = settings::get();
  gClaude->setApiKey(gCfg.apiKey);
  gClaude->setPersona({gCfg.petName, gCfg.gender, gCfg.language});
  setenv("TZ", gCfg.tz.c_str(), 1);
  tzset();
  String ss[kMaxWifi], pp[kMaxWifi];
  const int nets = settings::wifiList(gCfg, ss, pp);
  Serial.printf("[ai] settings: wifi=%d network(s) main='%s' claude=%s stt=%s pet=%s lang=%s\n", nets,
                gCfg.ssid.c_str(), settings::masked(gCfg.apiKey).c_str(), settings::masked(gCfg.sttKey).c_str(),
                gCfg.petName.c_str(), gCfg.language.c_str());
  if (oldNets != wifiSignature(gCfg)) {
    // Stay on the current network if it is still known with the same password.
    bool keep = false;
    if (WiFi.status() == WL_CONNECTED) {
      const String cur = WiFi.SSID();
      for (int i = 0; i < nets; ++i) keep |= ss[i] == cur && oldNets.indexOf(cur + '\n' + pp[i] + '\n') >= 0;
    }
    if (!keep) {
      if (!portal::apMode()) WiFi.disconnect(false, false);
      gLastWifiAttemptMs = 0;
    }
  }
}

// Picks the network to join: the strongest known one in range (a scan, only
// when more than one is saved), otherwise the next one in turn (hidden SSIDs).
int pickNetwork(const String* ss, int n) {
  if (n <= 1) return 0;
  static int rotate = 0;
  const int found = WiFi.scanNetworks(false, true);   // ~2 s, AI task only
  int best = -1, bestRssi = -1000;
  for (int j = 0; j < found; ++j) {
    const String id = WiFi.SSID(j);
    for (int k = 0; k < n; ++k) {
      if (id == ss[k] && WiFi.RSSI(j) > bestRssi) {
        best = k;
        bestRssi = WiFi.RSSI(j);
      }
    }
  }
  WiFi.scanDelete();
  if (best >= 0) {
    Serial.printf("[ai] wifi scan: %d networks, best known '%s' %d dBm\n", found, ss[best].c_str(), bestRssi);
    return best;
  }
  Serial.printf("[ai] wifi scan: %d networks, none known in range - trying in turn\n", found);
  return rotate++ % n;
}

void serviceWifi(uint32_t now) {
  if (portal::apMode()) {
    setNet(NetStatus::SetupAp);
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    const NetStatus want =
        (int32_t)(gBackoffUntilMs - now) > 0 ? NetStatus::Backoff : NetStatus::Online;
    if (!gWasConnected) {
      gWasConnected = true;
      Serial.printf("[ai] wifi up on '%s': %s RSSI %d dBm\n", WiFi.SSID().c_str(),
                    WiFi.localIP().toString().c_str(), WiFi.RSSI());
      clk::startNtp(gCfg.tz.c_str());
      portal::onStationUp();
    }
    if (gPet.snapshot().net != want) setNet(want);
    return;
  }
  gWasConnected = false;
  String ss[kMaxWifi], pp[kMaxWifi];
  const int n = settings::wifiList(gCfg, ss, pp);
  if (n == 0) {
    setNet(NetStatus::Offline);
    return;
  }
  if (gLastWifiAttemptMs == 0 || now - gLastWifiAttemptMs > kWifiRetryMs) {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    WiFi.setHostname(WEB_HOSTNAME);
    setNet(NetStatus::Connecting);
    const int k = pickNetwork(ss, n);
    Serial.printf("[ai] wifi connecting to '%s' (%d/%d)...\n", ss[k].c_str(), k + 1, n);
    WiFi.begin(ss[k].c_str(), pp[k].c_str());
    gLastWifiAttemptMs = millis();
  }
}

// Events the pet refuses at night without bothering Claude.
bool nightRefuses(PetEvent ev) {
  return ev == PetEvent::Play || ev == PetEvent::Walk || ev == PetEvent::ButtonPress ||
         ev == PetEvent::CheckIn || ev == PetEvent::Trick || ev == PetEvent::Gift ||
         ev == PetEvent::Welcome;
}

bool italian() { return gCfg.language != "en"; }

// ---- Assistant actions -------------------------------------------------------------------
// Adds what the owner asked for; returns a short description for Claude
// ("note saved: ...") and a local confirmation line for the offline brain.
bool doAction(Intent::Type type, const char* text, time_t at, String& done, String& local) {
  if (!text || !*text) return false;
  const bool it = italian();
  char hm[8] = "";
  if (type == Intent::Reminder) {
    if (!at || at < time(nullptr) - 60) return false;
    tm lt;
    localtime_r(&at, &lt);
    snprintf(hm, sizeof(hm), "%02d:%02d", lt.tm_hour, lt.tm_min);
  }
  switch (type) {
    case Intent::Note:
      if (assist::add(assist::List::Notes, text) < 0) return false;
      done = String("note saved: ") + text;
      local = String(it ? "Fatto! Ho preso nota: " : "Done! Noted: ") + text;
      break;
    case Intent::Todo:
      if (assist::add(assist::List::Todo, text) < 0) return false;
      done = String("added to to-do list: ") + text;
      local = String(it ? "Segnato tra le cose da fare: " : "Added to your to-dos: ") + text;
      break;
    case Intent::Shopping: {
      // One item per line.
      String all = text, list;
      int start = 0, n = 0;
      while (start <= (int)all.length()) {
        int nl = all.indexOf('\n', start);
        if (nl < 0) nl = all.length();
        String item = all.substring(start, nl);
        item.trim();
        if (item.length() && assist::add(assist::List::Shopping, item.c_str()) >= 0) {
          if (n++) list += ", ";
          list += item;
        }
        start = nl + 1;
      }
      if (!n) return false;
      done = "added to shopping list: " + list;
      local = String(it ? "In lista della spesa: " : "On the shopping list: ") + list;
      break;
    }
    case Intent::Reminder: {
      if (assist::add(assist::List::Reminders, text, at) < 0) return false;
      tm lt;
      localtime_r(&at, &lt);
      tm nowTm;
      const time_t now = time(nullptr);
      localtime_r(&now, &nowTm);
      const bool tomorrow = lt.tm_yday != nowTm.tm_yday;
      done = String("reminder set ") + (tomorrow ? "tomorrow " : "today ") + hm + ": " + text;
      local = String(it ? "Ti avviso " : "I'll remind you ") +
              (tomorrow ? (it ? "domani " : "tomorrow ") : "") + (it ? "alle " : "at ") + hm +
              ": " + text;
      break;
    }
    default:
      return false;
  }
  progress::track(progress::Metric::Note);
  Serial.printf("[assist] %s\n", done.c_str());
  return true;
}

Intent::Type actionFromString(const char* t) {
  if (!strcmp(t, "note")) return Intent::Note;
  if (!strcmp(t, "todo")) return Intent::Todo;
  if (!strcmp(t, "shopping")) return Intent::Shopping;
  if (!strcmp(t, "reminder")) return Intent::Reminder;
  return Intent::None;
}

// Facts for the morning briefing (sent to Claude, the UI draws its own card).
String briefingFacts() {
  String b;
  const weather::Now w = weather::get();
  if (w.valid) {
    char buf[64];
    snprintf(buf, sizeof(buf), "weather %s %d-%d C rain %d%%; ", weather::skyName(w.sky, false),
             (int)lroundf(w.tmin), (int)lroundf(w.tmax), w.rainProb);
    b += buf;
  }
  cal::Event ev[4];
  const int n = cal::upcoming(ev, 4, true);
  if (n) {
    b += "events: ";
    for (int i = 0; i < n; ++i) {
      tm lt;
      localtime_r(&ev[i].start, &lt);
      char buf[64];
      if (ev[i].allDay) snprintf(buf, sizeof(buf), "%s (all day); ", ev[i].title);
      else snprintf(buf, sizeof(buf), "%02d:%02d %s; ", lt.tm_hour, lt.tm_min, ev[i].title);
      b += buf;
    }
  } else {
    b += "no events today; ";
  }
  b += String("open to-dos: ") + assist::count(assist::List::Todo) + "; ";
  b += String("shopping items: ") + assist::count(assist::List::Shopping);
  if (motion::present() && motion::stepsYesterday() > 0) {
    b += String("; steps yesterday: ") + motion::stepsYesterday() + " (goal " + motion::stepGoal() + ")";
  }
  return b;
}

void careReward(PetEvent ev, bool helped) {
  if (!helped) return;
  using progress::Metric;
  switch (ev) {
    case PetEvent::Feed: progress::track(Metric::Feed); break;
    case PetEvent::Walk: progress::track(Metric::Walk); break;
    case PetEvent::Bath: progress::track(Metric::Bath); break;
    case PetEvent::Pet: progress::track(Metric::Pet); break;
    case PetEvent::Trick: progress::track(Metric::Trick); break;
    default: return;
  }
  progress::addCoins(1);  // a golden kibble for every bit of care
}

uint32_t xpFor(PetEvent ev) {
  switch (ev) {
    case PetEvent::Feed: return 5;
    case PetEvent::Play: return 8;
    case PetEvent::Pet: return 3;
    case PetEvent::Walk: return 12;
    case PetEvent::Bath: return 6;
    case PetEvent::Voice: return 4;
    case PetEvent::Trick: return 4;
    case PetEvent::Vet: return 5;
    default: return 0;
  }
}

Activity sceneFor(PetEvent ev, const ClaudeResult& r) {
  // Claude may refuse (e.g. too tired to play): no scene if it did not help.
  switch (ev) {
    case PetEvent::Feed: return r.delta_hunger < 0 ? Activity::Eat : Activity::None;
    case PetEvent::Play: return r.delta_happiness > 0 ? Activity::Play : Activity::None;
    case PetEvent::Walk: return r.delta_happiness > 0 ? Activity::Walk : Activity::None;
    case PetEvent::Bath: return r.delta_hygiene > 0 ? Activity::Bath : Activity::None;
    case PetEvent::Voice: return Activity::Talk;
    case PetEvent::Trick: return r.delta_happiness >= 0 ? Activity::Trick : Activity::None;
    case PetEvent::Vet: return Activity::Vet;
    case PetEvent::Welcome: return Activity::Welcome;
    case PetEvent::Gift: return Activity::Gift;
    default: return Activity::None;
  }
}

void logDiary(PetEvent ev, const char* said, bool fromClaude) {
  const PetState s = gPet.snapshot();
  diary::logReply(eventToString(ev), said, s.last_reply, s, fromClaude);
}

void offline(PetEvent ev, FallbackReason why, int value, const char* said,
             const char* localLine = nullptr) {
  gFallbacks++;
  if (localLine && *localLine) {
    // An assistant action already happened: confirm it instead of a generic line.
    gPet.applyReaction(0, 2, 0, 0, Mood::Happy, localLine, Activity::Talk, 4);
    gPet.modify([why](PetState& s) { s.last_fallback = why; });
  } else {
    gPet.applyOfflineReaction(ev, why, value);
  }
  logDiary(ev, said, false);
  sfx::play(ev == PetEvent::Trick ? sfx::Id::Trick : sfx::Id::Reply);
}

// Rewards and follow-ups common to Claude and offline replies.
void afterEvent(PetEvent ev, uint32_t sceneBefore) {
  const PetState s = gPet.snapshot();
  const bool helped = ev == PetEvent::Pet || s.activity_until_ms != sceneBefore;
  careReward(ev, helped);
  if (ev == PetEvent::Vet) progress::spend(10);  // the vet is cheap, and gives credit
  if (ev == PetEvent::Gift) progress::addCoins(5);
  if (ev == PetEvent::Morning) gPet.modify([](PetState& st) { st.briefing_seq++; });
}

void handleEvent(const EventMsg& m) {
  const uint32_t now = millis();
  PetEvent ev = m.ev;
  AskContext ctx;
  ctx.event = ev;
  ctx.value = m.value;
  ctx.game = m.game[0] ? m.game : nullptr;
  ctx.night = companion::night();
  ctx.evening = companion::evening();
  if (ev == PetEvent::Trick) ctx.trick = (uint8_t)m.value;
  String actionDone, localLine, briefing;
  const uint32_t sceneBefore = gPet.snapshot().activity_until_ms;
  if (ev == PetEvent::Morning) {
    briefing = briefingFacts();
    ctx.briefing = briefing.c_str();
  }

  // ---- Voice: speech-to-text first ------------------------------------------------
  String said;
  if (ev == PetEvent::Voice && m.value == 1) {
    said = gTyped;
    gPet.modify([&](PetState& s) { strlcpy(s.last_said, gTyped, sizeof(s.last_said)); });
    ctx.said = said.c_str();
  } else if (ev == PetEvent::Voice) {
    if (WiFi.status() != WL_CONNECTED) {
      voice::release();
      offline(ev, FallbackReason::NoWifi, 0, nullptr);
      return;
    }
    gPet.modify([](PetState& s) { s.thinking = true; });
    String err;
    gSttCalls++;
    const bool ok = voice::transcribe(gCfg.sttKey, gCfg.language, said, err);
    if (!ok) {
      Serial.printf("[voice] failed: %s\n", err.c_str());
      gLastError = "STT: " + err;
      gPet.modify([](PetState& s) {
        s.thinking = false;
        s.last_said[0] = 0;
      });
      offline(ev, FallbackReason::BadResponse, 0, nullptr);
      return;
    }
    gPet.modify([&](PetState& s) {
      sanitizeText(said.c_str(), s.last_said, sizeof(s.last_said), PET_SAID_BYTES / 2);
    });
    ctx.said = said.c_str();
  }

  // ---- Local understanding: name, tricks, notes, lists, reminders -------------------
  if (ev == PetEvent::Voice && said.length()) {
    const Intent in = intents::parse(said, gCfg.petName);
    switch (in.type) {
      case Intent::NameCall: {
        gPet.modify([](PetState& s) { s.thinking = false; });
        const bool it = italian();
        static const char* const kIt[] = {"Bau! Eccomi!", "Mi hai chiamata? Sono qui!",
                                          "Presente! Scodinzolo!"};
        static const char* const kEn[] = {"Woof! Here I am!", "You called? I'm here!",
                                          "Present! Tail wagging!"};
        const int i = millis() % 3;
        gPet.applyReaction(0, 4, 0, 0, Mood::Happy, it ? kIt[i] : kEn[i], Activity::Talk, 1);
        sfx::play(sfx::Id::Bark);
        logDiary(ev, ctx.said, false);
        return;
      }
      case Intent::Relax: {
        gPet.modify([](PetState& s) { s.thinking = false; });
        const bool it = italian();
        char line[96];
        if (in.value >= relax::kSoundCount) {
          relax::request(relax::Sound::Count);
          strlcpy(line, it ? "Ok, spengo i suoni. Sogni d'oro!" : "Okay, sounds off. Sweet dreams!", sizeof(line));
        } else {
          const relax::Sound snd = (relax::Sound)in.value;
          relax::request(snd);
          snprintf(line, sizeof(line), it ? "Metto: %s. Rilassati con me..." : "Playing: %s. Relax with me...",
                   relax::name(snd, it));
        }
        gPet.applyReaction(0, 2, 0, 0, Mood::Sleepy, line, Activity::Talk, 1);
        logDiary(ev, ctx.said, false);
        return;
      }
      case Intent::DoTrick:
        ev = PetEvent::Trick;
        ctx.event = ev;
        ctx.trick = (uint8_t)in.trick;
        break;
      case Intent::Note:
      case Intent::Shopping:
      case Intent::Todo:
      case Intent::Reminder:
        doAction(in.type, in.text.c_str(), in.at, actionDone, localLine);
        if (actionDone.length()) ctx.actionDone = actionDone.c_str();
        break;
      default:
        break;
    }
  }
  const int offValue = ev == PetEvent::Trick ? ctx.trick : m.value;

  FallbackReason why = FallbackReason::None;
  if (ctx.night && nightRefuses(ev)) why = FallbackReason::Night;
  else if (!gClaude->hasApiKey()) why = FallbackReason::NoApiKey;
  else if (WiFi.status() != WL_CONNECTED) why = FallbackReason::NoWifi;
  else if ((int32_t)(gBackoffUntilMs - now) > 0) why = FallbackReason::RateLimited;
  else if (gLastCallMs && now - gLastCallMs < CLAUDE_MIN_INTERVAL_MS) why = FallbackReason::RateLimited;
  if (why != FallbackReason::None) {
    gPet.modify([](PetState& s) { s.thinking = false; });
    offline(ev, why, offValue, ctx.said, localLine.c_str());
    afterEvent(ev, sceneBefore);
    return;
  }

  gPet.modify([](PetState& s) { s.thinking = true; });
  const PetState snap = gPet.snapshot();
  gLastCallMs = now;
  gCalls++;
  ClaudeResult r = gClaude->ask(snap, ctx);
  gLastHttp = r.http_status;

  if (r.ok) {
    Serial.printf("[claude] %s 200 in %lu ms (%lu/%lu tok) %s dH=%d dHa=%d dE=%d dHy=%d wish=%s: %s\n",
                  eventToString(ev), (unsigned long)r.latency_ms, (unsigned long)r.input_tokens,
                  (unsigned long)r.output_tokens, moodToString(r.mood), r.delta_hunger,
                  r.delta_happiness, r.delta_energy, r.delta_hygiene, wishToString(r.wish), r.reply);
    const Activity scene = sceneFor(ev, r);
    gPet.applyReaction(r.delta_hunger, r.delta_happiness, r.delta_energy, r.delta_hygiene, r.mood,
                       r.reply, scene, xpFor(ev));
    if (r.answer[0]) gPet.setAnswer(r.answer);
    // Claude understood an assistant request the local parser missed.
    const Intent::Type act = actionFromString(r.actionType);
    if (act != Intent::None && !ctx.actionDone && r.actionText[0]) {
      String d, l;
      const time_t at = act == Intent::Reminder ? intents::parseWhen(r.actionWhen) : 0;
      if (!doAction(act, r.actionText, at, d, l)) {
        Serial.printf("[assist] could not apply Claude action %s '%s' when='%s'\n", r.actionType,
                      r.actionText, r.actionWhen);
      }
    }
    if (r.remember[0]) {
      Serial.printf("[claude] remembering: %s\n", r.remember);
      gPet.remember(r.remember);
    }
    gPet.modify([&](PetState& s) {
      s.thinking = false;
      s.last_fallback = FallbackReason::None;
      s.wish = r.wish;
      if (ev == PetEvent::Walk && r.delta_happiness > 0) s.last_walk_age = s.age_minutes;
      if (ev == PetEvent::Trick && scene == Activity::Trick) {
        s.trick = ctx.trick;
        s.tricks_done++;
      }
      if (ev == PetEvent::Vet) {
        s.sick = false;
        s.sick_minutes = 0;
      }
    });
    logDiary(ev, ctx.said, true);
    sfx::play(ev == PetEvent::Trick ? sfx::Id::Trick : sfx::Id::Reply);
    afterEvent(ev, sceneBefore);
    return;
  }

  Serial.printf("[claude] FAILED (%s) after %lu ms: %s\n", fallbackToString(r.fail),
                (unsigned long)r.latency_ms, r.error.c_str());
  gLastError = r.error;
  if (r.fail == FallbackReason::RateLimited) {
    gBackoffUntilMs = millis() + r.retry_after_s * 1000UL;
    setNet(NetStatus::Backoff);
  }
  gPet.modify([](PetState& s) { s.thinking = false; });
  offline(ev, r.fail, offValue, ctx.said, localLine.c_str());
  afterEvent(ev, sceneBefore);
}

void taskMain(void*) {
  gClaude = new ClaudeClient();
  WiFi.persistent(false);  // credentials live in our own NVS namespace
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(true);
  reloadSettings();

  gLastCheckInMs = millis();
  gLastStatsMs = millis();
  for (;;) {
    EventMsg msg;
    const bool got = xQueueReceive(gQueue, &msg, pdMS_TO_TICKS(500)) == pdTRUE;
    const uint32_t now = millis();

    if (settings::revision() != gSettingsRev) reloadSettings();
    serviceWifi(now);
    clk::service();
    if (got) handleEvent(msg);
    const bool online = WiFi.status() == WL_CONNECTED && !portal::apMode();
    weather::service(now, online && clk::valid());
    cal::service(now, online && clk::valid());
    assist::saveIfDirty();

    // Spontaneous check-ins: daytime only, never while the user is busy.
    if (WiFi.status() == WL_CONNECTED && !companion::night() &&
        companion::pomoState() != companion::Pomo::Work &&
        now - gLastCheckInMs > CHECKIN_INTERVAL_MS) {
      gLastCheckInMs = now;
      EventMsg c{PetEvent::CheckIn, 0, {0}};
      handleEvent(c);
    }
    if (now - gLastStatsMs > STATS_SAMPLE_MS) {
      gLastStatsMs = now;
      diary::sampleStats(gPet.snapshot());
    }
    gPet.saveIfDue(millis());  // flash writes happen on core 0, never in the UI
  }
}

}  // namespace

bool begin() {
  gQueue = xQueueCreate(AI_QUEUE_LEN, sizeof(EventMsg));
  if (!gQueue) return false;
  // A long calendar download steps aside as soon as you talk or something is queued.
  cal::setBusyCheck([]() -> bool {
    return uxQueueMessagesWaiting(gQueue) > 0 || voice::recording() || voice::busy();
  });
  return xTaskCreatePinnedToCore(taskMain, "ai", AI_TASK_STACK, nullptr, AI_TASK_PRIO, &gTask,
                                 AI_TASK_CORE) == pdPASS;
}

bool post(PetEvent ev, int value, const char* game) {
  if (!gQueue) return false;
  EventMsg m{ev, value, {0}};
  if (game) strlcpy(m.game, game, sizeof(m.game));
  if (xQueueSend(gQueue, &m, 0) != pdTRUE) {
    log_w("AI queue full, dropping %s", eventToString(ev));
    return false;
  }
  gPet.modify([](PetState& s) { s.last_interaction_ms = millis(); });
  return true;
}

bool postSimple(PetEvent ev, int value) { return post(ev, value, nullptr); }

bool postText(const char* said) {
  sanitizeText(said, gTyped, sizeof(gTyped), PET_SAID_BYTES / 2);
  return post(PetEvent::Voice, 1, nullptr);
}

void printStatus() {
  const PetState s = gPet.snapshot();
  const Settings c = settings::get();
  Serial.println(F("------------------------------ status ------------------------------"));
  Serial.printf("Firmware   : " APP_NAME " " FW_VERSION "\n");
  Serial.printf("PSRAM      : %s, %u KB total, %u KB free\n", psramFound() ? "OK" : "MISSING",
                (unsigned)(ESP.getPsramSize() / 1024), (unsigned)(ESP.getFreePsram() / 1024));
  Serial.printf("Heap (int) : %u KB free, largest block %u KB\n",
                (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
  if (portal::apMode()) {
    Serial.printf("Wi-Fi      : SETUP access point '%s' (password on screen) -> http://192.168.4.1\n",
                  portal::apSsid().c_str());
  } else {
    String ss[kMaxWifi], pp[kMaxWifi];
    const int n = settings::wifiList(c, ss, pp);
    Serial.printf("Wi-Fi      : %s ssid='%s' ip=%s rssi=%d\n",
                  WiFi.status() == WL_CONNECTED ? "CONNECTED" : "down",
                  WiFi.status() == WL_CONNECTED ? WiFi.SSID().c_str() : c.ssid.c_str(),
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
    for (int i = 0; i < n; ++i)
      Serial.printf("  known %d  : '%s' %s\n", i + 1, ss[i].c_str(), pp[i].length() ? "(password)" : "(open)");
  }
  Serial.printf("Web panel  : %s\n", portal::panelInfo().c_str());
  Serial.printf("Motion     : %s, steps today %u, yesterday %u\n", motion::chipName(),
                (unsigned)motion::stepsToday(), (unsigned)motion::stepsYesterday());
  tm t;
  if (clk::localTime(t)) {
    Serial.printf("Clock      : %02d:%02d %s%s\n", t.tm_hour, t.tm_min,
                  companion::night() ? "(night)" : "(day)", companion::evening() ? " bedtime soon" : "");
  } else {
    Serial.println(F("Clock      : not set yet (needs NTP or RTC)"));
  }
  Serial.printf("Claude key : %s  model %s\n", settings::masked(c.apiKey).c_str(), CLAUDE_MODEL);
  Serial.printf("STT key    : %s  mic %s\n", settings::masked(c.sttKey).c_str(),
                voice::available() ? "buffer ok" : "unavailable");
  Serial.println(F("TLS        : verified, ESP-IDF certificate bundle (esp_http_client)"));
  Serial.printf("Calls      : %lu Claude, %lu STT, %lu offline replies, last HTTP %d\n",
                (unsigned long)gCalls, (unsigned long)gSttCalls, (unsigned long)gFallbacks, gLastHttp);
  if (gLastError.length()) Serial.printf("Last error : %s\n", gLastError.c_str());
  const uint8_t lvl = levelForXp(s.xp);
  Serial.printf("Pet        : %s Lv.%u (%s) xp=%lu  hunger=%u happy=%u energy=%u hygiene=%u mood=%s%s\n",
                c.petName.c_str(), lvl, stageName(stageForLevel(lvl)), (unsigned long)s.xp,
                s.hunger, s.happiness, s.energy, s.hygiene, moodToString(s.mood),
                s.asleep ? " (asleep)" : "");
  Serial.printf("Bond       : %u/100%s, tricks %u\n", s.bond, s.sick ? "  SICK" : "",
                s.tricks_done);
  const progress::State pg = progress::get();
  Serial.printf("Coins      : %lu (streak %u days)\n", (unsigned long)pg.coins, pg.streak);
  const weather::Now w = weather::get();
  if (w.valid) {
    Serial.printf("Weather    : %s %s %.1f C (%.0f..%.0f, rain %u%%)\n", w.city,
                  weather::skyName(w.sky, true), w.temp, w.tmin, w.tmax, w.rainProb);
  } else {
    Serial.printf("Weather    : %s\n", c.city.length() ? "not loaded yet" : "set a city in the web panel");
  }
  Serial.printf("Calendar   : %s\n", cal::status().c_str());
  Serial.printf("Notebook   : %d notes, %d shopping, %d to-dos, %d reminders\n",
                assist::count(assist::List::Notes), assist::count(assist::List::Shopping),
                assist::count(assist::List::Todo), assist::count(assist::List::Reminders));
  for (uint8_t i = 0; i < s.fact_count; ++i) Serial.printf("Memory %u   : %s\n", i + 1, s.facts[i]);
  Serial.printf("Last reply : \"%s\" (fallback: %s)\n", s.last_reply,
                fallbackToString(s.last_fallback));
  Serial.printf("AI stack   : %u bytes high-water free\n",
                gTask ? (unsigned)uxTaskGetStackHighWaterMark(gTask) : 0u);
}

}  // namespace ai
