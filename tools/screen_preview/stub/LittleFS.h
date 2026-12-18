#pragma once
#include <Arduino.h>
struct LittleFSStub { bool exists(const String&) { return false; } };
extern LittleFSStub LittleFS;
