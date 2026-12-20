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
  Moon, Sun, Lock, Star, Bag, Calendar, Note, Paw, Coin, Medic, Drop, Dice, Gift, Cloud,
  Phone, Gamepad, List, Sunrise,
  // v3.4 (glass UI)
  Wrench, Brain, Chef, Laptop, Flame, Tomato, Shop, Info, Globe, Wifi, Speaker, Play, Pause, Stop,
  Smile, Hanger, Coffee, Bright, Count
};

void begin();                          // builds the palette lookup table
// Realistic avatar (avatar.h) when its layers are loaded and a frame buffer is
// set; otherwise, or with setRealistic(false), the original pixel art.
void setRealistic(bool on);
bool realistic();
uint16_t color(char key);

// Sprite with its top-left at (x, y), `scale` screen px per art px.
void drawSprite(lgfx::LGFXBase* g, const art::Sprite& sp, int x, int y, int scale, bool flipX = false,
                bool flipY = false);

// Extra pose details for the sitting dog.
struct Pose {
  int8_t tail = 0;          // tail wag offset (art px, -2..2); 127 = no tail
  bool pawUp = false;       // right front paw raised ("dammi la zampa")
  bool thermometer = false; // sick
  bool sweat = false;
  bool blush = false;       // pink cheeks (high bond)
  // Springy ears (realistic avatar): swing in radians (+ = outwards) and length
  // (1 = at rest, > 1 hanging longer on landing, < 1 bounced up at the top of a jump).
  float earL = 0, earR = 0, earStretch = 1;
  uint8_t lids = 0;         // upper eyelids over open eyes: 0 up, 1 = 1/3, 2 = 2/3 (smooth blink)
  uint8_t eventHat = 0;     // EventHat: worn when there is no hat accessory
  float lookX = 0, lookY = 0;  // head turned towards (screen px, realistic avatar; parallax)
};

enum class EventHat : uint8_t { None = 0, Santa, Witch, Bunny, Party };

// Sitting dog, front view, with expression, accessory (0..8) and crown.
void drawSitting(lgfx::LGFXBase* g, int x, int y, int scale, Eyes eyes, Mouth mouth,
                 uint8_t accessory, bool crown);
void drawSitting(lgfx::LGFXBase* g, int x, int y, int scale, Eyes eyes, Mouth mouth,
                 uint8_t accessory, bool crown, const Pose& pose);

// Curled up asleep, 36x18 art px box.
void drawSleeping(lgfx::LGFXBase* g, int x, int y, int scale);

// Side view gallop, 4 frames (0..3) mixed from the two run sprites. 36x24 art px.
void drawRun(lgfx::LGFXBase* g, int x, int y, int scale, int frame, bool flipX = false,
             bool upsideDown = false);

void drawIcon(lgfx::LGFXBase* g, Icon icon, int cx, int cy, int size, uint16_t color);
void drawHeart(lgfx::LGFXBase* g, int cx, int cy, int size, uint16_t color);
void drawHeartOutline(lgfx::LGFXBase* g, int cx, int cy, int size, uint16_t color);
void drawTennisBall(lgfx::LGFXBase* g, int cx, int cy, int r);
void drawCushion(lgfx::LGFXBase* g, int cx, int cy, int w, int h, uint8_t style = 0);
void drawTree(lgfx::LGFXBase* g, int x, int groundY, int h);
// Home decor and props.
void drawRug(lgfx::LGFXBase* g, int cx, int cy, int w, int h);
void drawBone(lgfx::LGFXBase* g, int cx, int cy, int len, uint16_t color);
void drawKennel(lgfx::LGFXBase* g, int cx, int groundY, int size);
void drawGift(lgfx::LGFXBase* g, int cx, int cy, int size);
void drawCloud(lgfx::LGFXBase* g, int cx, int cy, int size, uint16_t color);
void drawFlower(lgfx::LGFXBase* g, int cx, int cy, int r, uint16_t petal);
void drawLeaf(lgfx::LGFXBase* g, int cx, int cy, int size, float angle, uint16_t color);

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

}  // namespace pa
