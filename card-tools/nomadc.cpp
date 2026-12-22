// nomadc - turns OpenStreetMap extracts into NOMAD's ROADS file.
//   nomadc out.nmr region-name a.osm.pbf [b.osm.pbf ...]
//   nomadc --synthetic N out.nmr            (hierarchical test network, about N nodes)
// Temporary files go beside out.nmr and vanish when the program ends: about 40 GB for the lower 48.
// All shortest-path preprocessing (a contraction hierarchy) happens here, on a PC or on ATLAS.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <map>
#include <numeric>
#include <queue>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include "../firmware/core/roads_format.h"
#include "big.h"
#include "pbf.h"
#include <malloc.h>
using namespace nomad; using std::string; using std::string_view; using std::vector;

static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static double T0 = now();
#define LOG(...) (fprintf(stderr, "[%7.1fs] ", now() - T0), fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))

struct LL { int32_t lat, lon; };
static double meters(LL a, LL b) {
  double my = (b.lat - a.lat) * 0.1113195, mx = (b.lon - a.lon) * 0.1113195 * cos((a.lat + b.lat) * 0.5e-6 * M_PI / 180);
  return std::sqrt(mx * mx + my * my);
}
struct Seg { uint32_t a, b; uint32_t geom; uint16_t npts; uint32_t name; uint32_t dm; uint8_t cls, flags; float kmhF, kmhB; };
struct PlaceIn { string key, label; int32_t lat, lon; uint8_t kind, rank; };

static Big<LL> nodeLL(MEMORY); static Big<Seg> segs(DISK); static Big<int64_t> segWay(DISK); static size_t firstCopy = 0; static Big<uint8_t> geom(DISK); static vector<char> names{0}; static vector<PlaceIn> places;
static std::unordered_map<string, uint32_t> nameIdx{{"", 0}};
static uint32_t internName(const string &s) {
  auto it = nameIdx.find(s); if (it != nameIdx.end()) return it->second;
  uint32_t o = names.size(); names.insert(names.end(), s.c_str(), s.c_str() + s.size() + 1); nameIdx.emplace(s, o); return o;
}
static uint32_t addGeom(const vector<LL> &in, uint16_t &n) {          // points are split so every delta fits int16
  vector<LL> v{in[0]};
  for (size_t i = 1; i < in.size(); i++) {
    LL p = v.back(), q = in[i]; int m = std::max(std::abs(q.lat - p.lat), std::abs(q.lon - p.lon)) / 32000 + 1;
    for (int k = 1; k <= m; k++) v.push_back({int32_t(p.lat + int64_t(q.lat - p.lat) * k / m), int32_t(p.lon + int64_t(q.lon - p.lon) * k / m)});
  }
  if (v.size() > 65000) throw std::runtime_error("segment too long");
  uint32_t o = geom.size() / 4; n = v.size(); size_t at = geom.size(); geom.resize(at + 8 + 4 * (v.size() - 1));
  memcpy(&geom[at], &v[0], 8); int16_t *d = (int16_t *)&geom[at + 8];
  for (size_t i = 1; i < v.size(); i++) { *d++ = v[i].lat - v[i - 1].lat; *d++ = v[i].lon - v[i - 1].lon; }
  return o;
}
static string normKey(string_view s) {                                 // lower case, ASCII letters/digits/spaces
  string o; bool sp = false;
  for (unsigned char c : s) {
    if (isalnum(c) || c >= 0x80) { if (sp && !o.empty()) o += ' '; sp = false; o += (char)tolower(c); } else if (c != '\'' && c != '.') sp = true;
    if (o.size() > 60) break;
  }
  return o;
}

// ---------------------------------------------------------------- OSM import
static float mph(string_view v) {
  float n = 0; size_t i = 0; while (i < v.size() && isdigit((unsigned char)v[i])) n = n * 10 + (v[i++] - '0');
  if (n < 1) return 0; return v.find("mph") != string_view::npos ? n * 1.609f : n;
}
struct Cls { uint8_t cls; float kmh; bool link; };
static bool classify(const pbf::Tags &t, Cls &c) {
  static const std::unordered_map<string_view, Cls> M = {
      {"motorway", {MOTORWAY, 105, 0}}, {"motorway_link", {MOTORWAY, 60, 1}}, {"trunk", {TRUNK, 85, 0}}, {"trunk_link", {TRUNK, 50, 1}},
      {"primary", {PRIMARY, 62, 0}}, {"primary_link", {PRIMARY, 40, 1}}, {"secondary", {SECONDARY, 54, 0}}, {"secondary_link", {SECONDARY, 35, 1}},
      {"tertiary", {TERTIARY, 45, 0}}, {"tertiary_link", {TERTIARY, 30, 1}}, {"unclassified", {TERTIARY, 40, 0}}, {"residential", {RESIDENTIAL, 32, 0}},
      {"living_street", {RESIDENTIAL, 12, 0}}, {"road", {RESIDENTIAL, 30, 0}}, {"service", {SERVICE, 15, 0}}};
  auto it = M.find(t["highway"]); if (it == M.end()) return false; c = it->second;
  if (t["area"] == "yes") return false;
  string_view a; for (auto k : {"motorcar", "motor_vehicle", "vehicle", "access"}) if (t.has(k)) { a = t[k]; break; }
  if (a == "no" || a == "private" || a == "agricultural" || a == "forestry" || a == "emergency" || a == "delivery" || a == "customers") return false;
  if (c.cls == SERVICE && (t["service"] == "parking_aisle" || t["service"] == "drive-through" || t["service"] == "emergency_access")) c.kmh = 8;
  float ms = mph(t["maxspeed"]); if (ms > 0) c.kmh = c.link ? std::min(c.kmh, ms * .9f) : ms * (c.cls <= TRUNK ? .97f : c.cls <= SECONDARY ? .78f : .70f);
  auto s = t["surface"]; if (s == "unpaved" || s == "gravel" || s == "dirt" || s == "ground" || s == "sand") { c.cls = UNPAVED; c.kmh = std::min(c.kmh, 35.f); }
  c.kmh = std::clamp(c.kmh, 5.f, 125.f); return true;
}
static string wayName(const pbf::Tags &t, bool link) {
  string s;
  if (link) {
    string to(t["destination:ref"]), d(t["destination"]); if (!to.empty() && !d.empty()) to += " "; to += d; if (to.empty()) to = string(t["destination:street"]);
    for (auto &ch : to) if (ch == ';') ch = '/';
    if (t.has("junction:ref")) s = "Exit " + string(t["junction:ref"]); if (!to.empty()) s += (s.empty() ? "" : ": ") + to; if (!s.empty()) return s;
  }
  string n(t["name"]), r(t["ref"]); for (auto &ch : r) if (ch == ';') ch = '/';
  if (n.empty()) return r; if (r.empty() || n == r) return n; return n + " (" + r + ")";
}
static void importOsm(const vector<string> &files) {
  BitSet ids, twice; struct Restr { int64_t from, to, via; bool only; }; vector<Restr> restr; std::unordered_set<int64_t> seenRel;
  for (auto &f : files) {
    pbf::Handler h;
    h.way = [&](int64_t, const pbf::Tags &t, const vector<int64_t> &r) { Cls c; if (r.size() < 2 || !classify(t, c)) return; for (int64_t id : r) if (!ids.insert(id)) twice.insert(id); twice.insert(r.front()); twice.insert(r.back()); };
    h.relation = [&](int64_t id, const pbf::Tags &t, const vector<pbf::Member> &m) {
      if (t["type"] != "restriction" || !seenRel.insert(id).second) return; auto k = t["restriction"]; if (k.empty()) k = t["restriction:motorcar"];
      if (t["except"].find("motorcar") != string_view::npos) return; bool only = k.substr(0, 5) == "only_"; if (!only && k.substr(0, 3) != "no_") return;
      vector<int64_t> fr, to; int64_t via = 0; for (auto &x : m) { if (x.role == "from" && x.type == 'w') fr.push_back(x.ref); if (x.role == "to" && x.type == 'w') to.push_back(x.ref); if (x.role == "via" && x.type == 'n') via = x.ref; }
      if (via) for (auto a : fr) for (auto b : to) restr.push_back({a, b, via, only});
    };
    pbf::read(f, h);
  }
  const size_t points = ids.count();
  LOG("%zu road points, %zu turn restrictions", points, restr.size());
  Big<LL> ll(DISK);
  ll.resize(points);
  for (LL &p : ll) p = {INT32_MAX, 0};
  auto find = [&](int64_t id) { return ids.position(id); };
  struct Town { LL p; string name; int rank; }; vector<Town> towns; std::unordered_set<int64_t> seenPoi;
  auto addPoi = [&](const pbf::Tags &t, LL p) {
    auto n = t["name"]; if (n.empty()) return; uint8_t kind, rank = 5;
    if (t.has("place")) { auto pl = t["place"]; kind = P_CITY; rank = pl == "city" ? 0 : pl == "town" ? 1 : pl == "village" || pl == "suburb" ? 2 : pl == "hamlet" || pl == "neighbourhood" ? 3 : 9; if (rank > 3) return; towns.push_back({p, string(n), rank}); }
    else if (t["natural"] == "peak" || t["natural"] == "spring" || t["tourism"] == "camp_site" || t["tourism"] == "viewpoint" || t["highway"] == "trailhead" || t["leisure"] == "park" || t["leisure"] == "nature_reserve") kind = P_NATURE;
    else if (t.has("amenity") || t.has("shop") || t.has("tourism") || t.has("aeroway") || t.has("railway") || t.has("leisure") || t.has("office") || t.has("historic")) kind = P_POI;
    else return;
    places.push_back({normKey(n), string(n), p.lat, p.lon, kind, rank});
  };
  for (auto &f : files) { pbf::Handler h; h.node = [&](int64_t id, double la, double lo, const pbf::Tags &t) { LL p{(int32_t)lround(la * 1e6), (int32_t)lround(lo * 1e6)}; int64_t i = find(id); if (i >= 0) ll[i] = p; if (!t.kv.empty() && t.has("name") && seenPoi.insert(id).second) addPoi(t, p); }; pbf::read(f, h); }
  std::unordered_set<int64_t>().swap(seenPoi);
  LOG("places read");
  Big<uint32_t> nid(DISK);
  nid.resize(points);
  for (uint32_t &n : nid) n = NONE;
  BitSet seenWay;
  std::unordered_map<string, vector<LL>> streets;
  auto nodeOf = [&](int64_t i) { if (nid[i] == NONE) { nid[i] = nodeLL.size(); nodeLL.push_back(ll[i]); } return nid[i]; };
  for (auto &f : files) {
    pbf::Handler h;
    h.way = [&](int64_t wid, const pbf::Tags &t, const vector<int64_t> &r) {
      Cls c; if (r.size() < 2 || !classify(t, c) || !seenWay.insert(wid)) return;
      auto ow = t["oneway"]; bool round = t["junction"] == "roundabout" || t["junction"] == "circular"; int dir = 0;
      if (ow == "yes" || ow == "1" || ow == "true") dir = 1; else if (ow == "-1" || ow == "reverse") dir = -1; else if ((round || (c.cls == MOTORWAY)) && ow != "no") dir = 1;
      uint8_t fl = (round ? F_ROUND : 0) | (c.link ? F_LINK : 0) | (t["toll"] == "yes" ? F_TOLL : 0) | (dir ? F_ONEWAY : 0); string wn = wayName(t, c.link); uint32_t nm = internName(wn);
      vector<LL> pts; uint32_t a = NONE; double len = 0;
      auto flush = [&](uint32_t b) { if (a != NONE && pts.size() > 1 && len > .05) { Seg s{}; s.a = a; s.b = b; s.geom = addGeom(pts, s.npts); s.name = nm; s.dm = std::min<double>(len * 10, 0xFFFFFF); s.cls = c.cls; s.flags = fl; s.kmhF = dir >= 0 ? c.kmh : 0; s.kmhB = dir <= 0 ? c.kmh : 0; segs.push_back(s); segWay.push_back(wid); } };
      for (size_t i = 0; i < r.size(); i++) {
        int64_t k = find(r[i]); if (k < 0 || ll[k].lat == INT32_MAX) { a = NONE; pts.clear(); len = 0; continue; }       // cut at the extract's edge
        LL p = ll[k]; if (!pts.empty()) len += meters(pts.back(), p); pts.push_back(p);
        if (a == NONE) { a = nodeOf(k); pts = {p}; len = 0; continue; }
        if (twice.test(r[i]) || i + 1 == r.size() || len > 1500000) { uint32_t b = nodeOf(k); flush(b); a = b; pts = {p}; len = 0; }
      }
      if (!t["name"].empty() && !c.link) { int64_t k = find(r[r.size() / 2]); if (k >= 0 && ll[k].lat != INT32_MAX) { auto &v = streets[string(t["name"])]; bool near = false; for (auto &q : v) near |= meters(q, ll[k]) < 4000; if (!near) v.push_back(ll[k]); } }
    };
    pbf::read(f, h);
  }
  // Turn restrictions: give the restricted approach its own copy of the junction, without the banned exits.
  std::unordered_map<uint64_t, vector<uint32_t>> at;                                          // (way, node) -> segments
  auto key = [](int64_t w, uint32_t n) { return uint64_t(w) * 0x9E3779B97F4A7C15ull ^ n; };
  std::unordered_set<uint64_t> vias; for (auto &x : restr) { int64_t k = find(x.via); if (k >= 0 && nid[k] != NONE) vias.insert(nid[k]); }
  std::unordered_map<uint32_t, vector<uint32_t>> inc; for (uint32_t i = 0; i < segs.size(); i++) for (uint32_t n : {segs[i].a, segs[i].b}) if (vias.count(n)) { at[key(segWay[i], n)].push_back(i); inc[n].push_back(i); }
  std::map<std::pair<uint32_t, uint32_t>, std::pair<std::unordered_set<uint32_t>, std::unordered_set<uint32_t>>> rules;   // (from seg, via) -> banned, only
  for (auto &x : restr) { int64_t k = find(x.via); if (k < 0 || nid[k] == NONE) continue; uint32_t v = nid[k]; auto &F = at[key(x.from, v)], &O = at[key(x.to, v)]; if (F.size() != 1 || O.empty() || (O.size() > 1 && x.from != x.to)) continue; for (uint32_t o : O) { if (x.from != x.to && o == F[0]) continue; auto &u = rules[{F[0], v}]; (x.only ? u.second : u.first).insert(o); } }
  size_t applied = 0, base = firstCopy = segs.size();
  // Every rule gets its junction copy first, so chained restrictions see each other.
  std::map<std::pair<uint32_t, uint32_t>, uint32_t> copyOf;
  for (auto &[k, u] : rules) { auto [fs, v] = k; const Seg &f = segs[fs]; if (f.a == f.b || (f.b == v ? f.kmhF : f.kmhB) <= 0) continue; copyOf[k] = nodeLL.size(); LL vp = nodeLL[v]; nodeLL.push_back(vp); applied++; }
  auto headOf = [&](uint32_t s, uint32_t n) { auto it = copyOf.find({s, n}); return it == copyOf.end() ? n : it->second; };
  std::unordered_map<uint32_t, Seg> orig; for (auto &[v, list] : inc) for (uint32_t i : list) orig.emplace(i, segs[i]);
  auto oneWayCopy = [&](uint32_t s, bool fwd, uint32_t tail) { Seg g = orig.at(s); if (fwd) { g.a = tail; g.b = headOf(s, g.b); g.kmhB = 0; } else { g.b = tail; g.a = headOf(s, g.a); g.kmhF = 0; } if ((fwd ? g.kmhF : g.kmhB) > 0) segs.push_back(g); };
  for (auto &[k, v2] : copyOf) {
    auto [fs, v] = k; const Seg &f = orig.at(fs); bool fwd = f.b == v; oneWayCopy(fs, fwd, fwd ? f.a : f.b); (fwd ? segs[fs].kmhF : segs[fs].kmhB) = 0;     // the approach now ends at the copy
    auto &u = rules[k]; for (uint32_t o : inc[v]) { if (u.first.count(o) || (!u.second.empty() && !u.second.count(o))) continue; const Seg &g = orig.at(o); if (g.a == g.b) continue; oneWayCopy(o, g.a == v, v2); }
  }
  LOG("%zu junctions, %zu segments, %zu restricted approaches applied (+%zu segments)", nodeLL.size(), base, applied, segs.size() - base);
  std::unordered_map<int64_t, vector<int>> tg; auto cell = [](LL p) { return int64_t(std::floor(p.lat / 2e5)) * 100000 + int64_t(std::floor(p.lon / 2e5)); };
  for (int i = 0; i < (int)towns.size(); i++) if (towns[i].rank <= 2) tg[cell(towns[i].p)].push_back(i);
  auto townOf = [&](LL p) { double best = 25000; const string *n = nullptr; for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { auto it = tg.find(cell({p.lat + dy * 200000, p.lon + dx * 200000})); if (it != tg.end()) for (int i : it->second) { double d = meters(p, towns[i].p) * (towns[i].rank == 0 ? .5 : towns[i].rank == 1 ? .7 : 1); if (d < best) best = d, n = &towns[i].name; } } return n ? *n : string(); };
  for (auto &p : places) { if (p.kind != P_CITY) { string t = townOf({p.lat, p.lon}); if (!t.empty()) p.label += ", " + t; } }
  segWay.release();
  for (auto &[n, v] : streets) for (LL p : v) { string t = townOf(p); places.push_back({normKey(n), t.empty() ? n : n + ", " + t, p.lat, p.lon, P_STREET, 4}); }
  std::unordered_map<string, uint32_t>().swap(nameIdx);
}
static void synthetic(uint32_t target) {                                // 100 m streets, arterials every 1 km, highways every 20 km
  uint32_t n = std::max(50.0, std::sqrt((double)target)); std::mt19937 rng(7); LL o{38000000, -80000000}; nodeLL.resize(size_t(n) * n);
  for (uint32_t y = 0; y < n; y++) for (uint32_t x = 0; x < n; x++) nodeLL[size_t(y) * n + x] = {int32_t(o.lat + y * 900 + rng() % 300), int32_t(o.lon + x * 1140 + rng() % 380)};
  auto add = [&](uint32_t a, uint32_t b, uint32_t line) { bool hw = line % 200 == 0, art = line % 10 == 0; if (!hw && !art && rng() % 100 < 14) return; Seg s{}; s.a = a; s.b = b; s.geom = addGeom({nodeLL[a], nodeLL[b]}, s.npts); s.name = internName((hw ? "Highway " : art ? "Route " : "Street ") + std::to_string(line)); s.dm = meters(nodeLL[a], nodeLL[b]) * 10; s.cls = hw ? MOTORWAY : art ? PRIMARY : RESIDENTIAL; s.kmhF = s.kmhB = hw ? 105 : art ? 60 : 30; segs.push_back(s); };
  for (uint32_t y = 0; y < n; y++) for (uint32_t x = 0; x < n; x++) { uint32_t i = y * n + x; if (x + 1 < n) add(i, i + 1, y); if (y + 1 < n) add(i, i + n, x); }
}

// ---------------------------------------------------------------- contraction hierarchy
struct E { uint32_t to, w, via; };
static LinkPool<E> out, in; static vector<uint32_t> level, dist, stampv; static uint32_t stampNow = 0; static vector<uint8_t> dead;
typedef std::pair<uint32_t, uint32_t> QE;
static void relaxEdge(LinkPool<E> &l, uint32_t from, uint32_t to, uint32_t w, uint32_t via) { for (auto &e : l[from]) if (e.to == to) { if (w < e.w) e.w = w, e.via = via; return; } l.add(from, {to, w, via}); }
static int contract(uint32_t v, bool commit, int limit) {
  int added = 0; static vector<QE> heap; auto cmp = std::greater<QE>();
  uint32_t maxOut = 0; int live = 0; for (auto &e : out[v]) if (!dead[e.to]) { maxOut = std::max(maxOut, e.w); live++; } if (!live) return 0;
  for (size_t ii = 0; ii < in.size(v); ii++) {
    E i = in.at(v, ii); if (dead[i.to]) continue; uint32_t u = i.to; if (!++stampNow) { std::fill(stampv.begin(), stampv.end(), 0); stampNow = 1; } heap.clear(); heap.push_back({0, u}); dist[u] = 0; stampv[u] = stampNow; uint32_t bound = i.w + maxOut; int settled = 0;
    while (!heap.empty() && settled < limit) { auto [d, x] = heap.front(); std::pop_heap(heap.begin(), heap.end(), cmp); heap.pop_back(); if (d > dist[x]) continue; if (d > bound) break; settled++; for (auto &e : out[x]) { if (dead[e.to] || e.to == v) continue; uint32_t nd = d + e.w; if (nd > bound) continue; if (stampv[e.to] != stampNow || nd < dist[e.to]) { stampv[e.to] = stampNow; dist[e.to] = nd; heap.push_back({nd, e.to}); std::push_heap(heap.begin(), heap.end(), cmp); } } }
    for (size_t oi = 0; oi < out.size(v); oi++) { E o = out.at(v, oi); if (dead[o.to] || o.to == u) continue; uint32_t w = i.w + o.w; if (stampv[o.to] == stampNow && dist[o.to] <= w) continue; added++; if (commit) { relaxEdge(out, u, o.to, w, v); relaxEdge(in, o.to, u, w, v); } }
  }
  return added;
}
struct SecW { FILE *f; uint64_t pos; Section put(const void *d, size_t sz, uint64_t n) { static const char z[PAGE] = {}; if (pos % PAGE) { size_t p = PAGE - pos % PAGE; fwrite(z, 1, p, f); pos += p; } Section s{pos, n}; if (sz && n) { if (fwrite(d, sz, n, f) != n) throw std::runtime_error("write failed"); } pos += sz * n; return s; } };

static void writePlaces(Big<PlaceRec> &pr, Big<char> &pt) {
  std::sort(places.begin(), places.end(), [](const PlaceIn &a, const PlaceIn &b) { return a.key != b.key ? a.key < b.key : a.rank < b.rank; });
  for (auto &p : places) {
    if (p.key.empty()) continue;
    pr.push_back({(uint32_t)pt.size(), p.lat, p.lon, p.kind, p.rank, 0});
    pt.append(p.key.c_str(), p.key.size() + 1);
    pt.append(p.label.c_str(), p.label.size() + 1);
  }
  if (pt.size() > 0xFFFFFFFFu) throw std::runtime_error("too much place text");
  vector<PlaceIn>().swap(places);
  malloc_trim(0);  // hand the memory back before the hard part
}

static int run(const string &outPath, const string &region) {
  uint32_t N = nodeLL.size(); if (segs.empty()) { LOG("no roads found"); return 1; } if (geom.size() / 4 > 0xFFFFFFF0ull) { LOG("geometry too large"); return 1; }
  // Road order follows a Z-curve, so neighbours share SD pages.
  auto morton = [](LL p) { uint64_t x = (uint32_t(p.lon) + 0x80000000u) >> 8, y = (uint32_t(p.lat) + 0x80000000u) >> 8, r = 0; for (int i = 0; i < 24; i++) r |= ((x >> i) & 1) << (2 * i) | ((y >> i) & 1) << (2 * i + 1); return r; };
  Big<PlaceRec> pr(DISK);
  Big<char> pt(DISK);
  writePlaces(pr, pt);
  vector<std::pair<uint64_t, uint32_t>> bySpot(segs.size());
  for (uint32_t i = 0; i < segs.size(); i++) bySpot[i] = {morton(nodeLL[segs[i].a]), i};
  std::sort(bySpot.begin(), bySpot.end());
  // Copies made for turn restrictions share the shape of the road they came from; every other shape is used once.
  std::unordered_map<uint32_t, uint32_t> shared;
  for (size_t i = firstCopy; i < segs.size(); i++) shared.emplace(segs[i].geom, NONE);
  Big<uint8_t> shapes(DISK);
  auto moveShape = [&](const Seg &s) {
    auto it = shared.find(s.geom);
    if (it != shared.end() && it->second != NONE) return it->second;
    uint32_t to = shapes.size() / 4;
    shapes.append(&geom[size_t(s.geom) * 4], 8 + 4 * (s.npts - 1));
    if (it != shared.end()) it->second = to;
    return to;
  };
  Big<Road> R(DISK); auto ms = [](const Seg &s, float k) { return (uint32_t)std::max<double>(1, s.dm * 360.0 / k); };
  for (auto &[spot, i] : bySpot) {
    Seg s = segs[i];
    s.geom = moveShape(s);
    for (int d = 0; d < 2; d++) { float k = d ? s.kmhB : s.kmhF; if (k <= 0) continue; Road r{}; r.tail = d ? s.b : s.a; r.head = d ? s.a : s.b; r.geom = s.geom; r.name = s.name; r.ms = ms(s, k); r.len_dm = s.dm; r.cls = s.cls; r.npts = s.npts; r.flags = s.flags | (d ? F_REV : 0); R.push_back(r); }
  }
  if (R.size() >= ORIG) { LOG("too many roads"); return 1; }
  decltype(bySpot)().swap(bySpot);
  segs.release();
  geom.release();
  LOG("%zu roads in card order", R.size());
  // Largest strongly connected part (iterative Tarjan); everything else is never used as a start or end.
  { vector<uint32_t> first(N + 1, 0), adj(R.size()); for (auto &r : R) first[r.tail + 1]++; std::partial_sum(first.begin(), first.end(), first.begin()); auto fill = first; for (auto &r : R) adj[fill[r.tail]++] = r.head;
    vector<uint32_t> idx(N, NONE), low(N), comp(N, NONE), st, cs, it(first.begin(), first.end() - 1); uint32_t c = 0, nc = 0; vector<uint32_t> size; vector<uint8_t> on(N, 0);
    for (uint32_t s = 0; s < N; s++) if (idx[s] == NONE) { cs.push_back(s); idx[s] = low[s] = c++; st.push_back(s); on[s] = 1; while (!cs.empty()) { uint32_t v = cs.back(); if (it[v] < first[v + 1]) { uint32_t w = adj[it[v]++]; if (idx[w] == NONE) { idx[w] = low[w] = c++; st.push_back(w); on[w] = 1; cs.push_back(w); } else if (on[w]) low[v] = std::min(low[v], idx[w]); } else { cs.pop_back(); if (!cs.empty()) low[cs.back()] = std::min(low[cs.back()], low[v]); if (low[v] == idx[v]) { size.push_back(0); while (true) { uint32_t w = st.back(); st.pop_back(); on[w] = 0; comp[w] = nc; size[nc]++; if (w == v) break; } nc++; } } } }
    uint32_t big = std::max_element(size.begin(), size.end()) - size.begin(); size_t isl = 0; for (auto &r : R) if (comp[r.tail] != big || comp[r.head] != big) r.flags |= F_ISLAND, isl++; LOG("main network %u of %u junctions; %zu cut-off roads", size[big], N, isl); }
  { vector<uint8_t> deg(N, 0), exits(N, 0); for (auto &r : R) { if (deg[r.tail] < 255) deg[r.tail]++; if (!(r.flags & F_ROUND)) exits[r.tail] = 1; } for (auto &r : R) { r.exits = deg[r.head]; if (exits[r.head]) r.flags |= F_EXIT; } }
  {
    vector<uint32_t> outRoom(N, 0), inRoom(N, 0);
    for (auto &r : R) {
      if (r.tail == r.head) continue;
      outRoom[r.tail]++;
      inRoom[r.head]++;
    }
    out.start(outRoom);
    in.start(inRoom);
  }
  const size_t linksAtFirst = out.used() + in.used();
  for (uint32_t i = 0; i < R.size(); i++) if (R[i].tail != R[i].head) { relaxEdge(out, R[i].tail, R[i].head, R[i].ms, ORIG | i); relaxEdge(in, R[i].head, R[i].tail, R[i].ms, ORIG | i); }
  dist.assign(N, 0); stampv.assign(N, 0); level.assign(N, 0); dead.assign(N, 0); vector<uint32_t> depth(N, 0), order; order.reserve(N);
  auto liveDeg = [&](uint32_t v) { int d = 0; for (auto &e : out[v]) d += !dead[e.to]; for (auto &e : in[v]) d += !dead[e.to]; return d; };
  auto prio = [&](uint32_t v) { int d = liveDeg(v), s = contract(v, false, 60); return int(4 * s - 2 * d + (int)depth[v] * 2) + 1000000; };
  typedef std::pair<uint32_t, uint32_t> PV; std::priority_queue<PV, vector<PV>, std::greater<PV>> pq; for (uint32_t v = 0; v < N; v++) pq.push({(uint32_t)prio(v), v}); LOG("contracting %u junctions, %zu roads", N, R.size());
  Big<E> kept(DISK);         // links of finished junctions, in the order they were finished
  vector<NodeRec> keptAt(N);  // where each junction's links start, then how many go up and how many come down
  size_t shortcuts = 0;
  while (!pq.empty()) {
    auto [p, v] = pq.top(); pq.pop(); if (dead[v]) continue; uint32_t np = prio(v); if (!pq.empty() && np > pq.top().first) { pq.push({np, v}); continue; }
    shortcuts += contract(v, true, 400); dead[v] = 1; level[v] = order.size(); order.push_back(v);
    if (kept.size() + out.size(v) + in.size(v) > 0xFFFFFFFFu) { LOG("too many links"); return 1; }
    keptAt[v] = {uint32_t(kept.size()), uint16_t(out.size(v)), uint16_t(in.size(v))};
    // Finished junctions were already taken out of their neighbours' lists, so every link here leads to a live one.
    for (auto &e : out[v]) {
      kept.push_back(e);
      depth[e.to] = std::max(depth[e.to], depth[v] + 1);
      in.removeTo(e.to, v);
    }
    for (auto &e : in[v]) {
      kept.push_back(e);
      depth[e.to] = std::max(depth[e.to], depth[v] + 1);
      out.removeTo(e.to, v);
    }
    out.drop(v);
    in.drop(v);
    if (order.size() % 500000 == 0) LOG("  %zu done", order.size());
  }
  LOG("%zu shortcuts tried; link memory grew from %zu to %zu entries", shortcuts, linksAtFirst, out.used() + in.used());
  out.release();
  in.release();
  auto links = [&](uint32_t v) { return LinkPool<E>::List{kept.data() + keptAt[v].first, kept.data() + keptAt[v].first + keptAt[v].up + keptAt[v].down}; };
  // Node order on the card: the top of the hierarchy first, then subtrees together, so a search touches few pages.
  vector<uint32_t> parent(N, NONE), newId(N, NONE); for (uint32_t v : order) for (auto &e : links(v)) if (parent[v] == NONE || level[e.to] < level[parent[v]]) parent[v] = e.to;
  { vector<uint32_t> kidsFirst(N + 1, 0), kids(N); for (uint32_t v = 0; v < N; v++) if (parent[v] != NONE) kidsFirst[parent[v] + 1]++; std::partial_sum(kidsFirst.begin(), kidsFirst.end(), kidsFirst.begin()); auto fl = kidsFirst; for (uint32_t i = N; i-- > 0;) { uint32_t v = order[i]; if (parent[v] != NONE) kids[fl[parent[v]]++] = v; }
    uint32_t c = 0, top = std::min<uint32_t>(N, std::max<uint32_t>(1024, N / 200)); for (uint32_t i = 0; i < top; i++) newId[order[N - 1 - i]] = c++;
    vector<uint32_t> st; for (uint32_t i = N; i-- > 0;) { uint32_t r = order[i]; if (parent[r] != NONE) continue; st.push_back(r); while (!st.empty()) { uint32_t v = st.back(); st.pop_back(); if (newId[v] == NONE) newId[v] = c++; for (uint32_t k = kidsFirst[v + 1]; k-- > kidsFirst[v];) st.push_back(kids[k]); } } }
  vector<uint32_t> old(N); for (uint32_t v = 0; v < N; v++) old[newId[v]] = v;
  vector<NodeRec> idx(N + 1); Big<Arc> arcs(DISK); uint32_t maxDeg = 0;
  for (uint32_t i = 0; i < N; i++) { uint32_t v = old[i]; idx[i] = {(uint32_t)arcs.size(), keptAt[v].up, keptAt[v].down}; maxDeg = std::max<uint32_t>(maxDeg, keptAt[v].up + keptAt[v].down); for (auto &e : links(v)) arcs.push_back({newId[e.to], e.w, e.via & ORIG ? e.via : newId[e.via]}); }
  idx[N] = {(uint32_t)arcs.size(), 0, 0}; for (auto &r : R) r.tail = newId[r.tail], r.head = newId[r.head];
  LOG("%zu arcs on the card, largest junction %u", arcs.size(), maxDeg);
  // Snap grid
  Header H{}; H.magic = ROADS_MAGIC; H.version = 1; H.nodes = N; H.roads = R.size(); auto fdiv = [](int32_t a, int32_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }; const int C = 1000000 / CELLS_PER_DEG;
  int32_t a0 = INT32_MAX, a1 = INT32_MIN, o0 = INT32_MAX, o1 = INT32_MIN; for (auto &p : nodeLL) { a0 = std::min(a0, p.lat); a1 = std::max(a1, p.lat); o0 = std::min(o0, p.lon); o1 = std::max(o1, p.lon); }
  H.lat0 = fdiv(a0, C) - 1; H.lon0 = fdiv(o0, C) - 1; H.rows = fdiv(a1, C) + 2 - H.lat0; H.cols = fdiv(o1, C) + 2 - H.lon0; struct CellRoad { uint32_t cell, road; }; Big<CellRoad> cr(DISK);
  for (uint32_t i = 0; i < R.size(); i++) { if (R[i].flags & F_ISLAND) continue; const uint8_t *g = &shapes[size_t(R[i].geom) * 4]; LL p; memcpy(&p, g, 8); const int16_t *d = (const int16_t *)(g + 8); uint32_t last = NONE; vector<uint32_t> mine;
    auto touch = [&](LL q) { int32_t y = std::clamp<int32_t>(fdiv(q.lat, C) - H.lat0, 0, H.rows - 1), x = std::clamp<int32_t>(fdiv(q.lon, C) - H.lon0, 0, H.cols - 1); uint32_t c = y * H.cols + x; if (c != last) { last = c; if (std::find(mine.begin(), mine.end(), c) == mine.end()) mine.push_back(c); } }; touch(p);
    for (int k = 1; k < R[i].npts; k++) { LL q{p.lat + *d, p.lon + d[1]}; d += 2; int s = std::max(std::abs(q.lat - p.lat), std::abs(q.lon - p.lon)) / (C / 4) + 1; for (int j = 1; j <= s; j++) touch({p.lat + (q.lat - p.lat) * j / s, p.lon + (q.lon - p.lon) * j / s}); p = q; } for (uint32_t c : mine) cr.push_back({c, i}); }
  std::sort(cr.begin(), cr.end(), [](const CellRoad &a, const CellRoad &b) { return a.cell != b.cell ? a.cell < b.cell : a.road < b.road; }); vector<uint32_t> grid(size_t(H.rows) * H.cols + 1, 0), cell(cr.size()); for (size_t i = 0; i < cr.size(); i++) grid[cr[i].cell + 1]++, cell[i] = cr[i].road; std::partial_sum(grid.begin(), grid.end(), grid.begin());
  FILE *f = fopen(outPath.c_str(), "wb"); if (!f) { LOG("cannot write %s", outPath.c_str()); return 1; } SecW w{f, sizeof H}; fwrite(&H, sizeof H, 1, f);
  H.index = w.put(idx.data(), 8, idx.size()); H.arcs = w.put(arcs.data(), 12, arcs.size()); H.road = w.put(R.data(), sizeof(Road), R.size()); H.geom = w.put(shapes.data(), 1, shapes.size()); H.names = w.put(names.data(), 1, names.size()); H.grid = w.put(grid.data(), 4, grid.size()); H.cellRoads = w.put(cell.data(), 4, cell.size()); H.places = w.put(pr.data(), 16, pr.size()); H.placeText = w.put(pt.data(), 1, pt.size());
  time_t t = time(nullptr); strftime(H.built, sizeof H.built, "%Y-%m-%d", gmtime(&t)); snprintf(H.region, sizeof H.region, "%s", region.c_str()); fseek(f, 0, SEEK_SET); fwrite(&H, sizeof H, 1, f); if (fclose(f)) return 1;
  LOG("wrote %s: %.1f MB, %u junctions, %u roads, %zu places; %.1f bytes per junction", outPath.c_str(), w.pos / 1e6, N, H.roads, pr.size(), double(w.pos) / N); return 0;
}
static string folderOf(const string &path) {
  size_t slash = path.rfind('/');
  return slash == string::npos ? "." : path.substr(0, slash + 1);
}
int main(int c, char **v) {
  try {
    if (c >= 4) bigDir = folderOf(string(v[1]) == "--synthetic" ? v[3] : v[1]);
    if (c == 4 && string(v[1]) == "--synthetic") { synthetic(atol(v[2])); firstCopy = segs.size(); return run(v[3], "synthetic"); }
    if (c < 4) { fprintf(stderr, "usage: nomadc out.nmr region a.osm.pbf [...]\n       nomadc --synthetic N out.nmr\n"); return 2; }
    importOsm(vector<string>(v + 3, v + c)); return run(v[1], v[2]);
  } catch (std::exception &e) { fprintf(stderr, "error: %s\n", e.what()); return 1; }
}
