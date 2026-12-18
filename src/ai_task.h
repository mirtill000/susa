// -----------------------------------------------------------------------------
//  ai_task.h - core-0 FreeRTOS task: Wi-Fi, Claude calls, offline fallback,
//  NVS persistence. The UI only ever talks to it through a queue.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

#include "pet_state.h"

namespace ai {

// Creates the event queue and starts the task pinned to AI_TASK_CORE.
bool begin();

// Non-blocking; safe from any task. Returns false if the queue is full.
bool post(PetEvent ev);

// Credentials provisioning (serial console). Stored in NVS namespace "creds",
// they override the compile-time values from secrets.h.
void setWifiCredentials(const String& ssid, const String& password);
void setApiKey(const String& key);
void clearStoredCredentials();

// Prints Wi-Fi / TLS / key / heap diagnostics to Serial.
void printStatus();

}  // namespace ai
