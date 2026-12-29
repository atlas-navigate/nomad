// Every radio setting has a plain name and an explanation, and no abbreviation is left that NOMAD doesn't explain.
#include <cstdio>
#include <set>
#include "../firmware/core/app.h"
#include "check.h"
namespace nomad {
bool gunzip(const uint8_t *, size_t, std::vector<uint8_t> &, size_t) { return false; }
}
using namespace nomad;

static int strange(const std::string &key, const std::string &text) {                   // words in capitals that nobody explained
  static const std::set<std::string> FINE = {"NOMAD", "USB", "AM", "PM", "OK", "PIN", "GPS", "EST5EDT", "SSD1306", "SH1106", "SH1107", "WS85"};
  int n = 0;
  std::string w;
  for (char c : text + " ") {
    if (isalnum((unsigned char)c)) {
      w += c;
      continue;
    }
    int capitals = 0;
    for (char k : w) {
      capitals += isupper((unsigned char)k) != 0;
    }
    bool known = capitals < 2 || FINE.count(w) || (w.size() == 1);
    for (auto &one : WORDS) {
      known |= std::string(one.word).find(w) != std::string::npos;
    }
    known |= text.find("(" + w + ")") != std::string::npos;                             // the plain name stands in front of it
    known |= w == "CalTopo" || w == "BeiDou" || w == "NavIC";                            // names
    known |= key == "device.tzdef";                                                     // an example of the code itself
    if (!known) {
      printf("      %s: %s in \"%s\"\n", key.c_str(), w.c_str(), text.c_str());
      n++;
    }
    w.clear();
  }
  return n;
}

int main() {
  int missing = 0, strangers = 0, tall = 0, same = 0;
  std::set<std::string> used;
  auto check = [&](const std::string &section, const RadioField &f) {
    const PlainField *p = plainField(section.c_str(), f.name);
    if (!p || !*p->name || !*p->about) {
      missing++;
      printf("      %s.%s has no plain words\n", section.c_str(), f.name);
      return;
    }
    used.insert(p->key);
    strangers += strange(p->key, p->name) + strange(p->key, p->about) + (p->zero ? strange(p->key, p->zero) : 0);
    tall += Gfx::width(F16, p->name) > 400;
    for (int i = 0; i < f.choiceCount; i++) {
      const std::string key = f.choices[i].name;
      const PlainChoice *c = plainChoice(f.choices, key.c_str());
      if (!c && (key.find('_') != std::string::npos || (key.size() > 1 && isupper((unsigned char)key[1]))) && key.compare(0, 5, "BAUD_")) {
        missing++;
        printf("      %s: the choice %s has no plain words\n", p->key, key.c_str());
      }
      if (c) {
        strangers += strange(p->key, c->name) + strange(p->key, c->about);
        for (int j = 0; j < i; j++) {
          const PlainChoice *d = plainChoice(f.choices, f.choices[j].name);
          same += d && !strcmp(c->name, d->name);
        }
      }
    }
  };
  for (auto &f : RADIO_FIELDS) {
    check(RADIO_SECTIONS[f.section].name, f);
  }
  for (auto &f : OWNER_FIELDS) {
    check("owner", f);
  }
  for (int i : {CH_NAME, CH_KEY, CH_UP, CH_DOWN}) {
    check("channel", CH_FIELDS[i]);
  }
  for (auto &s : RADIO_SECTIONS) {
    const PlainSection *p = plainSection(s.name);
    missing += !p;
    strangers += p ? strange(s.name, p->name) + strange(s.name, p->about) : 0;
  }
  for (auto &p : PLAIN_FIELDS) {
    if (!used.count(p.key)) {
      missing++;
      printf("      %s belongs to no setting\n", p.key);
    }
  }
  for (auto &w : WORDS) {
    strangers += strange(w.word, w.meaning);
  }
  for (auto &m : GPS_MOVES) {
    strangers += strange(m.name, m.name) + strange(m.name, m.about);
  }
  for (auto &s : GPS_SYSTEMS) {
    strangers += strange(s.name, s.name) + strange(s.name, s.about);
  }
  printf("      %d settings, %d words explained\n", int(used.size()), WORD_COUNT);
  ok(!missing, "every setting, choice and page of the radio has plain words");
  ok(!strangers, "no abbreviation is left unexplained");
  ok(!tall && !same, "names fit on the screen, and no two choices have the same name");
  return bad != 0;
}
