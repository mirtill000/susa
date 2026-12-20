// -----------------------------------------------------------------------------
//  backdrop.cpp - see backdrop.h
// -----------------------------------------------------------------------------
#include "backdrop.h"

#include <M5Unified.h>
#include <string.h>

// Embedded by platformio.ini (board_build.embed_files) or by the preview build.
extern "C" const uint8_t _binary_assets_room_day_jpg_start[];
extern "C" const uint8_t _binary_assets_room_day_jpg_end[];
extern "C" const uint8_t _binary_assets_room_eve_jpg_start[];
extern "C" const uint8_t _binary_assets_room_eve_jpg_end[];
extern "C" const uint8_t _binary_assets_room_scene_jpg_start[];
extern "C" const uint8_t _binary_assets_room_scene_jpg_end[];
extern "C" const uint8_t _binary_assets_room_night_jpg_start[];
extern "C" const uint8_t _binary_assets_room_night_jpg_end[];
extern "C" const uint8_t _binary_assets_park_jpg_start[];
extern "C" const uint8_t _binary_assets_park_jpg_end[];
#define GAME_JPG(n)                                              \
  extern "C" const uint8_t _binary_assets_g_##n##_jpg_start[]; \
  extern "C" const uint8_t _binary_assets_g_##n##_jpg_end[];
GAME_JPG(meadow)
GAME_JPG(night)
GAME_JPG(snow)
GAME_JPG(garden)
GAME_JPG(wood)
#undef GAME_JPG

namespace backdrop {

namespace {

struct Src {
  const uint8_t* start;
  const uint8_t* end;
  int size;   // square side in px
};

const Src kSrc[(int)Id::Count] = {
    {_binary_assets_room_day_jpg_start, _binary_assets_room_day_jpg_end, 466 + 2 * kRoomMargin},
    {_binary_assets_room_eve_jpg_start, _binary_assets_room_eve_jpg_end, 466 + 2 * kRoomMargin},
    {_binary_assets_room_night_jpg_start, _binary_assets_room_night_jpg_end, 466 + 2 * kRoomMargin},
    {_binary_assets_park_jpg_start, _binary_assets_park_jpg_end, 466},
    {_binary_assets_g_meadow_jpg_start, _binary_assets_g_meadow_jpg_end, 466},
    {_binary_assets_g_night_jpg_start, _binary_assets_g_night_jpg_end, 466},
    {_binary_assets_g_snow_jpg_start, _binary_assets_g_snow_jpg_end, 466},
    {_binary_assets_g_garden_jpg_start, _binary_assets_g_garden_jpg_end, 466},
    {_binary_assets_g_wood_jpg_start, _binary_assets_g_wood_jpg_end, 466},
    {_binary_assets_room_scene_jpg_start, _binary_assets_room_scene_jpg_end, 466 + 2 * kRoomMargin},
};

// Two slots: the room (one variant at a time) and the scene (park or the
// background of the running game).
struct Slot {
  M5Canvas* spr = nullptr;
  int id = -1;
  bool failed[(int)Id::Count] = {false};
};
Slot gRoom, gPark;

bool ensure(Slot& s, Id id) {
  const int i = (int)id;
  if (s.id == i && s.spr) return true;
  if (s.failed[i]) return false;
  const Src& src = kSrc[i];
  if (!s.spr) {
    s.spr = new M5Canvas(&M5.Display);
    s.spr->setColorDepth(16);
    s.spr->setPsram(true);
    if (!s.spr->createSprite(src.size, src.size)) {
      delete s.spr;
      s.spr = nullptr;
      s.failed[i] = true;
      Serial.println(F("[backdrop] not enough PSRAM"));
      return false;
    }
  } else if (s.spr->width() != src.size) {
    s.spr->deleteSprite();
    if (!s.spr->createSprite(src.size, src.size)) {
      s.failed[i] = true;
      return false;
    }
  }
  const uint32_t t0 = millis();
  s.spr->fillSprite(0);
  if (!s.spr->drawJpg(src.start, (uint32_t)(src.end - src.start), 0, 0)) {
    Serial.printf("[backdrop] JPEG %d failed\n", i);
    s.failed[i] = true;
    s.id = -1;
    return false;
  }
  s.id = i;
  Serial.printf("[backdrop] decoded %d in %lu ms\n", i, (unsigned long)(millis() - t0));
  return true;
}

}  // namespace

bool blit(Id id, uint16_t* fb, int w, int h, int offX, int offY) {
  if (!fb) return false;
  Slot& s = id >= Id::Park && id != Id::RoomScene ? gPark : gRoom;
  if (!ensure(s, id)) return false;
  const int side = kSrc[(int)id].size;
  const int m = (side - w) / 2;
  offX = offX < -m ? -m : (offX > m ? m : offX);
  offY = offY < -m ? -m : (offY > m ? m : offY);
  const uint16_t* src = (const uint16_t*)s.spr->getBuffer();
  const int sx = m + offX;
  for (int y = 0; y < h; ++y) {
    int sy = y + m + offY;
    if (sy < 0) sy = 0;
    if (sy >= side) sy = side - 1;
    memcpy(fb + (size_t)y * w, src + (size_t)sy * side + sx, (size_t)w * 2);
  }
  return true;
}

void release() {
  for (Slot* s : {&gRoom, &gPark}) {
    if (s->spr) {
      s->spr->deleteSprite();
      delete s->spr;
      s->spr = nullptr;
    }
    s->id = -1;
  }
}

}  // namespace backdrop
