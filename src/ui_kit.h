// -----------------------------------------------------------------------------
//  ui_kit.h - the "glass" look of v3.4 (from the mockups): dark plum page
//  background with a soft vignette and a glossy rim, frosted cards, gradient
//  pills and round buttons, headers with an icon, check boxes, toggles.
//  Everything is drawn with plain LGFX primitives (cheap: one pass per pixel).
// -----------------------------------------------------------------------------
#pragma once

#include <M5Unified.h>

#include "pet_art.h"
#include "ui_aa.h"

namespace kit {

using G = lgfx::LGFXBase;

// Colour helpers (RGB565).
uint16_t mix(uint16_t a, uint16_t b, float t);       // t = 0 -> a, 1 -> b
uint16_t scale(uint16_t c, float k);                 // brightness multiplier
uint16_t lighten(uint16_t c, float t);               // towards white

// Palette of the glass UI.
constexpr uint16_t kGlass = pa::rgb(34, 27, 44);       // card fill
constexpr uint16_t kGlassHi = pa::rgb(52, 42, 66);     // selected / pressed
constexpr uint16_t kGlassEdge = pa::rgb(72, 62, 88);   // card border
constexpr uint16_t kGlassLine = pa::rgb(96, 86, 112);  // top highlight
constexpr uint16_t kPinkBtn = pa::rgb(236, 84, 140);   // main action pills
constexpr uint16_t kPinkBtnLo = pa::rgb(196, 52, 108);
constexpr uint16_t kBgCenter = pa::rgb(26, 19, 30);
constexpr uint16_t kBgEdge = pa::rgb(5, 4, 7);

// Page background: plum centre fading to black, glossy rim on the bezel.
void pageBg(G* g, int cx, int cy, int r);

// Title with an icon on its left, centred on cx (baseline y).
// v3.7 page title: glossy icon + Inter SemiBold 28, centred as a group.
void title(G* g, int cx, int baseline, ic::Id icon, const char* text);
// v3.7 page dots: yellow for the current page.
void pageDots(G* g, int cx, int y, int n, int sel);
// Fits text on two lines of at most maxW px (ellipsis on the second).
// Returns the number of lines (1 or 2).
int split2(G* g, const char* src, char* l1, char* l2, size_t n, int maxW);

void header(G* g, int cx, int baseline, pa::Icon icon, uint16_t iconColor, const char* text,
            const lgfx::IFont* font = nullptr);

// Rounded rectangle with a vertical gradient (top -> bottom).
void gradRect(G* g, int x, int y, int w, int h, int r, uint16_t top, uint16_t bottom);
// Disc with a vertical gradient and a glossy rim on top.
void gradDisc(G* g, int cx, int cy, int r, uint16_t top, uint16_t bottom);

// Action pill (e.g. "Dai da mangiare"): gradient, centred text.
void pill(G* g, int cx, int cy, int w, int h, const char* text, uint16_t top = kPinkBtn,
          uint16_t bottom = kPinkBtnLo, uint16_t textColor = 0xFFFF, const lgfx::IFont* font = nullptr);
// Pill sized to its text (min width).
int pillAuto(G* g, int cx, int cy, const char* text, int minW = 120, int h = 38, uint16_t top = kPinkBtn,
             uint16_t bottom = kPinkBtnLo, uint16_t textColor = 0xFFFF, const lgfx::IFont* font = nullptr);
// v3.8 anti-aliased pink action pill of the scene mockups ("Dai da mangiare").
// text nullptr: a white play triangle instead. Returns the width.
int pinkPill(G* g, int cx, int cy, const char* text, int h = 58, int minW = 150, const lgfx::IFont* font = nullptr);
// v3.8 carousel dots of the scene mockups (white = current, grey others).
void sceneDots(int cx, int y, int n, int sel);
// v3.8 big header: glossy icon + title in Inter 34 (scene mockups).
void headTitle(G* g, int cx, int baseline, ic::Id icon, const char* text, const lgfx::IFont* font = nullptr);
// Outlined chip (dark glass + coloured border) with text.
void chip(G* g, int cx, int cy, int w, int h, const char* text, uint16_t border, uint16_t textColor);

// Frosted card. selected = purple glow border.
void card(G* g, int x, int y, int w, int h, int r, bool selected = false);

// Round button: gradient disc of `color` with an icon (or text) in white.
void roundButton(G* g, int cx, int cy, int r, uint16_t color, pa::Icon icon, int iconSize = 0);
void roundButtonText(G* g, int cx, int cy, int r, uint16_t color, const char* text);

void checkbox(G* g, int cx, int cy, int s, bool on);
void toggle(G* g, int cx, int cy, bool on);
// Progress bar with a rounded track.
void bar(G* g, int x, int y, int w, int h, float frac, uint16_t color);
// Page / carousel dots; `on` colour for the selected one.
void dots(G* g, int cx, int y, int n, int sel, uint16_t on = 0xFFFF);
// Copies `src` into `out`, shortened with "..." to fit maxW px in the current font.
void fit(G* g, const char* src, char* out, size_t n, int maxW);
// Half chord of the round screen (radius r around cy) at height y.
int chord(int r, int cy, int y);

// Soft carousel arrows at the left and right edge.
void arrows(G* g, int cx, int cy, int dx, uint16_t color);

}  // namespace kit
