#include <Arduino.h>
#include <M5Unified.h>
#include <LittleFS.h>
#include <chrono>
#include "mjpeg_player.h"
#include "audio_sfx.h"
SerialStub Serial; EspStub ESP; LittleFSStub LittleFS; M5Stub M5;
uint32_t gFakeMs = 100000;
uint32_t millis() { return gFakeMs; }
uint32_t micros() { return gFakeMs * 1000; }
bool MjpegPlayer::begin(size_t) { return false; }
bool MjpegPlayer::open(const char*) { return false; }
void MjpegPlayer::close() {}
bool MjpegPlayer::drawNextFrame(lgfx::LGFXBase*, int, int) { return false; }
namespace sfx { void play(Id) {} }
MjpegPlayer::~MjpegPlayer() {}
