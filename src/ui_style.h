// -----------------------------------------------------------------------------
//  ui_style.h - colours, fonts and timings shared by the UI drawing files.
// -----------------------------------------------------------------------------
#pragma once

#include <M5Unified.h>

#include "pet_art.h"
#include "ui_fonts.h"

namespace uistyle {

using pa::rgb;

constexpr uint16_t kBlack = 0x0000;
constexpr uint16_t kWhite = 0xFFFF;
constexpr uint16_t kDim = rgb(120, 112, 140);
constexpr uint16_t kFaint = rgb(45, 40, 58);
constexpr uint16_t kPink = rgb(255, 92, 154);
constexpr uint16_t kYellow = rgb(255, 210, 60);
constexpr uint16_t kGreen = rgb(69, 210, 107);
constexpr uint16_t kBlue = rgb(74, 168, 255);
constexpr uint16_t kPurple = rgb(155, 107, 255);
constexpr uint16_t kPurpleDark = rgb(52, 38, 86);
constexpr uint16_t kCard = rgb(38, 30, 58);
constexpr uint16_t kBubble = rgb(246, 240, 255);
constexpr uint16_t kBubbleText = rgb(40, 28, 64);
constexpr uint16_t kRed = rgb(240, 70, 70);
constexpr uint16_t kTomato = rgb(255, 99, 71);
constexpr uint16_t kOrange = rgb(255, 160, 40);

inline const lgfx::IFont* const kFontSmall = &fonts::FreeSans9pt7b;
inline const lgfx::IFont* const kFontSmallBold = &fonts::FreeSansBold9pt7b;
inline const lgfx::IFont* const kFontMed = &fonts::FreeSansBold12pt7b;
inline const lgfx::IFont* const kFontBig = &fonts::FreeSansBold18pt7b;
inline const lgfx::IFont* const kFontHuge = &fonts::FreeSansBold24pt7b;
// v3.4: the name "Pepita" in a soft serif, like the mockups' logo.
inline const lgfx::IFont* const kFontSerif = &fonts::FreeSerifBold18pt7b;
inline const lgfx::IFont* const kFontSerifMed = &fonts::FreeSerifBold12pt7b;
inline const lgfx::IFont* const kFontTiny = &fonts::DejaVu12;   // small labels (hints)
inline const lgfx::IFont* const kFontMicro = &fonts::DejaVu9;   // tab captions
// v3.7: anti-aliased Inter, as in the "Vita quotidiana" mockups.
inline const lgfx::IFont* const kFHead = &uifont::head;      // 34 px semibold (v3.8)
inline const lgfx::IFont* const kFTitle = &uifont::title;    // 28 px semibold
inline const lgfx::IFont* const kFBig = &uifont::big;        // 23 px semibold
inline const lgfx::IFont* const kFLabel = &uifont::label;    // 20 px semibold
inline const lgfx::IFont* const kFBody = &uifont::body;      // 20 px medium
inline const lgfx::IFont* const kFSmall = &uifont::small;    // 17 px medium
inline const lgfx::IFont* const kFFact = &uifont::fact;      // 16 px medium
inline const lgfx::IFont* const kFSmallB = &uifont::smallb;  // 17 px semibold
inline const lgfx::IFont* const kFTiny = &uifont::tiny;      // 14 px medium
inline const lgfx::IFont* const kFDigits = &uifont::digits;  // 75 px bold, digits only
inline const lgfx::IFont* const kFSerif = &uifont::serif;    // 31 px serif bold
inline const lgfx::IFont* const kFLv = &uifont::lv;          // 50 px "Lv.5" (v3.8)
inline const lgfx::IFont* const kFSerifBig = &uifont::serifbig;   // 46 px "Level Up!" (v3.8)

constexpr float kPi = 3.14159265f;
constexpr uint32_t kBlinkMs = 150;
constexpr uint32_t kReplyFreshMs = 11000;
constexpr uint32_t kTypeCharsPerSec = 40;
constexpr uint32_t kConfettiMs = 3500;

constexpr int kDogCY = 238;
constexpr int kHomeDogFeetY = 388;   // v3.6: Pepita's paws on the rug (room RUG in build_rooms.py)
constexpr int kSceneDogFeetY = 356;  // v3.8: care scenes (no rug, pill below)

inline float frand() { return (float)esp_random() / (float)UINT32_MAX; }

}  // namespace uistyle
