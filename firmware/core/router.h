// On-device routing over the ROADS file. No graph in RAM: a bidirectional upward search
// touches a few hundred junctions, then the winning path is unpacked one road at a time.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <vector>
#include "houses.h"
#include "page_store.h"
#include "place_query.h"
namespace nomad {
struct Point { int32_t lat, lon; };                                       // 1e-6 degrees
inline double distM(Point a, Point b) { double y = (b.lat - a.lat) * 0.1113195, x = (b.lon - a.lon) * 0.1113195 * cos((a.lat + b.lat) * 0.5e-6 * M_PI / 180); return sqrt(x * x + y * y); }
inline double bearing(Point a, Point b) { double y = b.lat - a.lat, x = (b.lon - a.lon) * cos((a.lat + b.lat) * 0.5e-6 * M_PI / 180); double d = atan2(x, y) * 180 / M_PI; return d < 0 ? d + 360 : d; }
inline double turnAngle(double from, double to) { double d = to - from; while (d > 180) d -= 360; while (d < -180) d += 360; return d; }   // + is right

struct Snap { uint32_t road = NONE, twin = NONE; float frac = 0, dist = 1e9; Point at{}; double heading = 0; };   // twin = same street, other way

class Router {
 public:
  Header H{}; PageStore store; Houses houses; uint32_t settled = 0;
  template <class S> bool open(S src, uint32_t cachePages) { return store.open(src, cachePages) && header(); }
  bool open(ReadAt r, uint32_t cachePages, void *(*alloc)(size_t)) { return store.open(r, cachePages, alloc) && header(); }
  bool header() { return store.readRaw(0, &H, sizeof H) && H.magic == ROADS_MAGIC && H.version == 1; }
  Road road(uint32_t i) { return store.get<Road>(H.road.off + uint64_t(i) * sizeof(Road)); }
  void name(uint32_t off, char *out, size_t n) { str(H.names, off, out, n); }
  void geometry(const Road &r, std::vector<Point> &v) {                    // in travel direction
    v.resize(r.npts); uint64_t o = H.geom.off + uint64_t(r.geom) * 4; Point p = store.get<Point>(o); v[0] = p; int16_t buf[128]; uint32_t i = 1;
    while (i < r.npts) { uint32_t m = std::min<uint32_t>(64, r.npts - i); store.read(o + 8 + 4 * (i - 1), buf, m * 4); for (uint32_t k = 0; k < m; k++) { p.lat += buf[2 * k]; p.lon += buf[2 * k + 1]; v[i++] = p; } }
    if (r.flags & F_REV) std::reverse(v.begin(), v.end());
  }
  // Nearest drivable road. heading < 0 means unknown; otherwise roads pointing the wrong way cost extra.
  bool snap(Point p, double heading, Snap &best, float maxDist = 1500) {
    best = Snap{}; float bestScore = 1e9; const int C = 1000000 / CELLS_PER_DEG; int cy = fdiv(p.lat, C) - H.lat0, cx = fdiv(p.lon, C) - H.lon0; std::vector<Point> g; std::vector<uint32_t> seen;
    for (int ring = 0; ring <= 2; ring++) {
      if (ring == 2 && bestScore < 400) break;
      for (int y = cy - ring; y <= cy + ring; y++) for (int x = cx - ring; x <= cx + ring; x++) {
        if (std::max(abs(y - cy), abs(x - cx)) != ring || y < 0 || x < 0 || y >= (int)H.rows || x >= (int)H.cols) continue;
        uint32_t se[2]; store.read(H.grid.off + 4ull * (uint64_t(y) * H.cols + x), se, 8);
        for (uint32_t k = se[0]; k < se[1]; k++) {
          uint32_t id = store.get<uint32_t>(H.cellRoads.off + 4ull * k); Road r = road(id); if (std::find(seen.begin(), seen.end(), id) != seen.end()) continue; if (ring) seen.push_back(id);
          geometry(r, g); double tot = 0, bestAt = 0; float bd = 1e9; Point bp{}; double bh = 0; double cl = cos(p.lat * 1e-6 * M_PI / 180);
          for (size_t i = 1; i < g.size(); i++) { double ax = (g[i - 1].lon - p.lon) * cl, ay = g[i - 1].lat - p.lat, bx = (g[i].lon - p.lon) * cl, by = g[i].lat - p.lat, dx = bx - ax, dy = by - ay, L = dx * dx + dy * dy, t = L > 0 ? std::clamp(-(ax * dx + ay * dy) / L, 0.0, 1.0) : 0, qx = ax + t * dx, qy = ay + t * dy; float d = sqrt(qx * qx + qy * qy) * 0.1113195; double sl = sqrt(L) * 0.1113195; if (d < bd) { bd = d; bestAt = tot + t * sl; bp = {int32_t(p.lat + qy), int32_t(p.lon + qx / cl)}; bh = bearing(g[i - 1], g[i]); } tot += sl; }
          float score = bd; if (heading >= 0) { double a = fabs(turnAngle(heading, bh)); score += a > 60 ? 45 : a * .15; } if (r.cls == SERVICE) score += 6;
          if (score < bestScore) { bestScore = score; best.road = id; best.frac = tot > 0 ? bestAt / tot : 0; best.dist = bd; best.at = bp; best.heading = bh; }
        }
      }
    }
    if (best.road == NONE || best.dist > maxDist) return false;
    Road r = road(best.road); if (!(r.flags & F_ONEWAY)) for (uint32_t k : {best.road - 1, best.road + 1}) if (k < H.roads) { Road q = road(k); if (q.geom == r.geom && ((q.flags ^ r.flags) & F_REV)) best.twin = k; }
    return true;
  }
  struct Leg { uint32_t road; float from, to; };                           // fraction of the road that is driven
  // Travel time in ms, or NONE. Afterwards call next() until it returns false.
  uint32_t route(const Snap &a, const Snap &b, bool keepDirection = false) {
    stack_.clear(); head_.clear(); tail_.clear(); settled = 0; best_ = NONE; meet_ = NONE; F_.clear(); B_.clear();
    Road ra = road(a.road), rb = road(b.road); directRoad_ = NONE; uint32_t direct = NONE;
    auto same = [&](uint32_t x, float fa, uint32_t y, float fb, uint32_t ms) { if (x == y && x != NONE && fb >= fa) { uint32_t c = (fb - fa) * ms; if (c < direct) direct = c, directRoad_ = x, dA_ = fa, dB_ = fb; } };
    same(a.road, a.frac, b.road, b.frac, ra.ms); if (!keepDirection) same(a.twin, 1 - a.frac, b.road, b.frac, rb.ms); same(a.road, a.frac, b.twin, 1 - b.frac, ra.ms); if (!keepDirection && a.twin != NONE) same(a.twin, 1 - a.frac, b.twin, 1 - b.frac, road(a.twin).ms);
    startRoad_[0] = a.road; startRoad_[1] = keepDirection ? NONE : a.twin; endRoad_[0] = b.road; endRoad_[1] = b.twin; fA_ = a.frac; fB_ = b.frac;
    push(F_, ra.head, (1 - a.frac) * ra.ms, NONE, 0); if (startRoad_[1] != NONE) { Road t = road(a.twin); push(F_, t.head, a.frac * t.ms, NONE, 1); }
    push(B_, rb.tail, b.frac * rb.ms, NONE, 0); if (b.twin != NONE) { Road t = road(b.twin); push(B_, t.tail, (1 - b.frac) * t.ms, NONE, 1); }
    while (true) { uint32_t f = F_.top(), g = B_.top(); if (std::min(f, g) >= best_) break; if (f <= g) step(F_, B_, true); else step(B_, F_, false); }
    if (direct <= best_) { if (direct == NONE) return NONE; best_ = direct; tail_.push_back({directRoad_, dA_, dB_}); return best_; }
    if (best_ == NONE) return NONE; directRoad_ = NONE;
    // Forward half (meet -> start) and backward half (meet -> end), as packed arcs.
    std::vector<Pack> fw; uint32_t v = meet_; while (true) { Lab &l = F_.at(v); if (l.parent == NONE) { int s = l.root; head_.push_back({startRoad_[s], s ? 1 - fA_ : fA_, 1}); break; } fw.push_back({l.parent, v, l.via}); v = l.parent; }
    std::vector<Pack> bw; v = meet_; int er = 0; while (true) { Lab &l = B_.at(v); if (l.parent == NONE) { er = l.root; break; } bw.push_back({v, l.parent, l.via}); v = l.parent; }
    endLeg_ = {endRoad_[er], 0, er ? 1 - fB_ : fB_}; for (size_t i = bw.size(); i-- > 0;) stack_.push_back(bw[i]); for (auto &p : fw) stack_.push_back(p); endPending_ = true; return best_;
  }
  bool next(Leg &out) {
    if (!head_.empty()) { out = head_.back(); head_.pop_back(); return true; }
    while (!stack_.empty()) {
      Pack p = stack_.back(); stack_.pop_back(); if (p.via & ORIG) { out = {p.via & ~ORIG, 0, 1}; return true; }
      Pack a{p.a, p.via, 0}, b{p.via, p.b, 0}; if (!half(p.via, false, p.a, a.via) || !half(p.via, true, p.b, b.via)) { stack_.clear(); endPending_ = false; broken = true; return false; } stack_.push_back(b); stack_.push_back(a);
    }
    if (!tail_.empty()) { out = tail_.back(); tail_.pop_back(); return true; }
    if (endPending_) { endPending_ = false; out = endLeg_; return true; }
    return false;
  }
  bool broken = false;
  struct Place { char label[96]; Point at; uint8_t kind; float km; bool house = false; };                       // house: at the number that was typed
  // Search over cities, streets and named places by the start of their name, closest and most important first. In slices, because two
  // letters can match 300,000 places: find(), then findMore() until it returns false, then found().
  // The text can also name a town or a state after the place, or a house number before it: every way to read it is a Reading.
  void find(const char *text, Point near) {
    foundTop_.clear();
    readings_.clear();
    reading_ = 0;
    findNear_ = near;
    houseNumber = 0;
    const Words typed = placeWords(text);
    if (typed.empty()) {
      return;
    }
    const Names full = named(joined(typed)), wide = named(typed, true);
    for (auto &n : {full, wide}) {
      if (n.end > n.at) {
        readings_.push_back({n.at, n.whole, n.end, nullptr, {}, ALL_KINDS});
      }
    }
    if (isCity(full) || isCity(wide)) {
      return;                                           // "New York" is not a place called New in a town called York
    }
    halfTyped_ = readings_.empty();
    uint8_t kinds = full.whole > full.at || wide.whole > wide.at ? 1 << P_CITY : ALL_KINDS;                 // "Park Avenue" is that street. "Washington DC" is also a city
    Words w = typed;
    if (w.size() > 2 && w.back().size() == 5 && allDigits(w.back())) {
      w.pop_back();                                     // a ZIP code
    }
    const uint32_t number = takeHouseNumber(text, w);
    if (number) {
      kinds &= 1 << P_STREET;
    }
    if (!kinds) {
      return;
    }
    size_t used = 0;
    const StateBox *state = stateAtEnd(w, used);
    if (number) {
      houseNumber = number;
      text += strspn(text, " ");
      houseTyped_.assign(text, strcspn(text, " ,"));
      houseWords_.assign(w.begin(), w.end() - used);
      houseState_ = state;
    }
    if (state) {
      understand({w.begin(), w.end() - used}, state, true, kinds);
    }
    if (!state || w.back().size() > 2) {                // "Washington" can be the town as well as the state, "WA" can't
      understand(w, nullptr, number, kinds);
    }
  }
  uint32_t houseNumber = 0;                             // the text began with it. Streets are searched without it, and found() looks for the house
  // The US has thousands of Main Streets, so every match is weighed. That needs no names, only these small records, read in one go.
  bool findMore(uint32_t most, int max) {
    shown_ = max;
    if (houseNumber && houses.ready()) {
      max *= 4;                                         // the nearest Main Streets may not have this number
    }
    std::vector<PlaceRec> some(512);
    const float squeeze = squeezeAt(findNear_);
    while (reading_ < readings_.size() && most) {
      Reading &q = readings_[reading_];
      const uint32_t have = std::min<uint32_t>({q.end - q.at, uint32_t(some.size()), most});
      if (!have || !store.readRaw(H.places.off + 16ull * q.at, some.data(), have * sizeof(PlaceRec))) {
        reading_++;
        continue;
      }
      for (uint32_t k = 0; k < have; k++) {
        const PlaceRec &r = some[k];
        if (!(q.kinds >> (r.kind & 7) & 1) || (q.state && !q.state->has(r.lat, r.lon))) {
          continue;
        }
        const float km = far(q, squeeze, r);
        if (km < 0) {
          continue;
        }
        const float s = (km + 1) * weight(r) * (q.at + k < q.whole ? .4f : 1);
        if (int(foundTop_.size()) == max && s >= foundTop_.back().s) {
          continue;
        }
        const Found c{s, q.at + k};
        auto twin = std::find_if(foundTop_.begin(), foundTop_.end(), [&](const Found &f) { return f.i == c.i; });                // two readings can find the same place
        if (twin != foundTop_.end()) {
          if (twin->s <= s) {
            continue;
          }
          foundTop_.erase(twin);
        }
        foundTop_.insert(std::upper_bound(foundTop_.begin(), foundTop_.end(), c, [](const Found &a, const Found &b) { return a.s < b.s; }), c);
        if (int(foundTop_.size()) > max) {
          foundTop_.pop_back();
        }
      }
      q.at += have;
      most -= have;
    }
    return reading_ < readings_.size();
  }
  int found(Place *out) {
    char t[160];
    houses.newList();
    std::vector<Place> homes;                           // the streets that have the number come first, when they are not in another part of the country
    std::vector<std::pair<Words, Place>> rest;          // the others, with the names of their streets
    std::vector<double> off;                            // for each home: how far from the middle of its street, in meters
    Point best{};
    std::vector<std::pair<Words, Place>> first;         // the street that fits best, with or without the number
    for (auto &c : foundTop_) {
      const PlaceRec r = place(c.i);
      Place p{};
      str(H.placeText, r.text, t, sizeof t);
      str(H.placeText, r.text + strlen(t) + 1, p.label, sizeof p.label);
      p.at = {r.lat, r.lon};
      p.kind = r.kind;
      p.km = distM(findNear_, p.at) / 1000;
      if (&c == &foundTop_[0]) {
        best = p.at;
      }
      Point door;
      const Words name = placeWords(t);
      if (first.empty()) {
        first.push_back({name, p});
      }
      const bool there = distM(p.at, best) < TOWN_KM * 1000;
      if (!houseNumber || r.kind != P_STREET || !there || houses.enough() || !houses.find(streetHash(name), houseNumber, r.lat, r.lon, door.lat, door.lon)) {
        rest.push_back({name, p});
        continue;
      }
      const double from = distM(p.at, door);
      moveTo(p, door);
      // A long street is in the search many times. The same house is shown once, with the town of the closest one.
      auto twin = std::find_if(homes.begin(), homes.end(), [&](const Place &h) { return h.at.lat == door.lat && h.at.lon == door.lon; });
      if (twin == homes.end()) {
        homes.push_back(p);
        off.push_back(from);
      } else if (from < off[twin - homes.begin()]) {
        off[twin - homes.begin()] = from;
        *twin = p;
      }
    }
    Place p{}, q{};
    Point town{};
    if (houseNumber && houses.ready()) {
      if (homes.empty()) {
        if (houseInTown(p, false, town) || houseOnOtherSide(rest, best, p) || houseInTown(p, true, town)) {
          homes.push_back(p);
        }
      } else if (houseInTown(p, false, town) && distM(p.at, town) + 5000 < distM(homes[0].at, town)) {
        homes.insert(homes.begin(), p);                 // the map has another name for the street in this town, and this name in the next one
      } else {
        double least = 1e18;
        for (auto &h : homes) {
          least = std::min(least, distM(h.at, best));
        }
        // The best street has the number only in the next town: "123 Main Street" is "123 South Main Street" in Salt Lake City.
        if (least > 3000 && houseOnOtherSide(first, best, q) && distM(q.at, best) < least) {
          homes.insert(homes.begin(), q);
        }
      }
    }
    for (auto &s : rest) {
      if (int(homes.size()) >= shown_) {
        break;
      }
      Place &far = s.second;
      Point door;                                       // far away, and not looked up before now: it costs time, and most are never shown
      if (houseNumber && !houses.enough() && far.kind == P_STREET && distM(far.at, best) >= TOWN_KM * 1000 && houses.find(streetHash(s.first), houseNumber, far.at.lat, far.at.lon, door.lat, door.lon)) {
        moveTo(far, door);
      }
      homes.push_back(far);
    }
    const int n = std::min<int>(shown_, homes.size());
    std::copy(homes.begin(), homes.begin() + n, out);
    return n;
  }
  int search(const char *text, Point near, Place *out, int max) {
    find(text, near);
    while (findMore(NONE / 2, max)) {
    }
    return found(out);
  }
 private:
  struct Found { float s; uint32_t i; };
  std::vector<Found> foundTop_;
  std::string houseTyped_;                              // the house number as it was typed: "31-10"
  Words houseWords_;                                    // what was typed after it, without the state and the ZIP code
  const StateBox *houseState_ = nullptr;
  void moveTo(Place &p, Point door) {
    const std::string name = p.label;
    snprintf(p.label, sizeof p.label, "%s %s", houseTyped_.c_str(), name.c_str());
    p.at = door;
    p.km = distM(findNear_, door) / 1000;
    p.house = true;
  }
  // The number on a street with this name and other directions. The closest one counts, and `name` becomes that name.
  bool otherSide(Words &name, Point near, int32_t reach, Point &door) {
    const Words was = name;
    double least = 1e18;
    for (const Words &w : otherSides(was)) {
      Point d;
      if (houses.find(streetHash(w), houseNumber, near.lat, near.lon, d.lat, d.lon, reach) && distM(near, d) < least) {
        least = distM(near, d);
        door = d;
        name = w;
      }
    }
    return least < 1e18;
  }
  bool houseOnOtherSide(const std::vector<std::pair<Words, Place>> &streets, Point best, Place &p) {
    int tried = 0;
    for (auto &s : streets) {
      if (s.second.kind != P_STREET || distM(s.second.at, best) > TOWN_KM * 1000) {
        continue;
      }
      if (tried++ && (tried > 6 || houses.enough())) {  // the first one always gets its turn, with all its names
        return false;
      }
      Words name = s.first;
      Point door;
      if (otherSide(name, s.second.at, Houses::REACH, door)) {
        p = s.second;
        if (name.size() > s.first.size()) {             // "Main Street" is "North Main Street" there: say so
          const char *town = strchr(p.label, ',');
          snprintf(p.label, sizeof p.label, "%s", (capitals(joined(name)) + (town ? std::string(town) : "")).c_str());
        }
        moveTo(p, door);
        return true;
      }
    }
    return false;
  }
  static std::string capitals(std::string s) {
    for (size_t i = 0; i < s.size(); i++) {
      if (!i || s[i - 1] == ' ') {
        s[i] = char(toupper((unsigned char)s[i]));
      }
    }
    return s;
  }
  // Some streets have another name on the map than in their addresses, or none. Then the house is looked up by the words themselves:
  // the last ones are the town. Without a town it has to be near here.
  bool houseInTown(Place &p, bool anySide, Point &middle) {
    static constexpr int32_t REACH = int32_t(TOWN_KM / 111.2f * 1e6f);
    const size_t n = houseWords_.size();
    for (size_t k = std::min<size_t>(3, n ? n - 1 : 0) + 1; k-- > 0;) {
      Words street(houseWords_.begin(), houseWords_.end() - k);
      const Words town(houseWords_.end() - k, houseWords_.end());
      std::vector<Town> towns;
      if (k) {
        towns = townsNamed(town, houseState_);
      } else if (n && !houseState_) {
        towns.push_back({findNear_, squeezeAt(findNear_), 0});
      }
      if (anySide && towns.size() > 2) {
        towns.resize(2);
      }
      for (const Town &t : towns) {
        if (houses.enough()) {
          return false;
        }
        Point door;
        if (anySide ? otherSide(street, t.at, REACH, door) : houses.find(streetHash(street), houseNumber, t.at.lat, t.at.lon, door.lat, door.lon, REACH)) {
          snprintf(p.label, sizeof p.label, "%s", (capitals(joined(writtenOut(street))) + (k ? ", " + capitals(joined(town)) : "")).c_str());
          p.kind = P_STREET;
          middle = t.at;
          moveTo(p, door);
          return true;
        }
      }
    }
    return false;
  }
  int shown_ = 0;                                       // how many the caller of findMore has room for
  static constexpr uint8_t ALL_KINDS = 255;
  static constexpr float TOWN_KM = 40;                  // how far from the middle of a town a place still counts as in it
  struct Names { uint32_t at, whole, end; };            // places whose name starts with some text. Up to `whole` it is the entire name
  struct Town { Point at; float squeeze, far; };         // far: how unlikely it is meant, in km
  struct Reading { uint32_t at, whole, end; const StateBox *state; std::vector<Town> towns; uint8_t kinds; };
  std::vector<Reading> readings_;
  size_t reading_ = 0;                                  // the one that findMore is in
  bool halfTyped_ = false;                              // nothing starts with the whole text, so the start of a name is enough in the other readings
  static float squeezeAt(Point p) { return cosf(p.lat * 1e-6f * float(M_PI / 180)); }
  static float kmFrom(Point p, float squeeze, const PlaceRec &r) {
    const float dy = float(r.lat - p.lat), dx = float(r.lon - p.lon) * squeeze;
    return sqrtf(dy * dy + dx * dx) * 1.112e-4f;
  }
  // The distance that counts for the order: from here, or by way of the town that was typed. Less than 0: not in any of those towns.
  float far(const Reading &q, float squeeze, const PlaceRec &r) const {
    if (q.towns.empty()) {
      return kmFrom(findNear_, squeeze, r) * (q.state ? .1f : 1);                          // whoever types a state means something far away: "Hartford CT" is not the nearest Hartford Court
    }
    float best = -1;
    for (const Town &t : q.towns) {
      const float km = kmFrom(t.at, t.squeeze, r);
      if (km <= TOWN_KM && (best < 0 || t.far + km < best)) {
        best = t.far + km;
      }
    }
    return best;
  }
  static float weight(const PlaceRec &r) {
    static const float WEIGHT[] = {.05f, .12f, .3f, .6f, 1, 1};
    return WEIGHT[std::min<int>(r.rank, 5)];
  }
  Names named(const std::string &key) {
    const uint32_t all = H.places.count;
    char t[160];
    auto compare = [&](uint32_t i) {                    // like strcmp: this place's name against the text, as far as the text goes
      str(H.placeText, place(i).text, t, sizeof t);
      return strncmp(t, key.c_str(), key.size());
    };
    auto first = [](uint32_t lo, uint32_t hi, auto &&past) {                             // the first place from lo on for which past() holds
      while (lo < hi) {
        const uint32_t m = lo + (hi - lo) / 2;
        if (past(m)) {
          hi = m;
        } else {
          lo = m + 1;
        }
      }
      return lo;
    };
    const uint32_t at = first(0, all, [&](uint32_t i) { return compare(i) >= 0; });
    if (key.empty() || at >= all || compare(at)) {
      return {0, 0, 0};
    }
    uint32_t in = at, step = 1;                         // the end is usually near, so look for it from here in growing steps
    while (in + step < all && !compare(in + step)) {
      in += step;
      step *= 2;
    }
    const uint32_t end = first(in + 1, std::min(all, in + step), [&](uint32_t i) { return compare(i) > 0; });
    const uint32_t whole = first(at, end, [&](uint32_t i) { return compare(i) || t[key.size()]; });
    return {at, whole, end};
  }
  // With the short forms written out, or nothing when there are none and `differs` asks for something else than what was typed.
  Names named(const Words &w, bool differs) {
    const Words out = writtenOut(w);
    return differs && out == w ? Names{0, 0, 0} : named(joined(out));
  }
  bool isCity(const Names &n) { return n.whole > n.at && place(n.at).kind == P_CITY; }       // of equal names, the cities come first
  // The places that these words can mean, with the short forms written out and as typed. The entire name; its start too when `longer`
  // ("Pennsylvania Avenue" is also Pennsylvania Avenue Northwest), or when `half` and no name is just these words.
  std::vector<Names> meant(const Words &w, bool half, bool longer) {
    std::vector<Names> all;
    for (Names n : {named(w, false), writtenOut(w) == w ? Names{0, 0, 0} : named(joined(w))}) {
      if (!longer && (!half || n.whole > n.at)) {
        n.end = n.whole;
      }
      if (n.end > n.at) {
        all.push_back(n);
      }
    }
    return all;
  }
  // The most likely towns with this name. Many: there are over a hundred Washingtons, and the big one is far from most people.
  std::vector<Town> townsNamed(const Words &w, const StateBox *state) {
    std::vector<Town> towns, others;                    // others: "Long Island City" is on the map only as a station
    const float squeeze = squeezeAt(findNear_);
    for (Names n : meant(w, halfTyped_, false)) {
      if (n.whole == n.at && n.end - n.at > 2048) {
        continue;                                       // two or three letters of a town: too many to look through while somebody types
      }
      std::vector<PlaceRec> r(std::min<uint32_t>(2048, n.end - n.at));
      if (!store.readRaw(H.places.off + 16ull * n.at, r.data(), r.size() * sizeof(PlaceRec))) {
        continue;
      }
      for (auto &p : r) {
        if ((p.kind == P_CITY || (w.size() > 1 && p.kind != P_STREET)) && (!state || state->has(p.lat, p.lon))) {
          const Point at{p.lat, p.lon};
          (p.kind == P_CITY ? towns : others).push_back({at, squeezeAt(at), (kmFrom(findNear_, squeeze, p) + 1) * weight(p)});
        }
      }
    }
    if (towns.empty()) {
      towns = std::move(others);
    }
    std::sort(towns.begin(), towns.end(), [](const Town &a, const Town &b) { return a.far < b.far; });
    if (towns.size() > 16) {
      towns.resize(16);
    }
    return towns;
  }
  // A place with this name, when `alone`; or a place and then its town, the longest name of a town first.
  void understand(const Words &w, const StateBox *state, bool alone, uint8_t kinds) {
    bool half = halfTyped_;
    if (alone && !w.empty()) {
      for (auto &n : meant(w, half, w.size() > 1)) {
        readings_.push_back({n.at, n.whole, n.end, state, {}, kinds});
        half &= n.whole == n.at;                        // "Mount Vernon" is not something with Mount near a town called Vernon
      }
    }
    for (size_t k = std::min<size_t>(3, w.empty() ? 0 : w.size() - 1); k; k--) {
      const Words town(w.end() - k, w.end());
      const std::vector<Names> what = meant({w.begin(), w.end() - k}, half, w.size() - k > 1);
      if (what.empty() || joined(town).size() < 2) {
        continue;
      }
      const std::vector<Town> towns = townsNamed(town, state);
      if (towns.empty()) {
        continue;
      }
      for (auto &n : what) {
        readings_.push_back({n.at, n.whole, n.end, nullptr, towns, kinds});
      }
      return;
    }
  }
  Point findNear_{};
  PlaceRec place(uint32_t i) { return store.get<PlaceRec>(H.places.off + 16ull * i); }
  struct Lab { uint32_t node, dist, parent, via; uint8_t root, done; }; struct Pack { uint32_t a, b, via; };
  struct Side { std::vector<Lab> labs; std::vector<uint32_t> hash; std::vector<std::pair<uint32_t, uint32_t>> heap;
    void clear() { labs.clear(); hash.assign(1024, NONE); heap.clear(); }
    uint32_t find(uint32_t n) { uint32_t m = hash.size() - 1, h = (n * 2654435761u) & m; while (hash[h] != NONE) { if (labs[hash[h]].node == n) return hash[h]; h = (h + 1) & m; } return NONE; }
    Lab &at(uint32_t n) { return labs[find(n)]; }
    void add(const Lab &l) { if (labs.size() * 2 >= hash.size()) { hash.assign(hash.size() * 2, NONE); for (uint32_t i = 0; i < labs.size(); i++) ins(labs[i].node, i); } labs.push_back(l); ins(l.node, labs.size() - 1); }
    void ins(uint32_t n, uint32_t i) { uint32_t m = hash.size() - 1, h = (n * 2654435761u) & m; while (hash[h] != NONE) h = (h + 1) & m; hash[h] = i; }
    uint32_t top() { return heap.empty() ? NONE : heap.front().first; } };
  static int fdiv(int32_t a, int32_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
  void str(const Section &s, uint64_t off, char *out, size_t n) { size_t i = 0; while (i + 1 < n && off + i < s.count) { char c = store.get<char>(s.off + off + i); if (!c) break; out[i++] = c; } out[i] = 0; }
  void push(Side &S, uint32_t n, uint32_t d, uint32_t par, uint8_t root, uint32_t via = 0) { uint32_t i = S.find(n); if (i == NONE) S.add({n, d, par, via, root, 0}); else { Lab &l = S.labs[i]; if (d >= l.dist) return; l.dist = d; l.parent = par; l.via = via; l.root = root; } S.heap.push_back({d, n}); std::push_heap(S.heap.begin(), S.heap.end(), std::greater<>()); }
  void step(Side &S, Side &O, bool fwd) {
    std::pop_heap(S.heap.begin(), S.heap.end(), std::greater<>()); auto [d, v] = S.heap.back(); S.heap.pop_back(); { Lab &l = S.at(v); if (l.done || d > l.dist) return; l.done = 1; } settled++;
    uint32_t o = O.find(v); if (o != NONE) { uint32_t t = d + O.labs[o].dist; if (t < best_) best_ = t, meet_ = v; }
    NodeRec n = store.get<NodeRec>(H.index.off + 8ull * v); uint32_t tot = n.up + n.down; buf_.resize(tot); store.read(H.arcs.off + 12ull * n.first, buf_.data(), tot * 12); Arc *up = buf_.data(), *dn = up + n.up; uint32_t nu = n.up, nd = n.down; if (!fwd) std::swap(up, dn), std::swap(nu, nd);
    for (uint32_t i = 0; i < nd; i++) { uint32_t k = S.find(dn[i].node); if (k != NONE && S.labs[k].dist + dn[i].ms < d) return; }          // stall-on-demand
    for (uint32_t i = 0; i < nu; i++) push(S, up[i].node, d + up[i].ms, v, 0, up[i].via);
  }
  bool half(uint32_t mid, bool fwd, uint32_t other, uint32_t &via) { NodeRec n = store.get<NodeRec>(H.index.off + 8ull * mid); uint32_t c = fwd ? n.up : n.down, s = n.first + (fwd ? 0 : n.up); buf_.resize(c); store.read(H.arcs.off + 12ull * s, buf_.data(), c * 12); for (uint32_t i = 0; i < c; i++) if (buf_[i].node == other) { via = buf_[i].via; return true; } return false; }
  Side F_, B_; std::vector<Arc> buf_; std::vector<Pack> stack_; std::vector<Leg> head_, tail_; Leg endLeg_{}; bool endPending_ = false; uint32_t best_ = NONE, meet_ = NONE, startRoad_[2], endRoad_[2], directRoad_ = NONE; float fA_ = 0, fB_ = 0, dA_ = 0, dB_ = 0;
};
}  // namespace nomad
