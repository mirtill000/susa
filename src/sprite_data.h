// -----------------------------------------------------------------------------
//  sprite_data.h - hand-made pixel art for the Cavalier King Charles pet.
//
//  Each sprite is a list of equal-length text rows; one character = one pixel
//  of the palette below ('.' = transparent). The renderer scales them up with
//  crisp square pixels. tools/preview_sprites.py renders this very file to PNG
//  so the art can be edited and checked without flashing the watch.
// -----------------------------------------------------------------------------
#pragma once

#include <stdint.h>

namespace art {

struct PaletteEntry {
  char key;
  uint32_t rgb;  // 0xRRGGBB
};

// clang-format off
constexpr PaletteEntry kPalette[] = {
  {'K', 0x3A1E12},  // outline
  {'R', 0xB9561F},  // chestnut
  {'r', 0x873A17},  // chestnut shade
  {'O', 0xE08A3E},  // chestnut highlight
  {'W', 0xFBF5EC},  // white coat
  {'w', 0xD8CABC},  // white shade
  {'E', 0x1A1010},  // eye
  {'H', 0xFFFFFF},  // eye highlight
  {'N', 0x22160F},  // nose
  {'P', 0xF2788E},  // tongue
  {'p', 0x9A3048},  // mouth
  {'G', 0x8C8C96},  // cushion / tub grey
  {'g', 0x5E5E68},  // cushion shade
  {'Y', 0xC8E63C},  // tennis ball
  {'y', 0x8FAF1E},  // tennis ball shade
};
// clang-format on

struct Sprite {
  uint8_t w, h;
  const char* const* rows;
};

// ---- Sitting, front view (home / happy / hungry / bath) : 32 x 32 ------------
// Eyes occupy rows 8-11 (cols 10-13 and 18-21), mouth rows 13-16 (cols 14-17):
// expression patches below are drawn over these areas.
// clang-format off
constexpr const char* kSitRows[] = {
  "................................",
  "............KKKKKKKK............",
  "..........KKRRRWWRRRKK..........",
  ".........KRRRRRWWRRRRRK.........",
  "........KRROORRWWRROORRK........",
  ".......KRRRRRRRWWRRRRRRRK.......",
  ".....KKRRRRRRRWWWWRRRRRRRKK.....",
  "....KRRRRRRRRRWWWWRRRRRRRRRK....",
  "....KrRRRRREERWWWWREERRRRRrK....",
  "...KRRRROREHEEWWWWEHEEORRRRRK...",
  "...KrRRRRREEEEWWWWEEEERRRROrK...",
  "..KrRRRRRRREEWNwNNWEERRRRRRRrK..",
  "..KRRRORRRWWWWNNNNWWWWRRRRRRRK..",
  "..KrRRRRRRWWWWWNNWWWWWRRORRRrK..",
  "..KrRRRRRRWWWWppppWWWWRRRRRROK..",
  "..KRORRRRRRWWWpPPpWWWRRRRRRRRK..",
  "..KrRRRRORRKWWWPPWWWKRORRRRRrK..",
  "..KrRRRRRRRKwWWWWWWwKRRRRRORrK..",
  "..KRRRRRRRRKWWWWWWWWKRRRRRRRRK..",
  "..KrRRORRRRKWWWWWWWWKRRRRRRRrK..",
  "...KrRRRRRRKWWWWWWWWKRRRORRrK...",
  "...KRRRRRRKWWWWWWWWWWKRRRRRRK...",
  "....KrRRRRRWWWWWWWWWWRRRRRrK....",
  "....KrRRORWWWWWWWWWWWWORRRrK....",
  ".....KKKRWWWWWWWWWWWWWWRKKK.....",
  "........KWWWWWWWWWWWWWWK........",
  "........KWWWWWWWWWWWWWWK........",
  "........KWWWWWWwwWWWWWWK........",
  "........KWWWWWwKKwWWWWWK........",
  "........KWwWwWK..KWwWwWK........",
  "........KWWWWWK..KWWWWWK........",
  ".........KKKKK....KKKKK........."
};
// clang-format on
constexpr Sprite kSit = {32, 32, kSitRows};

// Expression patches (drawn over kSit). Eye patches are 4x4, mouth 4x4.
// clang-format off
constexpr const char* kEyeOpenL[]   = {".EE.", "EHEE", "EEEE", ".EE."};
constexpr const char* kEyeOpenR[]   = {".EE.", "EHEE", "EEEE", ".EE."};
constexpr const char* kEyeHappyL[]  = {"RRRR", ".KK.", "K..K", "RRRR"};   // ^ ^
constexpr const char* kEyeHappyR[]  = {"RRRR", ".KK.", "K..K", "RRRR"};
constexpr const char* kEyeClosedL[] = {"RRRR", "RRRR", "KKKK", "RRRR"};   // sleeping
constexpr const char* kEyeClosedR[] = {"RRRR", "RRRR", "KKKK", "RRRR"};
constexpr const char* kEyeBigL[]    = {"EEEE", "EHHE", "EHEE", "EEEE"};   // alert / curious
constexpr const char* kEyeBigR[]    = {"EEEE", "EHHE", "EHEE", "EEEE"};
constexpr const char* kEyeSadL[]    = {"K...", ".EE.", "EHEE", ".EE."};   // hungry, droopy brow
constexpr const char* kEyeSadR[]    = {"...K", ".EE.", "EHEE", ".EE."};
// Mouth patches 4x4 at cols 14-17, rows 13-16 ('.' keeps the base pixel)
constexpr const char* kMouthTongue[] = {"WNNW", "pppp", "pPPp", "WPPW"};   // happy, tongue out
constexpr const char* kMouthSmile[]  = {"WNNW", "pWWp", "WppW", "WWWW"};
constexpr const char* kMouthOpen[]   = {"WNNW", "pppp", "pPPp", "WppW"};   // hungry / barking
constexpr const char* kMouthFlat[]   = {"WNNW", "WWWW", "WppW", "WWWW"};
// clang-format on

constexpr int kEyeLX = 10, kEyeRX = 18, kEyeY = 8;
constexpr int kMouthX = 14, kMouthY = 13;
// Where accessories go on kSit (collar row / top of head / eye line).
constexpr int kCollarY = 18, kCollarX0 = 11, kCollarX1 = 20;
constexpr int kHeadTopY = 1, kHeadCX = 16;

// ---- Sleeping, lying with the head on the paws : 36 x 18 ------------------------------------
// clang-format off
constexpr const char* kSleepRows[] = {
  "....................................",
  "....................................",
  "....................................",
  "........KKKK........................",
  "......KKRRWWKK......................",
  "....KKRRRRWWRRKK....................",
  "....KRRRRRWWRRRK..KKKKKK............",
  "...KRRRRRRWWRRORKKRRRRRRKKKKK...KKK.",
  "..KRORRRRRWWRRRRRRORRRRRRRRRRKKKORRK",
  "..KRRRRRORRRRRRRRRRRRROWWWWWWWWRRRRK",
  ".KRRRRKKKWWWWKKKRRRRRWWWWWWWWWWRRRRK",
  ".KORRRWKWWNNNWWRORRRRWWWWWWWWWWWRKK.",
  ".KRRRRWWWWNNNWWRRRRRWWWWWWWWWWWWK...",
  "..KRRRWWWWWWWWWRRRRRRWWWWWWWWWWK....",
  "..KRRRRWWWWWWWORRRRRRWWWWWWWWKK.....",
  "...KKKKKwKKKKwKKKKwWWWRWKKKKK.......",
  "..................KKKKKK............",
  "...................................."
};
// clang-format on
constexpr Sprite kSleep = {36, 18, kSleepRows};

// ---- Running, side view (play / walk) : 36 x 24 ----------------------------------
// clang-format off
constexpr const char* kRunRows[] = {
  "....................................",
  "....................................",
  "....................................",
  ".........................KKKKK......",
  ".......................KKRRWWRKK....",
  ".......................KRRRWWRRK....",
  "......................KRORRWHERRK...",
  "......................KRRRRREEWWWK..",
  ".....K......KKKKKKKKKKRRRRRWWWWWWNN.",
  "...KKRKK..KKRRRRRRRRRRORRRRWWWWWWNN.",
  "..KRRRRRKKRRORRRRRRRRRRRRROWWWWWWWK.",
  "...KKRKRRRRRRRRRORRRRRRRRRRKKKKppK..",
  ".....K.KRRRRRRRRWWWWORRRRRK....PP...",
  "........KROWWWWWWWWWWWRRORK....KK...",
  "........KKWWWWWWWWWWWWRRRK..........",
  "..........KWWWWWWWWWWWWWWWKK........",
  ".........KWWWWWWKKKKKWWWWKWWK.......",
  "........KWWKWWWK.....KWWK.KWWK......",
  ".......KWWK.KWWK......KWWK.KWWK.....",
  "......KWWK.KWWK.......KWWK..KWWK....",
  ".....KKKK..KKKK.......KKKK...KKKK...",
  "....................................",
  "....................................",
  "...................................."
};
// clang-format on
constexpr Sprite kRun = {36, 24, kRunRows};

// Second running frame (legs gathered) for a 2-frame gallop.
// clang-format off
constexpr const char* kRun2Rows[] = {
  "....................................",
  "....................................",
  "....................................",
  ".........................KKKKK......",
  ".......................KKRRWWRKK....",
  ".......................KRRRWWRRK....",
  "......................KRORRWHERRK...",
  "....KKK...............KRRRRREEWWWK..",
  "...KRRRK....KKKKKKKKKKRRRRRWWWWWWNN.",
  "..KRRRRRK.KKRRRRRRRRRRORRRRWWWWWWNN.",
  "...KKKKKRKRRORRRRRRRRRRRRROWWWWWWWK.",
  "........KRRRRRRRORRRRRRRRRRKKKKppK..",
  ".......KRRRRRRRRWWWWORRRRRK....PP...",
  "........KROWWWWWWWWWWWRRORK....KK...",
  "........KKWWWWWWWWWWWWRRRK..........",
  "..........KWWWWWWWWWWWWWWWK.........",
  "...........KWWWWWKKKWWWWWWK.........",
  "...........KWWWWK...KWWWWWK.........",
  "...........KWWWWWK..KWWWWWK.........",
  "...........KWWWWWK.KWWWWWWK.........",
  "...........KKKKKKK.KKKKKKKK.........",
  "....................................",
  "....................................",
  "...................................."
};
// clang-format on
constexpr Sprite kRun2 = {36, 24, kRun2Rows};

}  // namespace art
