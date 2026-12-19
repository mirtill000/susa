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

const Note kLevelUp[] = {{784, 90}, {988, 90}, {1175, 90}, {1568, 260}, {0, 0}};
const Note kNotify[] = {{1319, 90}, {0, 60}, {1319, 90}, {0, 0}};
const Note kGameHit[] = {{1568, 35}, {2093, 45}, {0, 0}};
const Note kGameWin[] = {{1047, 90}, {1319, 90}, {1568, 90}, {2093, 220}, {0, 0}};
const Note kGameMiss[] = {{330, 90}, {247, 140}, {0, 0}};
const Note kMicOn[] = {{988, 60}, {1480, 80}, {0, 0}};
const Note kMicOff[] = {{1480, 60}, {988, 80}, {0, 0}};

const Note kCoin[] = {{1976, 45}, {2637, 110}, {0, 0}};
const Note kAlarm[] = {{1760, 120}, {0, 80}, {1760, 120}, {0, 80}, {1760, 120}, {0, 250},
                       {1760, 120}, {0, 80}, {1760, 120}, {0, 80}, {1760, 120}, {0, 0}};
const Note kBark[] = {{620, 45}, {880, 70}, {0, 70}, {620, 45}, {880, 80}, {0, 0}};
const Note kTrick[] = {{784, 60}, {1047, 60}, {1319, 120}, {0, 0}};
const Note kGift[] = {{1319, 80}, {1568, 80}, {2093, 80}, {2637, 200}, {0, 0}};

const Note* const kTracks[] = {kClick,   kFeed,     kPlay,   kPet,    kReply,  kLowStat,
                               kBoot,    kLevelUp,  kNotify, kGameHit, kGameWin, kGameMiss,
                               kMicOn,   kMicOff,   kCoin,   kAlarm,  kBark,   kTrick,
                               kGift};

QueueHandle_t gQueue = nullptr;
const Note* gCur = nullptr;
uint32_t gNoteEndMs = 0;
bool gMuted = false;
bool gSuspended = false;

}  // namespace

void begin() {
  gQueue = xQueueCreate(6, sizeof(Id));
  if (M5.Speaker.isEnabled()) M5.Speaker.setVolume(SFX_VOLUME);
}

void play(Id id) {
  if (gQueue && !gMuted) xQueueSend(gQueue, &id, 0);
}

void update(uint32_t now) {
  if (!gQueue || gSuspended || !M5.Speaker.isEnabled()) return;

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

void tone(uint16_t freq, uint16_t ms) {
  if (gMuted || gSuspended || !M5.Speaker.isEnabled()) return;
  gCur = nullptr;
  if (gQueue) xQueueReset(gQueue);
  M5.Speaker.tone(freq, ms, 0, true);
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

void suspend() {
  if (gSuspended) return;
  gSuspended = true;
  gCur = nullptr;
  if (gQueue) xQueueReset(gQueue);
  M5.Speaker.stop();
  M5.Speaker.end();
}

void resume() {
  if (!gSuspended) return;
  M5.Speaker.begin();
  M5.Speaker.setVolume(SFX_VOLUME);
  gSuspended = false;
}

}  // namespace sfx
