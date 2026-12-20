// -----------------------------------------------------------------------------
//  config.h - compile-time defaults of CavieBuddy.
//  Most user-facing options (Wi-Fi, keys, pet name, language, time zone, night
//  window, reminders) are set from the phone via the web portal and stored in
//  NVS; the values here are only the factory defaults.
// -----------------------------------------------------------------------------
#pragma once

// ---- Secrets (git-ignored, optional) ---------------------------------------------
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif
#ifndef ANTHROPIC_API_KEY
#define ANTHROPIC_API_KEY ""
#endif
#ifndef STT_API_KEY
#define STT_API_KEY ""
#endif

// ---- Identity ------------------------------------------------------------------
#define APP_NAME "CavieBuddy"
#define PET_DEFAULT_NAME "Pepita"
#define PET_BREED "Cavalier King Charles"
// Language hint given to Claude: "it", "en" or "it+en".
#define PET_DEFAULT_LANGUAGE "it"
#define FW_VERSION "3.10.0"

// ---- Time ------------------------------------------------------------------------
// POSIX TZ string (Europe/Rome). Editable from the web portal.
#define DEFAULT_TZ "CET-1CEST,M3.5.0,M10.5.0/3"
#define NTP_SERVER_1 "pool.ntp.org"
#define NTP_SERVER_2 "time.google.com"
// Night window (minutes after midnight): the pet sleeps, the screen dims and
// Claude is not called for automatic check-ins.
#define DEFAULT_NIGHT_START (22 * 60 + 30)
#define DEFAULT_NIGHT_END (7 * 60)
#define EVENING_YAWN_MIN 45          // sleepy this long before bedtime

// ---- Claude Messages API ---------------------------------------------------------
// Change the model here only - the client logic does not depend on it.
//   claude-haiku-5-5 : current fast/cheap Haiku (default)
//   claude-haiku-4-5 : previous Haiku -> also set CLAUDE_EFFORT to ""
//   claude-sonnet-5-5 / claude-opus-5-5 : smarter, slower, pricier. Opus 5.5
//                      cannot disable thinking -> CLAUDE_DISABLE_THINKING 0 and
//                      a larger CLAUDE_MAX_TOKENS (e.g. 2048).
#define CLAUDE_MODEL "claude-haiku-5-5"
#define CLAUDE_API_URL "https://api.anthropic.com/v1/messages"
#define CLAUDE_API_VERSION "2023-06-01"
#define CLAUDE_MAX_TOKENS 480
#define CLAUDE_DISABLE_THINKING 1
#define CLAUDE_EFFORT "low"           // "" = don't send output_config.effort
#define CLAUDE_STRUCTURED_OUTPUT 1    // json_schema structured outputs
#define CLAUDE_HISTORY_TURNS 2        // rolling memory sent in messages[]
#define CLAUDE_HTTP_TIMEOUT_MS 20000
#define CLAUDE_MIN_INTERVAL_MS 2500
#define CLAUDE_DEFAULT_BACKOFF_S 60
#define CHECKIN_INTERVAL_MS (20UL * 60UL * 1000UL)

// ---- Speech-to-text (voice chat) ---------------------------------------------------
// Claude's API does not take audio, so speech is transcribed first. Default:
// Deepgram pre-recorded API (raw WAV body, "Authorization: Token <key>").
#define STT_URL_BASE "https://api.deepgram.com/v1/listen?model=nova-3&smart_format=true&language="
#define STT_AUTH_PREFIX "Token "
#define VOICE_SAMPLE_RATE 16000
#define VOICE_MAX_SECONDS 6
#define VOICE_CHUNK_SAMPLES 1600     // 100 ms per Mic.record() call

// ---- FreeRTOS layout ---------------------------------------------------------------
#define AI_TASK_STACK 16384
#define AI_TASK_PRIO 1
#define AI_TASK_CORE 0
#define UI_TASK_STACK 16384
#define UI_TASK_PRIO 2
#define UI_TASK_CORE 1
#define WEB_TASK_STACK 8192
#define WEB_TASK_PRIO 1
#define WEB_TASK_CORE 0
#define AI_QUEUE_LEN 4

// ---- Game rules ------------------------------------------------------------------------
#define DECAY_INTERVAL_MS 60000UL    // one "pet minute"
#define PERSIST_INTERVAL_MS 300000UL // NVS write at most every 5 min
#define LOW_STAT_THRESHOLD 20
#define LOW_STAT_ALERT_COOLDOWN_MS 600000UL
#define ACTIVITY_SCENE_MS 9000UL     // how long play/walk/bath scenes last
#define MAX_FACTS 4                  // things the pet remembers about you
#define FACT_MAX_CHARS 40

// ---- Reminders / Pomodoro ------------------------------------------------------------------
#define DEFAULT_REMINDER_MIN 60      // water / stretch reminder, 0 = off
#define DEFAULT_POMO_WORK_MIN 25
#define DEFAULT_POMO_BREAK_MIN 5

// ---- Display / UI ----------------------------------------------------------------------------
#define UI_TARGET_FPS 30
#define UI_SAFE_RADIUS 200           // everything drawn stays inside this radius
#define UI_BRIGHTNESS_ACTIVE 180         // medium (settings: brightness)
#define UI_BRIGHTNESS_LOW 90
#define UI_BRIGHTNESS_HIGH 255
#define UI_BRIGHTNESS_DIM 40
#define UI_BRIGHTNESS_NIGHT 12
#define UI_DIM_AFTER_MS 45000UL
#define CLIP_DIR "/clips"            // LittleFS path (project folder data/clips)
#define CLIP_FPS 12
#define CLIP_MAX_SIZE 320

// ---- Web portal / OTA / diary ------------------------------------------------------------------
#define WEB_HOSTNAME "caviebuddy"    // http://caviebuddy.local
#define AP_SSID_PREFIX "CavieBuddy-"
#define DIARY_PATH "/diary.jsonl"
#define DIARY_OLD_PATH "/diary.old"
#define DIARY_MAX_BYTES (256 * 1024)
#define STATS_PATH "/stats.csv"
#define STATS_MAX_BYTES (128 * 1024)
#define STATS_SAMPLE_MS (15UL * 60UL * 1000UL)

// ---- Audio -----------------------------------------------------------------------------------
#define SFX_VOLUME 140               // 0..255
