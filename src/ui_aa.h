// -----------------------------------------------------------------------------
//  ui_aa.h - anti-aliased shapes and icons blended straight into the canvas
//  (byte-swapped RGB565 frame buffer), for the v3.7 "Vita quotidiana" pages.
//  Shapes use signed distances, so edges are smooth like in the mockups.
//  Colours are 0xRRGGBB. Angles: degrees, 0 = 12 o'clock, clockwise.
// -----------------------------------------------------------------------------
#pragma once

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
