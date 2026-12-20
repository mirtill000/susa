// -----------------------------------------------------------------------------
//  gallery.h - animation gallery (CavieBuddy "gallery" firmware)
//
//  One animation per page, swiped left / right. The list comes from
//  assets/gallery.bin (tools/anim_gallery/pack.py, animations/catalog.json):
//  ready animations play with their own fps / loop, the ones still to be made
//  show a placeholder with what is planned for them.
//
//  The drawing code only needs an RGB565 canvas, so the same file runs on the
//  watch and in the PC preview (tools/anim_gallery/preview.sh).
// -----------------------------------------------------------------------------
#pragma once

#include <M5GFX.h>
#include <stddef.h>
#include <stdint.h>

namespace gal {

// Parses the pack and allocates the frame cache (once). False if the pack is bad.
bool begin(const uint8_t* data, size_t len);
// Fonts (VLW, UTF-8): name, small info, description. Optional.
void setFonts(const lgfx::IFont* title, const lgfx::IFont* info, const lgfx::IFont* text);

int count();
int current();
void go(int index, uint32_t nowMs);   // jump without transition
void next(uint32_t nowMs);            // slide to the next / previous page (wraps)
void prev(uint32_t nowMs);
void togglePause(uint32_t nowMs);
bool paused();

// Touch: press, drag and release. A short tap toggles pause, a horizontal
// swipe changes page, a vertical one changes background.
void touchDown(int x, int y, uint32_t nowMs);
void touchMove(int x, int y, uint32_t nowMs);
void touchUp(int x, int y, uint32_t nowMs);

// Advances time; true when the screen has to be drawn again.
bool update(uint32_t nowMs);
// Draws the whole screen into `c` (466 x 466, RGB565).
void render(LGFX_Sprite* c, uint32_t nowMs);

// Backgrounds (assets/backgrounds.bin, tools/anim_gallery/pack_bg.py): full-screen
// JPEGs behind the animations, Pepita standing on the rug. -1 = none (black).
bool setBackgrounds(const uint8_t* data, size_t len);
int backgroundCount();
int background();
const char* backgroundName(int index);   // "" for -1
void setBackground(int index, uint32_t nowMs);
void nextBackground(int dir, uint32_t nowMs);   // +1 / -1, through "none"

// Decode cache, for the serial console.
void stats(int& slots, int& used, size_t& bytes);

}  // namespace gal
