// Host stub (tools/screen_preview only): just enough of the ESP32/Arduino API
// for the UI code to compile on a PC.
#pragma once
#include <stdint.h>
typedef void* SemaphoreHandle_t;
typedef void* QueueHandle_t;
typedef void* TaskHandle_t;
#define portMAX_DELAY 0xFFFFFFFF
#define pdTRUE 1
inline void* xSemaphoreCreateMutex() { return (void*)1; }
inline int xSemaphoreTake(void*, uint32_t) { return 1; }
inline int xSemaphoreGive(void*) { return 1; }
