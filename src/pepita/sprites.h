// -----------------------------------------------------------------------------
//  sprites.h - Pepita's animations and backgrounds (firmware "pepita")
//
//  Reads the same packs as the gallery: assets/gallery.bin (animations,
//  tools/anim_gallery/pack.py) and assets/backgrounds.bin (full-screen JPEG
//  scenes, tools/anim_gallery/pack_bg.py). Draws into an RGB565 canvas, so the
//  code runs on the watch and in the PC preview (tools/pepita_preview).
// -----------------------------------------------------------------------------
#pragma once

#include <M5GFX.h>
#include <stddef.h>
#include <stdint.h>

namespace spr {

bool begin(const uint8_t* anims, size_t animLen, const uint8_t* bgs, size_t bgLen);

// ---- animations -------------------------------------------------------------
int find(const char* id);            // -1 when missing or not ready (no frames)
int frames(int a);
int fps(int a);
bool loops(int a);
// Frame at `ms` since the animation started. Loops repeat (intro + loop when
// the pack says so); one-shots stop on the last frame.
int frameAt(int a, uint32_t ms);
// Time of one pass: the whole animation once (intro + one loop for loops).
uint32_t passMs(int a);
void prefetch(int a);
// Draws frame `f` of `a`: the frames' common box stands on row `ground`,
// centred on `cx`, scaled to `scale` but never above maxW x maxH.
void draw(LGFX_Sprite* c, int a, int f, int cx, int ground, float scale, int maxW, int maxH);

// ---- backgrounds ------------------------------------------------------------
int bgCount();
int bgFind(const char* id);
const char* bgName(int i);
int bgGround(int i);                 // the rug's row, canvas coordinates
// Copies background `i` into the canvas (decoded once per change). False:
// none / failed, the canvas is untouched.
bool drawBg(LGFX_Sprite* c, int i);

// ---- helpers ----------------------------------------------------------------
// Darkens a rounded rectangle / a disc to k/256.
void shade(LGFX_Sprite* c, int x0, int y0, int x1, int y1, int r, int k);
void shadeDisc(LGFX_Sprite* c, int cx, int cy, int r, int k);

}  // namespace spr
