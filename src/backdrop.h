// -----------------------------------------------------------------------------
//  backdrop.h - painted backgrounds of the v3.4 look (tools/room_lab): Pepita's
//  living room by day / evening / night and the autumn park of the real walk.
//  The JPEGs are embedded in the firmware, decoded once into PSRAM (M5GFX
//  drawJpg) and copied row by row into the UI canvas every frame. The room has
//  10 px of margin on each side for the tilt parallax. v3.5 adds the painted
//  backgrounds of the arcade games; they share the park slot (one at a time).
// -----------------------------------------------------------------------------
#pragma once

#include <stdint.h>

namespace backdrop {

enum class Id : uint8_t {
  RoomDay = 0, RoomEve, RoomNight, Park,
  // v3.5 arcade games (tools/room_lab/build_games.py)
  Meadow, Night, Snow, Garden, Wood,
  // v3.8 evening room without the rug, a bit darker (care scenes and tricks)
  RoomScene,
  Count
};

constexpr int kRoomMargin = 10;

// Copies the background into a w x h RGB565 (byte-swapped, LGFX sprite) frame
// buffer, shifted by (offX, offY) px (parallax, clamped to the margin).
// Decodes the JPEG on first use / variant change. false = not available.
bool blit(Id id, uint16_t* fb, int w, int h, int offX = 0, int offY = 0);

void release();   // free the decoded images (PSRAM)

}  // namespace backdrop
