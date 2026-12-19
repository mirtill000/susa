// -----------------------------------------------------------------------------
//  assistant.h - Pepita's notebook: voice notes, shopping list, to-dos and
//  timed reminders. Kept in RAM, saved to LittleFS (/assist.json) by the AI
//  task when something changed. Thread-safe; editable from the web panel.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include <time.h>

namespace assist {

enum class List : uint8_t { Notes = 0, Shopping, Todo, Reminders, Count };

constexpr int kMaxItems = 64;
constexpr size_t kTextBytes = 96;

struct Item {
  uint16_t id = 0;
  List list = List::Notes;
  bool done = false;
  bool fired = false;       // reminder already announced
  uint8_t autoSnoozes = 0;  // times it came back by itself because nobody answered
  time_t at = 0;            // reminders: due time (epoch)
  time_t created = 0;
  char text[kTextBytes] = {0};
};

void begin();
int add(List l, const char* text, time_t at = 0);   // id, or -1 if full/empty
bool toggle(uint16_t id);
bool remove(uint16_t id);
// Moves a reminder later. `automatic` = nobody answered: after kMaxAutoSnoozes
// it stops ringing (it stays in the list, not done) and false is returned.
constexpr uint8_t kMaxAutoSnoozes = 3;
bool snooze(uint16_t id, int minutes, bool automatic = false);
bool find(uint16_t id, Item& out);
// Items of a list: open first (reminders by time), newest first. Returns count.
int items(List l, Item* out, int max, bool includeDone = true);
int count(List l, bool openOnly = true);
bool takeDueReminder(Item& out);        // due, not fired -> marks fired
void clearDone(List l);

void saveIfDirty();                     // AI task
String toJson();                        // web panel
String exportText();                    // plain text export
const char* listName(List l, bool italian);

}  // namespace assist
