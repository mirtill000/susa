// -----------------------------------------------------------------------------
//  ui.h - Pepita's screens (firmware "pepita")
//
//  Home: Pepita on her scene, the time, what she needs, four need bars.
//    tap on her       : cuddles (or wakes her up)
//    swipe up / BtnB  : the menu (Pappa, Bagnetto, Gioca, Passeggio, Nanna,
//                       Trucchi, Sfondo, Stato), each with a thumbnail of her
//    swipe left       : Stato           BtnA : back to Home
//  No hardware here: main_pepita.cpp feeds touches, buttons and the clock;
//  the same code runs in the PC preview (tools/pepita_preview).
// -----------------------------------------------------------------------------
#pragma once

#include <M5GFX.h>
#include <stdint.h>
#include <time.h>

namespace ui {

void begin(const lgfx::IFont* title, const lgfx::IFont* info, const lgfx::IFont* text);

// Real time: valid = the clock is set; `local` is the local time then.
void setClock(bool valid, const tm& local);

void touchDown(int x, int y, uint32_t ms);
void touchUp(int x, int y, uint32_t ms);
void back(uint32_t ms);      // BtnA
void menu(uint32_t ms);      // BtnB

// Advances behaviour and animations; true when the screen must be redrawn.
bool update(uint32_t ms);
void render(LGFX_Sprite* c, uint32_t ms);

// Something worth saving happened (an action, sleep, a background chosen).
bool takeSaveRequest();
// The time and date set on the "Ora e data" screen, once.
bool takeClock(tm& local);
void openClock(uint32_t ms);

// For the PC preview and the serial console.
enum Screen { HOME, MENU, TRICKS, STATUS, BGPICK, CLOCK };
void show(Screen s, uint32_t ms);
void act(const char* action, uint32_t ms);   // "pappa", "bagnetto", "gioca", ...
const char* describe();                      // what is on screen, one line

}  // namespace ui
