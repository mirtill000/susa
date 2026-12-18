// -----------------------------------------------------------------------------
//  audio_sfx.cpp
// -----------------------------------------------------------------------------
#include "audio_sfx.h"

#include <M5Unified.h>

#include "config.h"

namespace sfx {
namespace {

struct Note {
  uint16_t freq;  // Hz, 0 = rest
  uint16_t ms;
};

// Short, soft chimes. Terminated by {0, 0}.
const Note kClick[] = {{2200, 18}, {0, 0}};
const Note kFeed[] = {{660, 60}, {880, 60}, {1320, 90}, {0, 0}};
const Note kPlay[] = {{880, 50}, {1175, 50}, {1568, 50}, {1175, 50}, {1568, 90}, {0, 0}};
const Note kPet[] = {{523, 80}, {659, 120}, {0, 0}};
const Note kReply[] = {{1047, 70}, {0, 25}, {1568, 110}, {0, 0}};
const Note kLowStat[] = {{440, 120}, {0, 60}, {440, 120}, {0, 60}, {330, 220}, {0, 0}};
const Note kBoot[] = {{523, 80}, {659, 80}, {784, 80}, {1047, 160}, {0, 0}};

const Note* const kTracks[] = {kClick, kFeed, kPlay, kPet, kReply, kLowStat, kBoot};

QueueHandle_t gQueue = nullptr;
const Note* gCur = nullptr;
uint32_t gNoteEndMs = 0;
bool gMuted = false;

}  // namespace

void begin() {
  gQueue = xQueueCreate(6, sizeof(Id));
  if (M5.Speaker.isEnabled()) M5.Speaker.setVolume(SFX_VOLUME);
}

void play(Id id) {
  if (gQueue && !gMuted) xQueueSend(gQueue, &id, 0);
}

void update(uint32_t now) {
  if (!gQueue || !M5.Speaker.isEnabled()) return;

  if (gCur && (int32_t)(now - gNoteEndMs) >= 0) {
    ++gCur;
    if (gCur->ms == 0) gCur = nullptr;  // track finished
  } else if (gCur) {
    return;  // current note still playing
  }

  if (!gCur) {
    Id id;
    if (xQueueReceive(gQueue, &id, 0) != pdTRUE) return;
    uint8_t i = (uint8_t)id;
    if (i >= sizeof(kTracks) / sizeof(kTracks[0])) return;
    gCur = kTracks[i];
  }

  if (gCur->freq) {
    // channel 0, stop_current = true: tone() returns immediately (DMA-driven)
    M5.Speaker.tone(gCur->freq, gCur->ms, 0, true);
  }
  gNoteEndMs = now + gCur->ms;
}

void setMuted(bool m) {
  gMuted = m;
  if (m) {
    M5.Speaker.stop();
    gCur = nullptr;
    if (gQueue) xQueueReset(gQueue);
  }
}

bool muted() { return gMuted; }

}  // namespace sfx
