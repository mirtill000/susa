#pragma once
#include <Arduino.h>
#include <M5GFX.h>
namespace m5 { enum class board_t { board_unknown = 0, board_M5StopWatch = 30 }; }
struct M5Stub {
  M5Canvas Display;
  m5::board_t getBoard() { return m5::board_t::board_unknown; }
};
extern M5Stub M5;
