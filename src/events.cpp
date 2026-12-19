// -----------------------------------------------------------------------------
//  events.cpp - see events.h
// -----------------------------------------------------------------------------
#include "events.h"

#include <Arduino.h>
#include <Preferences.h>
#include <time.h>

#include "audio_sfx.h"
#include "clock_service.h"
#include "pet_art.h"
#include "pet_state.h"
#include "progress.h"
#include "settings.h"

namespace events {
namespace {

constexpr const char* kNs = "events";
volatile uint32_t gPacked = 0;  // Info packed: kind | peak << 8 | years << 16 (read by other tasks)
uint32_t gBorn = 0;             // yyyymmdd of Pepita's first day, 0 = not yet
uint16_t gGifted[(int)Kind::Count] = {0};  // year of the last gift per event
uint32_t gLastMs = 0;
bool gLoaded = false;
Kind gOverride = Kind::Count;
bool gOverridePeak = false;

uint32_t pack(const Info& i) { return (uint32_t)i.kind | ((uint32_t)i.peak << 8) | ((uint32_t)i.years << 16); }
Info unpack(uint32_t v) {
  Info i;
  i.kind = (Kind)(v & 0xFF);
  i.peak = (v >> 8) & 1;
  i.years = (uint8_t)(v >> 16);
  return i;
}

void load() {
  Preferences p;
  if (p.begin(kNs, true)) {
    gBorn = p.getUInt("born", 0);
    for (int k = 1; k < (int)Kind::Count; ++k) {
      char key[4] = {'g', (char)('0' + k), 0, 0};
      gGifted[k] = p.getUShort(key, 0);
    }
    p.end();
  }
  gLoaded = true;
}

void saveBorn() {
  Preferences p;
  if (p.begin(kNs, false)) {
    p.putUInt("born", gBorn);
    p.end();
  }
}

void saveGift(Kind k) {
  Preferences p;
  if (p.begin(kNs, false)) {
    char key[4] = {'g', (char)('0' + (int)k), 0, 0};
    p.putUShort(key, gGifted[(int)k]);
    p.end();
  }
}

int giftFor(Kind k) {
  switch (k) {
    case Kind::PetBirthday:
    case Kind::OwnerBirthday: return 80;
    case Kind::Christmas: return 60;
    case Kind::NewYear: return 40;
    default: return 30;
  }
}

void greet(const Info& in, int coins, bool it, char* out, size_t n) {
  switch (in.kind) {
    case Kind::Christmas:
      snprintf(out, n, it ? "Buon Natale! Sotto l'albero ci sono %d crocchette d'oro per te!"
                          : "Merry Christmas! %d golden kibble under the tree for you!", coins);
      break;
    case Kind::NewYear:
      snprintf(out, n, it ? "Buon anno! Brindiamo con %d crocchette d'oro!" : "Happy New Year! A toast with %d golden kibble!",
               coins);
      break;
    case Kind::Valentine:
      snprintf(out, n, it ? "Buon San Valentino! Ti voglio bene: %d crocchette per te" : "Happy Valentine's! I love you: %d kibble for you",
               coins);
      break;
    case Kind::Easter:
      snprintf(out, n, it ? "Buona Pasqua! Nell'uovo c'erano %d crocchette d'oro!" : "Happy Easter! The egg had %d golden kibble inside!",
               coins);
      break;
    case Kind::Halloween:
      snprintf(out, n, it ? "Dolcetto o scherzetto? Dolcetto: %d crocchette!" : "Trick or treat? Treat: %d kibble!", coins);
      break;
    case Kind::PetBirthday:
      snprintf(out, n, it ? "Oggi compio %u anni! Festa! +%d crocchette" : "I turn %u today! Party! +%d kibble",
               (unsigned)in.years, coins);
      break;
    case Kind::OwnerBirthday:
      snprintf(out, n, it ? "Tanti auguri a te! Il mio regalo: %d crocchette d'oro" : "Happy birthday to you! My gift: %d golden kibble",
               coins);
      break;
    default: out[0] = 0; break;
  }
}

// Days since 1970-01-01 of a calendar date (H. Hinnant's algorithm).
long daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long)doe - 719468;
}

}  // namespace

void easter(int Y, int& month, int& day) {  // anonymous Gregorian algorithm
  const int a = Y % 19, b = Y / 100, c = Y % 100, d = b / 4, e = b % 4, f = (b + 8) / 25;
  const int g = (b - f + 1) / 3, h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4;
  const int l = (32 + 2 * e + 2 * i - h - k) % 7, m = (a + 11 * h + 22 * l) / 451;
  month = (h + l - 7 * m + 114) / 31;
  day = ((h + l - 7 * m + 114) % 31) + 1;
}

Info forDate(int y, int m, int d, int bornY, int bornM, int bornD, int ownerD, int ownerM) {
  Info in;
  // birthdays first: they are the most personal
  if (ownerD && ownerM == m && ownerD == d) {
    in.kind = Kind::OwnerBirthday;
    in.peak = true;
    return in;
  }
  if (bornY && y > bornY && bornM == m && bornD == d) {
    in.kind = Kind::PetBirthday;
    in.peak = true;
    in.years = (uint8_t)(y - bornY);
    return in;
  }
  if ((m == 12 && d == 31) || (m == 1 && d == 1)) {
    in.kind = Kind::NewYear;
    in.peak = true;
    return in;
  }
  int em, ed;
  easter(y, em, ed);
  const long diff = daysFromCivil(y, m, d) - daysFromCivil(y, em, ed);
  if (diff >= -1 && diff <= 1) {  // Saturday to Easter Monday
    in.kind = Kind::Easter;
    in.peak = diff == 0;
    return in;
  }
  if (m == 2 && d >= 13 && d <= 15) {
    in.kind = Kind::Valentine;
    in.peak = d == 14;
    return in;
  }
  if ((m == 10 && d >= 25) || (m == 11 && d == 1)) {
    in.kind = Kind::Halloween;
    in.peak = m == 10 && d == 31;
    return in;
  }
  if ((m == 12 && d >= 8) || (m == 1 && d <= 6)) {
    in.kind = Kind::Christmas;
    in.peak = m == 12 && d >= 24 && d <= 26;
    return in;
  }
  return in;
}

void begin() { load(); }

void tick(uint32_t now) {
  if (gLastMs && now - gLastMs < 30000) return;
  gLastMs = now;
  if (!gLoaded) load();
  tm lt;
  const Settings st = settings::get();
  if (!clk::localTime(lt)) {
    gPacked = 0;
    return;
  }
  const int y = lt.tm_year + 1900, m = lt.tm_mon + 1, d = lt.tm_mday;
  if (!gBorn) {  // Pepita is born today
    gBorn = (uint32_t)(y * 10000 + m * 100 + d);
    saveBorn();
  }
  Info in;
  if (gOverride != Kind::Count) {
    in.kind = gOverride;
    in.peak = gOverridePeak;
    if (in.kind == Kind::PetBirthday) in.years = 1;
  } else if (st.events) {
    in = forDate(y, m, d, gBorn / 10000, gBorn / 100 % 100, gBorn % 100, st.ownerBDay, st.ownerBMonth);
  }
  gPacked = pack(in);
  // One greeting with a gift per event and year, on the day itself, at a civil hour.
  if (in.kind == Kind::None || !in.peak || lt.tm_hour < 8 || lt.tm_hour >= 22) return;
  if (gGifted[(int)in.kind] == y) return;
  gGifted[(int)in.kind] = (uint16_t)y;
  saveGift(in.kind);
  const int coins = giftFor(in.kind);
  progress::addCoins(coins);
  char text[120];
  greet(in, coins, st.language != "en", text, sizeof(text));
  gPet.notify(NoticeKind::Event, Wish::None, text);
  sfx::play(sfx::Id::Gift);
  Serial.printf("[events] %s: gift of %d coins\n", name(in.kind, false), coins);
}

Info today() { return unpack(gPacked); }

const char* name(Kind k, bool it) {
  switch (k) {
    case Kind::Christmas: return it ? "Natale" : "Christmas";
    case Kind::NewYear: return it ? "Capodanno" : "New Year";
    case Kind::Valentine: return it ? "San Valentino" : "Valentine's day";
    case Kind::Easter: return it ? "Pasqua" : "Easter";
    case Kind::Halloween: return "Halloween";
    case Kind::PetBirthday: return it ? "Il mio compleanno" : "My birthday";
    case Kind::OwnerBirthday: return it ? "Il tuo compleanno" : "Your birthday";
    default: return "";
  }
}

uint8_t hat(Kind k) {
  switch (k) {
    case Kind::Christmas:
    case Kind::NewYear: return (uint8_t)pa::EventHat::Santa;
    case Kind::Halloween: return (uint8_t)pa::EventHat::Witch;
    case Kind::Easter: return (uint8_t)pa::EventHat::Bunny;
    case Kind::PetBirthday:
    case Kind::OwnerBirthday: return (uint8_t)pa::EventHat::Party;
    default: return 0;
  }
}

void promptNote(char* out, size_t n) {
  const Info in = today();
  switch (in.kind) {
    case Kind::None: out[0] = 0; break;
    case Kind::PetBirthday:
      snprintf(out, n, "today is YOUR birthday: you turn %u, you are thrilled", (unsigned)in.years);
      break;
    case Kind::OwnerBirthday: snprintf(out, n, "today is the owner's birthday: celebrate them"); break;
    default:
      snprintf(out, n, "%s%s", name(in.kind, false), in.peak ? ": today is the big day" : " season");
      break;
  }
}

void setOverride(Kind k, bool peak) {
  gOverride = k;
  gOverridePeak = peak;
  gLastMs = 0;  // recompute at the next tick
}

}  // namespace events
