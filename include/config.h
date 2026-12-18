// -----------------------------------------------------------------------------
//  config.h - every tunable of the firmware in one place.
// -----------------------------------------------------------------------------
#pragma once

// ---- Secrets (git-ignored) ---------------------------------------------------
// The project still compiles without include/secrets.h: credentials can then be
// provisioned at runtime over the USB serial console and are stored in NVS.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#warning "include/secrets.h not found - using empty credentials (provision via serial: wifi/key commands)"
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#define ANTHROPIC_API_KEY ""
#endif

// ---- Pet identity --------------------------------------------------------------
#define PET_NAME "Susa"
// Language hint given to Claude: "it", "en" or "it+en" (mixed).
#define PET_LANGUAGE "it+en"

// ---- Claude Messages API ---------------------------------------------------------
// Change the model here only - the client logic does not depend on it.
//   claude-haiku-5-5 : current fast/cheap Haiku (default)
//   claude-haiku-4-5 : previous Haiku -> also set CLAUDE_EFFORT to ""
//                      (effort is rejected there)
//   claude-sonnet-5-5 / claude-opus-5-5 : smarter, slower, pricier. Opus 5.5
//                      cannot disable thinking -> set CLAUDE_DISABLE_THINKING 0
//                      and raise CLAUDE_MAX_TOKENS (e.g. 2048).
#define CLAUDE_MODEL "claude-haiku-5-5"
#define CLAUDE_API_HOST "api.anthropic.com"
#define CLAUDE_API_URL "https://api.anthropic.com/v1/messages"
#define CLAUDE_API_VERSION "2023-06-01"
#define CLAUDE_MAX_TOKENS 180

// Haiku 5.5 thinks by default; with a 180-token budget we want every token for
// the JSON answer, so thinking is disabled (allowed at effort <= high).
#define CLAUDE_DISABLE_THINKING 1
// output_config.effort ("low" | "medium" | "high"). Empty string = don't send.
#define CLAUDE_EFFORT "low"
// 1 = send output_config.format json_schema (structured outputs) so the API
// guarantees the JSON shape. The system prompt also demands strict JSON and the
// parser strips ``` fences, so 0 still works with models lacking the feature.
#define CLAUDE_STRUCTURED_OUTPUT 1

// Rolling conversation memory: last N (user, assistant) turns sent in
// messages[]. Each turn is ~250 bytes of PSRAM. 0 = single-turn payload.
#define CLAUDE_HISTORY_TURNS 2

#define CLAUDE_CONNECT_TIMEOUT_MS 8000
#define CLAUDE_HTTP_TIMEOUT_MS 20000
// Minimum spacing between two API calls; events arriving faster are answered
// by the offline brain so the pet always reacts instantly.
#define CLAUDE_MIN_INTERVAL_MS 2500
// Back-off after HTTP 429 / 529 when the server sends no retry-after header.
#define CLAUDE_DEFAULT_BACKOFF_S 60
// Automatic "how are you?" check-in while online.
#define CHECKIN_INTERVAL_MS (15UL * 60UL * 1000UL)

// ---- FreeRTOS layout ---------------------------------------------------------------
#define AI_TASK_STACK 16384
#define AI_TASK_PRIO 1
#define AI_TASK_CORE 0
#define UI_TASK_STACK 12288
#define UI_TASK_PRIO 2
#define UI_TASK_CORE 1
#define AI_QUEUE_LEN 4

// ---- Game rules ----------------------------------------------------------------------
#define DECAY_INTERVAL_MS 60000UL   // one "pet minute"
#define DECAY_HUNGER 2              // per minute (hunger rises)
#define DECAY_HAPPINESS 1           // per minute
#define DECAY_ENERGY 1              // per minute (awake)
#define SLEEP_ENERGY_REGEN 3        // per minute while sleepy & untouched
#define PERSIST_INTERVAL_MS 300000UL // NVS write at most every 5 min
#define LOW_STAT_THRESHOLD 20
#define LOW_STAT_ALERT_COOLDOWN_MS 300000UL

// ---- Display / UI --------------------------------------------------------------------
#define UI_TARGET_FPS 30
#define UI_SAFE_RADIUS 200          // everything drawn stays inside this radius
#define UI_BRIGHTNESS_ACTIVE 180
#define UI_BRIGHTNESS_DIM 40
#define UI_DIM_AFTER_MS 45000UL
#define CLIP_DIR "/clips"           // LittleFS path (project folder data/clips)
#define CLIP_FPS 12
#define CLIP_MAX_SIZE 320           // clips are 240x240 or 320x320, centred

// ---- Audio -----------------------------------------------------------------------------
#define SFX_VOLUME 140              // 0..255
