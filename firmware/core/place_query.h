// What somebody means by a line of text such as "123 n main st, springfield il 62701": words, short forms, states and house numbers.
// The card only knows places by the start of their own name (see Router::find), so the rest of the line is taken apart here.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
namespace nomad {
typedef std::vector<std::string> Words;

// The same rule that made the names on the card (normKey in card-tools/nomadc.cpp): lower case, no ' and no ., one space between words.
inline Words placeWords(const char *text) {
  Words w;
  bool gap = true;
  size_t n = 0;
  for (; *text && n < 60; text++) {
    const unsigned char u = *text;
    if (isalnum(u) || u >= 0x80) {
      if (gap) {
        n += !w.empty();
        w.push_back("");
      }
      gap = false;
      w.back() += char(tolower(u));
      n++;
    } else if (u != '\'' && u != '.') {
      gap = true;
    }
  }
  return w;
}
inline std::string joined(const Words &w) {
  std::string s;
  for (auto &x : w) {
    s += (s.empty() ? "" : " ") + x;
  }
  return s;
}

// ---------------------------------------------------------------- short forms, written out the way OpenStreetMap does
struct ShortForm { const char *is, *means; };
constexpr ShortForm STREET_WORDS[] = {{"st", "street"}, {"ave", "avenue"}, {"av", "avenue"}, {"blvd", "boulevard"}, {"rd", "road"}, {"dr", "drive"}, {"ln", "lane"}, {"ct", "court"}, {"pl", "place"}, {"cir", "circle"}, {"ter", "terrace"},
                                      {"sq", "square"}, {"hwy", "highway"}, {"pkwy", "parkway"}, {"trl", "trail"}, {"fwy", "freeway"}, {"expy", "expressway"}};
constexpr ShortForm SIDES[] = {{"n", "north"}, {"s", "south"}, {"e", "east"}, {"w", "west"}, {"ne", "northeast"}, {"nw", "northwest"}, {"se", "southeast"}, {"sw", "southwest"}};
constexpr ShortForm FIRST_WORDS[] = {{"mt", "mount"}, {"ft", "fort"}};

template <size_t N> const char *writtenOut(const ShortForm (&list)[N], const std::string &w) {
  for (auto &f : list) {
    if (w == f.is || w == f.means) {
      return f.means;
    }
  }
  return nullptr;
}
inline Words writtenOut(Words w) {
  const Words was = w;
  for (size_t i = 0; i < w.size() && w.size() > 1; i++) {
    const bool first = i == 0, last = i + 1 == w.size();
    const char *street = writtenOut(STREET_WORDS, was[i]), *side = writtenOut(SIDES, was[i]), *front = writtenOut(FIRST_WORDS, was[i]);
    if (first && was[i] == "st") {
      w[i] = "saint";
    } else if (street && !first) {
      w[i] = street;
    } else if (side && (last || !writtenOut(STREET_WORDS, was[i + 1]))) {                // but "E Street" is a name
      w[i] = side;
    } else if (front && !last) {
      w[i] = front;
    }
  }
  return w;
}

// ---------------------------------------------------------------- states
// The smallest box around each state, in degrees. Boxes of neighbours overlap a little; what is asked for is always inside its own.
struct StateBox {
  const char *code, *name;
  float south, west, north, east;
  bool has(int32_t lat, int32_t lon) const { return lat >= south * 1e6f && lat <= north * 1e6f && lon >= west * 1e6f && lon <= east * 1e6f; }
};
constexpr StateBox STATE_BOXES[] = {
    {"al", "alabama", 30.14f, -88.48f, 35.01f, -84.88f},
    {"az", "arizona", 31.33f, -114.82f, 37.01f, -109.04f},
    {"ar", "arkansas", 33.00f, -94.62f, 36.51f, -89.64f},
    {"ca", "california", 32.53f, -124.49f, 42.01f, -114.13f},
    {"co", "colorado", 36.99f, -109.07f, 41.01f, -102.04f},
    {"ct", "connecticut", 40.95f, -73.74f, 42.06f, -71.78f},
    {"de", "delaware", 38.45f, -75.80f, 39.85f, -74.98f},
    {"dc", "district of columbia", 38.79f, -77.12f, 39.00f, -76.90f},
    {"fl", "florida", 24.39f, -87.64f, 31.01f, -79.97f},
    {"ga", "georgia", 30.35f, -85.61f, 35.01f, -80.75f},
    {"id", "idaho", 41.98f, -117.25f, 49.01f, -111.04f},
    {"il", "illinois", 36.96f, -91.52f, 42.51f, -87.01f},
    {"in", "indiana", 37.77f, -88.10f, 41.77f, -84.78f},
    {"ia", "iowa", 40.37f, -96.64f, 43.51f, -90.14f},
    {"ks", "kansas", 36.99f, -102.06f, 40.01f, -94.58f},
    {"ky", "kentucky", 36.49f, -89.58f, 39.15f, -81.96f},
    {"la", "louisiana", 28.85f, -94.05f, 33.02f, -88.75f},
    {"me", "maine", 42.91f, -71.09f, 47.46f, -66.88f},
    {"md", "maryland", 37.88f, -79.49f, 39.73f, -74.98f},
    {"ma", "massachusetts", 41.18f, -73.51f, 42.89f, -69.85f},
    {"mi", "michigan", 41.69f, -90.42f, 48.31f, -82.12f},
    {"mn", "minnesota", 43.49f, -97.25f, 49.39f, -89.48f},
    {"ms", "mississippi", 30.14f, -91.66f, 35.01f, -88.09f},
    {"mo", "missouri", 35.99f, -95.78f, 40.62f, -89.09f},
    {"mt", "montana", 44.35f, -116.06f, 49.01f, -104.03f},
    {"ne", "nebraska", 39.99f, -104.06f, 43.01f, -95.30f},
    {"nv", "nevada", 35.00f, -120.01f, 42.01f, -114.03f},
    {"nh", "new hampshire", 42.69f, -72.56f, 45.31f, -70.57f},
    {"nj", "new jersey", 38.92f, -75.57f, 41.36f, -73.88f},
    {"nm", "new mexico", 31.33f, -109.06f, 37.01f, -103.00f},
    {"ny", "new york", 40.47f, -79.77f, 45.02f, -71.85f},
    {"nc", "north carolina", 33.83f, -84.33f, 36.59f, -75.40f},
    {"nd", "north dakota", 45.93f, -104.05f, 49.01f, -96.55f},
    {"oh", "ohio", 38.40f, -84.83f, 41.98f, -80.51f},
    {"ok", "oklahoma", 33.61f, -103.01f, 37.01f, -94.43f},
    {"or", "oregon", 41.99f, -124.60f, 46.30f, -116.46f},
    {"pa", "pennsylvania", 39.71f, -80.53f, 42.28f, -74.68f},
    {"ri", "rhode island", 41.14f, -71.91f, 42.02f, -71.11f},
    {"sc", "south carolina", 32.03f, -83.36f, 35.22f, -78.53f},
    {"sd", "south dakota", 42.47f, -104.06f, 45.95f, -96.43f},
    {"tn", "tennessee", 34.98f, -90.32f, 36.68f, -81.64f},
    {"tx", "texas", 25.83f, -106.66f, 36.51f, -93.50f},
    {"ut", "utah", 36.99f, -114.06f, 42.01f, -109.04f},
    {"vt", "vermont", 42.72f, -73.44f, 45.02f, -71.46f},
    {"va", "virginia", 36.54f, -83.68f, 39.47f, -75.16f},
    {"wa", "washington", 45.54f, -124.85f, 49.01f, -116.91f},
    {"wv", "west virginia", 37.20f, -82.65f, 40.64f, -77.71f},
    {"wi", "wisconsin", 42.49f, -92.89f, 47.31f, -86.24f},
    {"wy", "wyoming", 40.99f, -111.06f, 45.01f, -104.05f},
};
// The state these words end with, and how many of them it takes.
inline const StateBox *stateAtEnd(const Words &w, size_t &used) {
  for (used = std::min<size_t>(3, w.size()); used; used--) {                             // "west virginia" before "virginia"
    const std::string end = joined({w.end() - used, w.end()});
    for (auto &s : STATE_BOXES) {
      if (end == s.name || end == s.code) {
        return &s;
      }
    }
  }
  return nullptr;
}
inline bool allDigits(const std::string &s) { return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos; }

// ---------------------------------------------------------------- one street, written in different ways
// "US 191", "US Highway 191" and "U.S. Route 191" are one road, and so are "GA 20", "State Route 20" and "Highway 20".
inline Words plainRoad(const Words &w) {
  size_t n = 1;
  while (n < w.size() && !isdigit((unsigned char)w[n][0])) {
    n++;
  }
  if (n >= w.size()) {
    return w;
  }
  const std::string &number = w[n];                     // "191" or "19a", but not "38th"
  if (!allDigits(number) && !(isalpha((unsigned char)number.back()) && allDigits(number.substr(0, number.size() - 1)))) {
    return w;
  }
  static const ShortForm OWNER[] = {{"us", "us"}, {"state", "state"}, {"sr", "state"}, {"sh", "state"}, {"county", "county"}, {"co", "county"}, {"cr", "county"}, {"township", "township"}, {"interstate", "interstate"}, {"fm", "fm"}};
  size_t at = n;
  bool road = false, highway = false;
  while (at && (w[at - 1] == "highway" || w[at - 1] == "hwy" || w[at - 1] == "route" || w[at - 1] == "rte" || w[at - 1] == "road" || w[at - 1] == "rd")) {
    at--;
    road = true;
    highway |= w[at] != "road" && w[at] != "rd";
  }
  std::string kind = highway ? "state" : "";
  if (at) {
    const std::string &owner = w[at - 1];
    bool known = false;
    for (auto &o : OWNER) {
      if (owner == o.is && (road || owner != "co")) {    // "CO 7" is in Colorado, "Co Rd 7" in a county
        kind = o.means;
        known = true;
      }
    }
    for (auto &s : STATE_BOXES) {
      if (!known && owner == s.code && (road || owner != "ne")) {                        // "NE 5" is northeast
        kind = "state";
        known = true;
      }
    }
    at -= known;
  }
  if (kind.empty()) {
    return w;                                           // "Forest Road 12"
  }
  Words out(w.begin(), w.begin() + at);
  out.push_back(kind);
  out.insert(out.end(), w.begin() + n, w.end());
  return out;
}
inline bool isSide(const std::string &s) {
  for (auto &f : SIDES) {
    if (s == f.means) {
      return true;
    }
  }
  return false;
}
// The same street with its directions left out or in another place: "East 38th Street South" is "E 38th St" in many lists. A street
// without any can be the north or the south part of it.
inline std::vector<Words> otherSides(const Words &name) {
  const Words w = writtenOut(name);
  Words base = w, sides;
  std::vector<Words> all;
  if (base.size() > 1 && isSide(base.back())) {
    sides.push_back(base.back());
    base.pop_back();
    all.push_back(base);
  }
  if (base.size() > 1 && isSide(base[0])) {
    sides.push_back(base[0]);
    base.erase(base.begin());
    all.push_back({w.begin() + 1, w.end()});
    all.push_back(base);
  }
  if (sides.empty()) {
    sides = {"north", "south", "east", "west"};
  }
  for (auto &s : sides) {
    Words front = base, back = base;
    front.insert(front.begin(), s);
    back.push_back(s);
    for (auto &one : {front, back}) {
      if (one != w) {
        all.push_back(one);
      }
    }
  }
  return all;
}

// The house number that the text starts with, taken off `w`. "31-10" as Queens writes it is 3110, and "12b" is 12. 0 when there is none.
inline uint32_t takeHouseNumber(const char *text, Words &w) {
  if (w.size() < 2 || !isdigit((unsigned char)w[0][0])) {
    return 0;
  }
  std::string n = w[0];
  size_t used = 1;
  text += strspn(text, " ");
  const size_t dash = strcspn(text, "-, ");
  if (text[dash] == '-' && w.size() > 2 && w[1].size() == 2 && allDigits(w[1])) {
    n += w[1];
    used = 2;
  } else if (n.size() > 1 && isalpha((unsigned char)n.back())) {
    n.pop_back();
  }
  if (!allDigits(n) || n.size() > 9) {
    return 0;
  }
  w.erase(w.begin(), w.begin() + used);
  return strtoul(n.c_str(), nullptr, 10);
}
}  // namespace nomad
