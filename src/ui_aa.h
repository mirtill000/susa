// -----------------------------------------------------------------------------
//  ui_aa.h - anti-aliased shapes and icons blended straight into the canvas
//  (byte-swapped RGB565 frame buffer), for the v3.7 "Vita quotidiana" pages.
//  Shapes use signed distances, so edges are smooth like in the mockups.
//  Colours are 0xRRGGBB. Angles: degrees, 0 = 12 o'clock, clockwise.
// -----------------------------------------------------------------------------
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "ui_icons_data.h"

namespace aa {

void setTarget(uint16_t* buf, int w, int h);   // nullptr: nothing is drawn
bool ready();

constexpr uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) { return (uint32_t)r << 16 | (uint32_t)g << 8 | b; }

// Filled disc with a vertical gradient.
void disc(float cx, float cy, float r, uint32_t top, uint32_t bottom, uint8_t alpha = 255);
// Border of width `w` inside radius r.
void ring(float cx, float cy, float r, float w, uint32_t color, uint8_t alpha = 255);
// Rounded rectangle with a vertical gradient.
void rrect(float x, float y, float w, float h, float r, uint32_t top, uint32_t bottom, uint8_t alpha = 255);
// Border of width `bw` inside a rounded rectangle.
void rrectStroke(float x, float y, float w, float h, float r, float bw, uint32_t color, uint8_t alpha = 255);
// Arc of the circle of radius r (centre line), thickness w, round caps.
void arc(float cx, float cy, float r, float w, float a0, float a1, uint32_t color, uint8_t alpha = 255);
// Line with round ends.
void line(float x0, float y0, float x1, float y1, float w, uint32_t color, uint8_t alpha = 255);
// Filled triangle.
void tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t color, uint8_t alpha = 255);
// Soft dark ellipse (shadow), strength 0..255.
void shadow(float cx, float cy, float rx, float ry, uint8_t strength);

}  // namespace aa

namespace ic {

bool begin();   // decodes assets/icons.png once (PSRAM)
// Icon centred on (cx, cy).
void draw(Id id, int cx, int cy, uint8_t alpha = 255);
int width(Id id);
int height(Id id);

}  // namespace ic

// v3.9: Pepita as in the mockups. Sprites cut from the mockup images
// (tools/render_lab), each with its own 256-colour palette, stored at the
// place the dog has on the mockup screen. Decoded on demand (PSRAM cache).
namespace rnd {
bool begin();                                   // parses assets/renders.bin
bool has(const char* name);
// Draws `name` at its mockup place moved by (dx, dy). False if missing.
bool draw(const char* name, int dx = 0, int dy = 0, uint8_t alpha = 255);
bool box(const char* name, int& x, int& y, int& w, int& h);
// Scaled (bilinear) with the bottom centre of the picture at (cx, bottom).
bool drawScaled(const char* name, int cx, int bottom, float scale, uint8_t alpha = 255, bool flip = false);
// `name` placed as if it were part of `ref` drawn by drawScaled(ref, cx, bottom, scale, ..., flip)
// (overlays cut in the screen coordinates of another render, e.g. the Santa hat on "normale")
bool drawWith(const char* name, const char* ref, int cx, int bottom, float scale, uint8_t alpha = 255, bool flip = false);

// v3.10: animations of the asset pack (tools/asset_pipeline). Each frame is a
// sprite "<anim>.<n>" placed inside a common cell; the cell's bottom centre is
// the anchor (her paws / the ground).
struct AnimInfo {
  int first = 0, frames = 0, cellW = 0, cellH = 0, fps = 0;
  bool loop = false;
};
bool animInfo(const char* anim, AnimInfo& out);
// Frame `frame` of `anim` with the cell's bottom centre at (cx, bottom).
bool drawFrame(const char* anim, int frame, int cx, int bottom, float scale, uint8_t alpha = 255, bool flip = false);
// Decodes every frame of `anim` into the PSRAM cache now (no stall later).
void prefetch(const char* anim);
// Decode cache: slots, slots in use, bytes of decoded pixels, bytes allocated.
void cacheStats(int& slots, int& decoded, size_t& used, size_t& cap);
}  // namespace rnd
