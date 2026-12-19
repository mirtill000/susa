// -----------------------------------------------------------------------------
//  intents.h - instant, offline understanding of what you said to Pepita:
//  her name ("Pepita!"), tricks ("seduta", "zampa", "rotola", "salta",
//  "abbaia", "gira", "fai il morto"), relax sounds ("metti la pioggia",
//  "fammi sentire le onde", "basta suoni") and assistant commands ("prendi nota...",
//  "aggiungi latte e uova alla spesa", "devo chiamare Marco", "ricordami alle
//  18 di...", "ricordami tra 10 minuti di..."). Anything else goes to Claude,
//  which can still return a note/reminder/answer action.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include <time.h>

enum class Trick : uint8_t { None = 0, Sit, Paw, Roll, Jump, Bark, Spin, PlayDead, Count };

struct Intent {
  enum Type : uint8_t { None = 0, NameCall, DoTrick, Note, Shopping, Todo, Reminder, Relax } type = None;
  Trick trick = Trick::None;
  String text;        // note / item(s) separated by '\n' / reminder text
  time_t at = 0;      // reminder time
  uint8_t value = 0;  // Relax: relax::Sound index, 255 = stop
};

namespace intents {

Intent parse(const String& said, const String& petName);
const char* trickName(Trick t);
// Parses "YYYY-MM-DD HH:MM" (Claude's action.when) in local time; 0 if invalid.
time_t parseWhen(const char* s);

}  // namespace intents
