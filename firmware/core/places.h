// The places a person saved: Home, Work and any others with a name of their own. They stay on this NOMAD.
#pragma once
#include <string>
#include <vector>
#include "router.h"
namespace nomad {
struct SavedPlace {
  enum Kind : uint8_t { OTHER, HOME, WORK } kind = OTHER;
  Point at{};
  std::string name;                                     // for Home and Work: where that is
  std::string title() const { return kind == HOME ? "Home" : kind == WORK ? "Work" : name; }
};
class Places {
 public:
  static constexpr size_t MOST = 200, NAME_MOST = 60;
  std::vector<SavedPlace> all;
  const SavedPlace *find(Point at) const {
    for (auto &p : all) {
      if (p.at.lat == at.lat && p.at.lon == at.lon) {
        return &p;
      }
    }
    return nullptr;
  }
  const SavedPlace *find(SavedPlace::Kind kind) const {
    for (auto &p : all) {
      if (p.kind == kind) {
        return &p;
      }
    }
    return nullptr;
  }
  // There is one Home and one Work, and one name for each spot. False: the list is full.
  bool put(SavedPlace s) {
    auto old = [&](const SavedPlace &p) { return (p.at.lat == s.at.lat && p.at.lon == s.at.lon) || (s.kind != SavedPlace::OTHER && p.kind == s.kind); };
    if (all.size() - std::count_if(all.begin(), all.end(), old) >= MOST) {
      return false;
    }
    all.erase(std::remove_if(all.begin(), all.end(), old), all.end());
    s.name = clean(s.name);
    all.push_back(std::move(s));
    return true;
  }
  void remove(Point at) {
    all.erase(std::remove_if(all.begin(), all.end(), [&](const SavedPlace &p) { return p.at.lat == at.lat && p.at.lon == at.lon; }), all.end());
  }
  // Those with this text anywhere in the name.
  std::vector<SavedPlace> matching(const std::string &text, size_t most) const {
    std::vector<SavedPlace> some;
    const std::string key = joined(placeWords(text.c_str()));
    for (auto &p : all) {
      if (!key.empty() && some.size() < most && joined(placeWords(p.title().c_str())).find(key) != std::string::npos) {
        some.push_back(p);
      }
    }
    return some;
  }
  // One line for each: kind, latitude and longitude in millionths of a degree, name.
  std::string dump() const {
    std::string s;
    for (auto &p : all) {
      s += std::to_string(p.kind) + " " + std::to_string(p.at.lat) + " " + std::to_string(p.at.lon) + " " + p.name + "\n";
    }
    return s;
  }
  void load(const std::string &d) {
    all.clear();
    for (size_t from = 0; from < d.size();) {
      const size_t end = std::min(d.find('\n', from), d.size());
      const std::string line = d.substr(from, end - from);
      from = end + 1;
      int kind = 0, name = 0;
      long lat = 0, lon = 0;
      if (sscanf(line.c_str(), "%d %ld %ld %n", &kind, &lat, &lon, &name) < 3 || !name || kind < 0 || kind > SavedPlace::WORK || labs(lat) > 90000000 || labs(lon) > 180000000) {
        continue;                                       // a broken line costs that place, not the others
      }
      SavedPlace p;
      p.kind = SavedPlace::Kind(kind);
      p.at = {int32_t(lat), int32_t(lon)};
      p.name = clean(line.substr(name));
      if (p.kind != SavedPlace::OTHER || !p.name.empty()) {
        put(p);
      }
    }
  }
  static std::string clean(std::string s) {             // one line, no spaces around it, not too long
    for (char &c : s) {
      if ((unsigned char)c < 32) {
        c = ' ';
      }
    }
    s.erase(0, std::min(s.find_first_not_of(' '), s.size()));
    s.resize(std::min(s.size(), NAME_MOST));
    s.erase(s.find_last_not_of(' ') + 1);
    return s;
  }
};
}  // namespace nomad
