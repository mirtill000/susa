// -----------------------------------------------------------------------------
//  pet_art.h - draws the pixel-art Cavalier (poses, expressions, accessories,
//  crown) and the small vector icons used by the UI. Stateless helpers.
// -----------------------------------------------------------------------------
#pragma once

#include <M5Unified.h>

#include "sprite_data.h"

namespace pa {

enum class Eyes : uint8_t { Open = 0, Happy, Closed, Big, Sad, Sunglasses };
enum class Mouth : uint8_t { Smile = 0, Tongue, Open, Flat };

enum class Icon : uint8_t {
  Bowl = 0, Ball, Tree, Tub, Heart, Trophy, Bolt, Gear, Mic, Bell, Timer, Check, Cross,
  Moon, Sun, Lock, Star, Count
};

void begin();                          // builds the palette lookup table
uint16_t color(char key);

// Sprite with its top-left at (x, y), `scale` screen px per art px.
void drawSprite(lgfx::LGFXBase* g, const art::Sprite& sp, int x, int y, int scale, bool flipX = false);

// Sitting dog, front view, with expression and accessory (0..4) and crown.
void drawSitting(lgfx::LGFXBase* g, int x, int y, int scale, Eyes eyes, Mouth mouth,
                 uint8_t accessory, bool crown);

void drawIcon(lgfx::LGFXBase* g, Icon icon, int cx, int cy, int size, uint16_t color);
void drawHeart(lgfx::LGFXBase* g, int cx, int cy, int size, uint16_t color);
void drawHeartOutline(lgfx::LGFXBase* g, int cx, int cy, int size, uint16_t color);
void drawTennisBall(lgfx::LGFXBase* g, int cx, int cy, int r);
void drawCushion(lgfx::LGFXBase* g, int cx, int cy, int w, int h);
void drawTree(lgfx::LGFXBase* g, int x, int groundY, int h);

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

}  // namespace pa
