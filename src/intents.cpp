// -----------------------------------------------------------------------------
//  intents.cpp - small rule-based parser (Italian + English) on top of the
//  speech-to-text transcript. Works offline and answers instantly.
// -----------------------------------------------------------------------------
#include "intents.h"

#include <string>
#include <vector>

#include "clock_service.h"

namespace intents {
namespace {

using std::string;

// One spoken word: normalised form for matching (lower case ASCII, accents
// folded, apostrophes removed: "mezz'ora" -> "mezzora") and the original
// spelling for the text we store (keeps accents and capitals).
struct Tok {
  string n;
  string o;
  bool comma = false;  // a comma followed it (list separator)
};
using Words = std::vector<Tok>;

string fold(const string& in) {
  string o;
  const uint8_t* p = (const uint8_t*)in.c_str();
  while (*p) {
    if (*p == 0xC3 && p[1]) {
      const uint8_t d = p[1] | 0x20;
      if (d >= 0xA0 && d <= 0xA5) o += 'a';
      else if (d >= 0xA8 && d <= 0xAB) o += 'e';
      else if (d >= 0xAC && d <= 0xAF) o += 'i';
      else if (d >= 0xB2 && d <= 0xB6) o += 'o';
      else if (d >= 0xB9 && d <= 0xBC) o += 'u';
      p += 2;
    } else if (*p < 0x80) {
      const char c = (char)tolower(*p++);
      if (isalnum((uint8_t)c) || (c == ':' && !o.empty() && isdigit((uint8_t)o.back()))) o += c;
    } else {
      ++p;
      while ((*p & 0xC0) == 0x80) ++p;
    }
  }
  return o;
}

Words tokenize(const char* s) {
  Words w;
  string cur;
  auto flush = [&] {
    if (cur.empty()) return;
    Tok t;
    // trailing punctuation
    while (!cur.empty() && strchr(".,!?;:\"", cur.back())) {
      if (cur.back() == ',') t.comma = true;
      cur.pop_back();
    }
    while (!cur.empty() && strchr("\"'(", cur.front())) cur.erase(0, 1);
    t.o = cur;
    t.n = fold(cur);
    if (!t.n.empty()) w.push_back(t);
    else if (t.comma && !w.empty()) w.back().comma = true;
    cur.clear();
  };
  for (const char* p = s; *p; ++p) {
    if (*p == ' ' || *p == '\t' || *p == '\n') flush();
    else cur += *p;
  }
  flush();
  return w;
}

std::vector<string> phrase(const char* p) {
  std::vector<string> v;
  string cur;
  for (; *p; ++p) {
    if (*p == ' ') {
      if (!cur.empty()) v.push_back(cur);
      cur.clear();
    } else {
      cur += *p;
    }
  }
  if (!cur.empty()) v.push_back(cur);
  return v;
}

// Does `w` contain phrase `p` at position `at`?
bool matchAt(const Words& w, size_t at, const char* p) {
  const auto ph = phrase(p);
  if (at + ph.size() > w.size()) return false;
  for (size_t i = 0; i < ph.size(); ++i) if (w[at + i].n != ph[i]) return false;
  return true;
}
size_t phraseLen(const char* p) { return phrase(p).size(); }
// First position of phrase p at or after `from`, or npos.
size_t find(const Words& w, const char* p, size_t from = 0) {
  for (size_t i = from; i < w.size(); ++i) if (matchAt(w, i, p)) return i;
  return string::npos;
}

string joinOrig(const Words& w, size_t from, size_t to) {
  string s;
  for (size_t i = from; i < to && i < w.size(); ++i) {
    if (!s.empty()) s += ' ';
    s += w[i].o;
  }
  return s;
}

string capitalize(string s) {
  if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] -= 32;
  return s;
}

bool isFiller(const string& n) {
  static const char* const k[] = {"di", "che", "to", "that", "per", "il", "lo", "la", "i", "gli",
                                  "le", "l", "un", "una", "uno", "del", "della", "dei", "delle",
                                  "degli", "dello", "the", "some", "a", "an", "of", "please"};
  for (const char* f : k) if (n == f) return true;
  return false;
}

void stripLeading(Words& w, std::initializer_list<const char*> fillers) {
  bool again = true;
  while (again && !w.empty()) {
    again = false;
    for (const char* f : fillers) {
      if (w[0].n == f) {
        w.erase(w.begin());
        again = true;
        break;
      }
    }
  }
}

int number(const string& w) {
  if (!w.empty() && isdigit((uint8_t)w[0])) return atoi(w.c_str());
  static const struct {
    const char* w;
    int n;
  } k[] = {{"un", 1},       {"uno", 1},      {"una", 1},     {"a", 1},        {"an", 1},
           {"one", 1},      {"due", 2},      {"two", 2},     {"tre", 3},      {"three", 3},
           {"quattro", 4},  {"four", 4},     {"cinque", 5},  {"five", 5},     {"sei", 6},
           {"six", 6},      {"sette", 7},    {"seven", 7},   {"otto", 8},     {"eight", 8},
           {"nove", 9},     {"nine", 9},     {"dieci", 10},  {"ten", 10},     {"undici", 11},
           {"dodici", 12},  {"quindici", 15}, {"fifteen", 15}, {"venti", 20},   {"twenty", 20},
           {"trenta", 30},  {"thirty", 30},  {"quaranta", 40}, {"quarantacinque", 45}};
  for (const auto& e : k) if (w == e.w) return e.n;
  return -1;
}

bool isMinutes(const string& w) {
  return w == "minuto" || w == "minuti" || w == "min" || w == "minute" || w == "minutes";
}
bool isHours(const string& w) { return w == "ora" || w == "ore" || w == "hour" || w == "hours"; }

void erase(Words& w, size_t a, size_t b) { w.erase(w.begin() + a, w.begin() + std::min(b, w.size())); }

// Finds a time expression in `w` and removes its words. Returns epoch or 0.
time_t parseTime(Words& w) {
  if (!clk::valid()) return 0;
  const time_t now = time(nullptr);
  bool tomorrow = false, pm = false;
  for (size_t i = 0; i < w.size(); ++i) {
    const string& n = w[i].n;
    if (n == "domani" || n == "tomorrow") {
      tomorrow = true;
      erase(w, i, i + 1);
      --i;
    } else if (n == "stasera" || n == "tonight" || n == "pm") {
      pm = true;
      erase(w, i, i + 1);
      --i;
    } else if ((n == "sera" || n == "pomeriggio") && i && w[i - 1].n == "di") {
      pm = true;
      erase(w, i - 1, i + 1);
      i -= 2;
    } else if (n == "stamattina" || n == "am") {
      erase(w, i, i + 1);
      --i;
    }
  }
  for (size_t i = 0; i + 1 < w.size(); ++i) {
    const string& a = w[i].n;
    const string& b = w[i + 1].n;
    // Relative: "tra|fra|in" N minuti/ore, mezz'ora, un'ora, un quarto d'ora
    if (a == "tra" || a == "fra" || a == "in") {
      if (b == "mezzora" || b == "unora" || b == "half" || b == "an") {
        size_t end = i + 2;
        int secs = b == "mezzora" ? 1800 : 3600;
        if (b == "half") { secs = 1800; while (end < w.size() && (w[end].n == "an" || isHours(w[end].n))) ++end; }
        if (b == "an" && end < w.size() && isHours(w[end].n)) ++end;
        else if (b == "an") continue;
        erase(w, i, end);
        return now + secs;
      }
      if (b == "un" && i + 2 < w.size() && w[i + 2].n == "quarto") {
        size_t end = i + 3;
        while (end < w.size() && (w[end].n == "dora" || w[end].n == "d" || isHours(w[end].n))) ++end;
        erase(w, i, end);
        return now + 900;
      }
      const int n = number(b);
      if (n > 0 && i + 2 < w.size() && (isMinutes(w[i + 2].n) || isHours(w[i + 2].n))) {
        const int mult = isHours(w[i + 2].n) ? 3600 : 60;
        erase(w, i, i + 3);
        return now + (time_t)n * mult;
      }
    }
    // Absolute: "alle 18", "alle 18:30", "alle 8 e mezza", "at 6 pm", "a mezzogiorno"
    if (a == "alle" || a == "alluna" || a == "at" || a == "a" || a == "verso" || a == "per") {
      int h = -1, m = 0;
      size_t end = i + 2;
      if (a == "alluna") { h = 1; end = i + 1; }
      else if (b == "mezzogiorno" || b == "noon") h = 12;
      else if (b == "mezzanotte" || b == "midnight") h = 0;
      else if (b.find(':') != string::npos) sscanf(b.c_str(), "%d:%d", &h, &m);
      else h = number(b);
      if (h < 0 || h > 23 || (a == "a" && number(b) >= 0 && b.find(':') == string::npos &&
                              !(i + 2 < w.size() && w[i + 2].n == "e"))) {
        if (a != "a" || h < 0) continue;  // "a" alone is too ambiguous unless "a 18:30"
      }
      if (end + 1 < w.size() && w[end].n == "e") {
        const string& c = w[end + 1].n;
        const int mm = number(c);
        if (c == "mezza" || c == "mezzo") { m = 30; end += 2; }
        else if (c == "un" && end + 2 < w.size() && w[end + 2].n == "quarto") { m = 15; end += 3; }
        else if (mm >= 0 && mm < 60) { m = mm; end += 2; if (end < w.size() && isMinutes(w[end].n)) ++end; }
      }
      if (pm && h < 12) h += 12;
      erase(w, i, end);
      tm lt;
      localtime_r(&now, &lt);
      time_t at = clk::localEpoch(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, h, m);
      if (!tomorrow && at <= now) {
        // "alle 8" said at 10:00: this evening if it fits, otherwise tomorrow
        if (h < 12 && at + 12 * 3600 > now) at += 12 * 3600;
        else at += 24 * 3600;
      }
      if (tomorrow) at += 24 * 3600;
      return at;
    }
  }
  return 0;
}

// Items separated by commas or "e"/"and": "latte, uova e pane"
string splitItems(const Words& w, size_t from, size_t to) {
  string out, cur;
  auto flush = [&] {
    if (!cur.empty()) {
      if (!out.empty()) out += '\n';
      out += capitalize(cur);
    }
    cur.clear();
  };
  for (size_t i = from; i < to && i < w.size(); ++i) {
    const string& n = w[i].n;
    if (n == "e" || n == "ed" || n == "and") {
      flush();
      continue;
    }
    if (cur.empty() && isFiller(n)) continue;  // articles at the start of an item
    if (!cur.empty()) cur += ' ';
    cur += w[i].o;
    if (w[i].comma) flush();
  }
  flush();
  return out;
}

struct TrickWord {
  const char* phrase;
  Trick t;
};
const TrickWord kTricks[] = {
    {"seduta", Trick::Sit},       {"seduto", Trick::Sit},      {"siediti", Trick::Sit},
    {"sit", Trick::Sit},          {"zampa", Trick::Paw},       {"paw", Trick::Paw},
    {"shake", Trick::Paw},        {"rotola", Trick::Roll},     {"roll", Trick::Roll},
    {"salta", Trick::Jump},       {"jump", Trick::Jump},       {"abbaia", Trick::Bark},
    {"parla", Trick::Bark},       {"speak", Trick::Bark},      {"bark", Trick::Bark},
    {"gira", Trick::Spin},        {"girati", Trick::Spin},     {"giro", Trick::Spin},
    {"spin", Trick::Spin},        {"fai il morto", Trick::PlayDead}, {"bang", Trick::PlayDead},
    {"play dead", Trick::PlayDead},
};

}  // namespace

Intent parse(const String& said, const String& petName) {
  Intent in;
  Words w = tokenize(said.c_str());
  const string name = fold(petName.c_str());

  // Greeting and/or name in front: "ehi Pepita, ..." / "Pepita ..."
  bool called = false;
  for (int pass = 0; pass < 2 && !w.empty(); ++pass) {
    const string& n = w[0].n;
    if (n == "ehi" || n == "hey" || n == "ciao" || n == "hi" || n == "ok" || n == "brava" ||
        n == "bravo" || n == "dai" || n == "su") {
      erase(w, 0, 1);
    } else if (!name.empty() && n == name) {
      erase(w, 0, 1);
      called = true;
    }
  }
  if (!w.empty() && !name.empty() && w.back().n == name && w.size() <= 4) {
    w.pop_back();  // "seduta Pepita!"
    called = true;
  }
  if (w.empty()) {
    if (called) in.type = Intent::NameCall;
    return in;
  }

  // ---- Tricks: short commands only ----
  if (w.size() <= 4) {
    for (const auto& k : kTricks) {
      if (find(w, k.phrase) != string::npos) {
        in.type = Intent::DoTrick;
        in.trick = k.t;
        return in;
      }
    }
  }

  // ---- Relax sounds: "metti la pioggia", "fammi sentire le onde", "basta suoni" ----
  {
    static const char* const kStop[] = {"basta suoni", "basta musica", "spegni i suoni", "spegni la musica",
                                        "ferma i suoni", "ferma la musica", "stop suoni", "stop the sounds",
                                        "stop the music", "turn off the sounds"};
    for (const char* p : kStop) {
      if (find(w, p) != string::npos) {
        in.type = Intent::Relax;
        in.value = 255;
        return in;
      }
    }
    static const struct {
      const char* p;
      uint8_t s;
    } kSnd[] = {{"pioggia", 0},     {"rain", 0},         {"onde", 1},          {"rumore del mare", 1},
                {"waves", 1},       {"rumore rosa", 2},  {"rumore bianco", 2}, {"white noise", 2},
                {"pink noise", 2},  {"camino", 3},       {"scoppiettio", 3},   {"fireplace", 3},
                {"ninna nanna", 4}, {"carillon", 4},     {"lullaby", 4},       {"respirazione", 5},
                {"esercizio di respiro", 5},             {"breathing", 5}};
    static const char* const kVerb[] = {"metti", "mettimi", "suona", "suonami", "fammi sentire", "accendi",
                                        "riproduci", "fai partire", "facciamo", "fare un esercizio", "play", "put on", "start"};
    bool verb = w.size() <= 3;
    for (const char* v : kVerb) verb = verb || find(w, v) != string::npos;
    if (verb) {
      for (const auto& k : kSnd) {
        if (find(w, k.p) != string::npos) {
          in.type = Intent::Relax;
          in.value = k.s;
          return in;
        }
      }
    }
  }

  // ---- Notes ----
  static const char* const kNote[] = {"prendi nota", "prendi un appunto", "segna", "annota",
                                      "scrivi", "nota", "appunto", "take a note", "make a note",
                                      "note", "write down"};
  for (const char* p : kNote) {
    if (!matchAt(w, 0, p)) continue;
    Words rest(w.begin() + phraseLen(p), w.end());
    stripLeading(rest, {"che", "di", "that", "to", "questo", "this"});
    if (rest.empty()) break;
    in.type = Intent::Note;
    in.text = capitalize(joinOrig(rest, 0, rest.size())).c_str();
    return in;
  }

  // ---- Shopping list / to-do with "aggiungi X alla spesa / alle cose da fare" ----
  static const char* const kAdd[] = {"aggiungi", "metti", "add", "put", "segna"};
  static const char* const kShopTail[] = {"alla lista della spesa", "nella lista della spesa",
                                          "alla spesa", "nella spesa", "in lista",
                                          "to the shopping list", "to my shopping list",
                                          "to shopping list", "on the shopping list",
                                          "to the list"};
  static const char* const kTodoTail[] = {"alla lista delle cose da fare", "alle cose da fare",
                                          "ai da fare", "tra le cose da fare", "to my to do list",
                                          "to the to do list", "to my to do", "to do list"};
  for (const char* verb : kAdd) {
    if (!matchAt(w, 0, verb)) continue;
    for (const char* tail : kShopTail) {
      const size_t p = find(w, tail, 1);
      if (p == string::npos || p < 2) continue;
      in.type = Intent::Shopping;
      in.text = splitItems(w, 1, p).c_str();
      return in;
    }
    for (const char* tail : kTodoTail) {
      const size_t p = find(w, tail, 1);
      if (p == string::npos || p < 2) continue;
      in.type = Intent::Todo;
      in.text = capitalize(joinOrig(w, 1, p)).c_str();
      return in;
    }
  }
  if (matchAt(w, 0, "compra") || matchAt(w, 0, "comprare") || matchAt(w, 0, "buy")) {
    in.type = Intent::Shopping;
    in.text = splitItems(w, 1, w.size()).c_str();
    return in;
  }

  // ---- Reminders ----
  static const char* const kRemind[] = {"ricordami", "ricorda mi", "ricordati di ricordarmi",
                                        "promemoria", "remind me", "set a reminder"};
  for (const char* p : kRemind) {
    if (!matchAt(w, 0, p)) continue;
    Words rest(w.begin() + phraseLen(p), w.end());
    const time_t at = parseTime(rest);
    stripLeading(rest, {"di", "che", "to", "that", "per", "devo", "i", "need", "have"});
    if (at && !rest.empty()) {
      in.type = Intent::Reminder;
      in.at = at;
      in.text = capitalize(joinOrig(rest, 0, rest.size())).c_str();
    }
    return in;  // without a time Claude will try
  }

  // ---- To-do ----
  static const char* const kTodo[] = {"devo", "da fare", "to do", "i need to", "i have to"};
  for (const char* p : kTodo) {
    if (!matchAt(w, 0, p) || w.size() <= phraseLen(p)) continue;
    in.type = Intent::Todo;
    in.text = capitalize(joinOrig(w, phraseLen(p), w.size())).c_str();
    return in;
  }
  return in;
}

const char* trickName(Trick t) {
  switch (t) {
    case Trick::Sit: return "sit";
    case Trick::Paw: return "paw";
    case Trick::Roll: return "roll over";
    case Trick::Jump: return "jump";
    case Trick::Bark: return "bark";
    case Trick::Spin: return "spin";
    case Trick::PlayDead: return "play dead";
    default: return "";
  }
}

time_t parseWhen(const char* s) {
  int y, mo, d, h, mi;
  if (!s || sscanf(s, "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) != 5) return 0;
  if (y < 2024 || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59) return 0;
  return clk::localEpoch(y, mo, d, h, mi);
}

}  // namespace intents
