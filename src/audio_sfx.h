// -----------------------------------------------------------------------------
//  audio_sfx.h - tiny non-blocking chime sequencer on M5.Speaker (ES8311 + I2S).
//  play() may be called from any task; update() runs in the UI task and
//  starts the next note when the previous one is due. Nothing ever blocks.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace sfx {

enum class Id : uint8_t { Click = 0, Feed, Play, Pet, Reply, LowStat, Boot };

void begin();
void play(Id id);           // thread-safe, drops the request if busy queue
void update(uint32_t nowMs); // call every frame from the UI task
void setMuted(bool muted);
bool muted();

}  // namespace sfx
