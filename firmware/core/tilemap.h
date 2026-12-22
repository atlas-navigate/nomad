// Draws the same Protomaps basemap ATLAS uses (map.pmtiles, PMTiles v3, vector tiles) straight from the card.
#pragma once
#include <list>
#include <memory>
#include <string>
#include "gfx.h"
#include "fonts.h"
#include "page_store.h"
#include "router.h"
namespace nomad {
bool gunzip(const uint8_t *in, size_t n, std::vector<uint8_t> &out, size_t maxOut);                    // platform: zlib on a PC, miniz on the phone

class PmTiles {
 public:
  PageStore s; int minZ = 0, maxZ = 0; bool ok = false;
  template <class S> bool open(S src, uint32_t cachePages) { return s.open(src, cachePages) && header(); }
  bool header() {
    uint8_t h[127]; ok = false; if (!s.readRaw(0, h, 127) || memcmp(h, "PMTiles", 7) || h[7] != 3) return false; auto u64 = [&](int o) { uint64_t v; memcpy(&v, h + o, 8); return v; };
    root_ = u64(8); rootN_ = u64(16); leaf_ = u64(40); data_ = u64(56); if (h[97] != 2 || h[98] != 2 || h[99] != 1) return false; minZ = h[100]; maxZ = h[101]; std::vector<uint8_t> z(rootN_); if (rootN_ > (1u << 20) || !s.readRaw(root_, z.data(), rootN_)) return false; ok = parse(z, rootDir_); return ok;
  }
  bool tile(int z, uint32_t x, uint32_t y, std::vector<uint8_t> &out) {
    if (!ok) return false; uint64_t id = tileId(z, x, y); const std::vector<En> *d = &rootDir_;
    for (int depth = 0; depth < 4; depth++) { size_t lo = 0, hi = d->size(); while (lo < hi) { size_t m = (lo + hi) / 2; if ((*d)[m].id <= id) lo = m + 1; else hi = m; } if (!lo) return false; const En &e = (*d)[lo - 1];
      if (e.run) { if (id >= e.id + e.run) return false; if (e.len > (2u << 20)) return false; std::vector<uint8_t> z8(e.len); return s.readRaw(data_ + e.off, z8.data(), e.len) && gunzip(z8.data(), e.len, out, 8u << 20); }
      Leaf *hit = nullptr; for (auto &l : leaves_) if (l.off == e.off) hit = &l; if (!hit) { std::vector<uint8_t> z8(e.len); if (e.len > (2u << 20) || !s.readRaw(leaf_ + e.off, z8.data(), e.len)) return false; Leaf l; l.off = e.off; if (!parse(z8, l.d)) return false; if (leaves_.size() >= 6) leaves_.pop_back(); leaves_.push_front(std::move(l)); hit = &leaves_.front(); } d = &hit->d; }
    return false;
  }
 private:
  struct En { uint64_t id, off; uint32_t len, run; }; struct Leaf { uint64_t off; std::vector<En> d; }; std::vector<En> rootDir_; std::list<Leaf> leaves_; uint64_t root_, rootN_, leaf_, data_;
  static uint64_t tileId(int z, uint32_t x, uint32_t y) { uint64_t acc = ((1ull << (2 * z)) - 1) / 3; for (int a = z - 1; a >= 0; a--) { uint32_t s = 1u << a, rx = (x & s) ? 1 : 0, ry = (y & s) ? 1 : 0; acc += uint64_t(s) * s * ((3 * rx) ^ ry); if (!ry) { if (rx) { x = s - 1 - (x & (s - 1)); y = s - 1 - (y & (s - 1)); } std::swap(x, y); } x &= s - 1; y &= s - 1; } return acc; }
  static bool parse(const std::vector<uint8_t> &gz, std::vector<En> &d) { std::vector<uint8_t> b; if (!gunzip(gz.data(), gz.size(), b, 8u << 20)) return false; const uint8_t *p = b.data(), *e = p + b.size(); auto vi = [&] { uint64_t v = 0; int s = 0; while (p < e) { uint8_t c = *p++; v |= uint64_t(c & 127) << s; if (!(c & 128)) break; s += 7; } return v; }; uint64_t n = vi(); if (n > 400000) return false; d.resize(n); uint64_t id = 0; for (auto &x : d) x.id = id += vi(); for (auto &x : d) x.run = vi(); for (auto &x : d) x.len = vi(); for (size_t i = 0; i < n; i++) { uint64_t o = vi(); d[i].off = o ? o - 1 : i ? d[i - 1].off + d[i - 1].len : 0; } return true; }
};

// What the renderer keeps of a tile: only things worth drawing on a 4.3 inch screen.
enum Kind : uint8_t { K_NONE, K_WATER, K_PARK, K_FOREST, K_URBAN, K_SPECIAL, K_RIVER, K_HIGHWAY, K_MAJOR, K_MEDIUM, K_MINOR, K_SERVICE, K_PATH, K_RAIL, K_PLACE, K_POI };
struct Feat { Kind kind; uint8_t rank; uint32_t p0, pn, r0, rn; int name; bool link; };
struct Tile { int z; uint32_t x, y; int extent = 4096; std::vector<int16_t> pts; std::vector<uint32_t> rings; std::vector<Feat> f; std::vector<std::string> names; bool empty = true; };

class TileDecoder {
  struct B { const uint8_t *p, *e; bool more() { return p < e; } uint64_t vi() { uint64_t v = 0; int s = 0; while (p < e) { uint8_t c = *p++; v |= uint64_t(c & 127) << s; if (!(c & 128)) break; s += 7; if (s > 63) break; } return v; } B sub() { uint64_t n = vi(); if (n > uint64_t(e - p)) n = e - p; B b{p, p + n}; p += n; return b; } void skip(int w) { if (w == 0) vi(); else if (w == 1) p += 8; else if (w == 2) sub(); else p += 4; if (p > e) p = e; } };
 public:
  static void decode(const std::vector<uint8_t> &mvt, Tile &t) { B b{mvt.data(), mvt.data() + mvt.size()}; while (b.more()) { uint64_t k = b.vi(); if (k == 26) layer(b.sub(), t); else b.skip(k & 7); } t.empty = t.f.empty(); }
 private:
  static bool is(std::string_view a, std::initializer_list<const char *> l) { for (auto x : l) if (a == x) return true; return false; }
  static void layer(B b, Tile &t) {
    std::string_view name; std::vector<std::string_view> keys; std::vector<B> vals, feats; int ext = 4096; auto sv = [](B x) { return std::string_view((const char *)x.p, x.e - x.p); };
    while (b.more()) { uint64_t k = b.vi(); int f = k >> 3; if (f == 1) name = sv(b.sub()); else if (f == 2) feats.push_back(b.sub()); else if (f == 3) keys.push_back(sv(b.sub())); else if (f == 4) vals.push_back(b.sub()); else if (f == 5) ext = b.vi(); else b.skip(k & 7); }
    int L = name == "water" ? 1 : name == "landuse" ? 2 : name == "natural" ? 3 : name == "roads" ? 4 : name == "places" ? 5 : name == "physical_line" ? 6 : name == "transit" ? 7 : name == "pois" ? 8 : name == "landcover" ? 3 : 0; if (!L) return; t.extent = ext;
    auto str = [&](uint32_t i) -> std::string_view { if (i >= vals.size()) return {}; B v = vals[i]; while (v.more()) { uint64_t k = v.vi(); if (k == 10) return sv(v.sub()); v.skip(k & 7); } return {}; }; auto num = [&](uint32_t i) -> double { if (i >= vals.size()) return 0; B v = vals[i]; while (v.more()) { uint64_t k = v.vi(); int f = k >> 3; if (f == 2) { float x; memcpy(&x, v.p, 4); return x; } if (f == 3) { double x; memcpy(&x, v.p, 8); return x; } if (f == 4 || f == 5) return v.vi(); if (f == 6) { uint64_t u = v.vi(); return double(int64_t(u >> 1) ^ -int64_t(u & 1)); } v.skip(k & 7); } return 0; };
    int kKind = -1, kDet = -1, kName = -1, kLink = -1, kPop = -1, kName2 = -1; for (size_t i = 0; i < keys.size(); i++) { auto k = keys[i]; if (k == "pmap:kind" || k == "kind") kKind = i; else if (k == "pmap:kind_detail" || k == "kind_detail") kDet = i; else if (k == "name") kName = i; else if (k == "name:en") kName2 = i; else if (k == "pmap:link" || k == "is_link") kLink = i; else if (k == "pmap:population_rank" || k == "population_rank") kPop = i; }
    std::vector<int> seen(vals.size(), -1);
    for (B f : feats) {
      B tg{nullptr, nullptr}, ge{nullptr, nullptr}; int type = 0; while (f.more()) { uint64_t k = f.vi(); int n = k >> 3; if (n == 2) tg = f.sub(); else if (n == 3) type = f.vi(); else if (n == 4) ge = f.sub(); else f.skip(k & 7); }
      std::string_view kind, det; int nm = -1, nmEn = -1, pop = 0; bool link = false; while (tg.more()) { int k = tg.vi(); uint32_t v = tg.vi(); if (k == kKind) kind = str(v); else if (k == kDet) det = str(v); else if (k == kName) nm = v; else if (k == kName2) nmEn = v; else if (k == kLink) link = num(v) != 0; else if (k == kPop) pop = num(v); } if (nmEn >= 0) nm = nmEn;
      Kind K = K_NONE; uint8_t rank = 0;
      if (L == 1 && type == 3) { if (kind != "swimming_pool") K = K_WATER; } else if (L == 2 && type == 3) { if (is(kind, {"park", "nature_reserve", "national_park", "protected_area", "golf_course", "cemetery", "garden", "grass", "recreation_ground", "pitch", "playground"})) K = K_PARK; else if (is(kind, {"forest", "wood"})) K = K_FOREST; else if (is(kind, {"industrial", "commercial", "residential", "urban_area", "retail", "railway"})) K = K_URBAN; else if (is(kind, {"hospital", "school", "university", "college", "military", "aerodrome", "airfield"})) K = K_SPECIAL; }
      else if (L == 3 && type == 3) { if (is(kind, {"forest", "wood"})) K = K_FOREST; else if (is(kind, {"grass", "scrub", "meadow", "park", "national_park"})) K = K_PARK; } else if (L == 4 && type == 2) { K = kind == "highway" ? K_HIGHWAY : kind == "major_road" ? K_MAJOR : kind == "medium_road" ? K_MEDIUM : kind == "minor_road" ? (det == "service" ? K_SERVICE : K_MINOR) : kind == "path" ? K_PATH : kind == "rail" ? K_RAIL : K_NONE; }
      else if (L == 5 && type == 1 && nm >= 0) { K = K_PLACE; rank = is(det, {"city"}) ? 0 : is(det, {"town"}) ? 1 : is(det, {"village"}) ? 2 : is(kind, {"country"}) ? 9 : is(kind, {"region", "state"}) ? 8 : pop >= 9 ? 0 : 3; } else if (L == 6 && type == 2) { if (is(kind, {"river", "canal", "stream"})) K = K_RIVER, rank = kind == "stream"; } else if (L == 7 && type == 2) { if (is(kind, {"rail"})) K = K_RAIL; } else if (L == 8 && type == 1 && nm >= 0) { if (is(kind, {"hospital", "peak", "camp_site", "park", "aerodrome", "library", "fuel", "police", "fire_station", "university", "stadium", "marina", "station", "attraction"})) K = K_POI; }
      if (K == K_NONE) continue; Feat o{K, rank, uint32_t(t.pts.size() / 2), 0, uint32_t(t.rings.size()), 0, -1, link}; int x = 0, y = 0; while (ge.more()) { uint32_t c = ge.vi(); int op = c & 7, n = c >> 3; if (op == 7) continue; for (int i = 0; i < n && ge.more(); i++) { uint32_t a = ge.vi(), d = ge.vi(); x += int(a >> 1) ^ -int(a & 1); y += int(d >> 1) ^ -int(d & 1); if (op == 1 && uint32_t(t.pts.size() / 2) > o.p0 + (t.rings.size() > o.r0 ? 0 : 0)) { uint32_t e = t.pts.size() / 2; if (t.rings.size() == o.r0 ? e > o.p0 : e > t.rings.back()) t.rings.push_back(e); } t.pts.push_back(std::clamp(x, -32000, 32000)); t.pts.push_back(std::clamp(y, -32000, 32000)); } }
      uint32_t e = t.pts.size() / 2; if (e > (t.rings.size() > o.r0 ? t.rings.back() : o.p0)) t.rings.push_back(e); o.pn = e - o.p0; o.rn = t.rings.size() - o.r0; if (!o.pn) continue; if (nm >= 0 && nm < (int)vals.size()) { if (seen[nm] < 0) { seen[nm] = t.names.size(); t.names.push_back(ascii(str(nm))); } o.name = seen[nm]; } t.f.push_back(o); }
  }
  static std::string ascii(std::string_view s) { std::string o; for (size_t i = 0; i < s.size() && o.size() < 60; i++) { unsigned char c = s[i]; if (c < 128) o += c; else if (c == 0xC3 && i + 1 < s.size()) { static const char m[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"; unsigned char d = s[++i]; if (d >= 0x80 && d < 0xC0) o += m[d - 0x80]; } } return o; }
};

struct Theme { Color land, water, park, forest, urban, special, casing, highway, major, medium, minor, service, path, rail, label, halo, route, routeCase; };
constexpr Theme NIGHT{0x1B2530, 0x0E1720, 0x20352D, 0x1D3129, 0x1E2935, 0x232E3B, 0x151D26, 0x93A3B3, 0x748495, 0x5C6B7B, 0x445261, 0x35414E, 0xB07A2A, 0x3A4552, 0xD5DEE7, 0x131A22, 0x35B6F2, 0x0B4C73};
constexpr Theme DAY{0xEEF1EE, 0xA9CDE3, 0xCFE5C8, 0xBEDAB5, 0xE6E8E7, 0xE3DEE8, 0xB9BFC4, 0xF2A65A, 0xFFE08A, 0xFFFFFF, 0xFFFFFF, 0xFAFAFA, 0xC77A1A, 0xB4B9BE, 0x24313D, 0xFFFFFF, 0x1277D6, 0x0B4C8C};

struct View { double lat = 38.9, lon = -77.0, zoom = 13; float rot = 0; Rect r{0, 0, 480, 800}; float ax = .5f, ay = .5f; };     // rot in radians; the position sits at (ax, ay) of r
class TileMap {
 public:
  PmTiles pm; std::list<std::unique_ptr<Tile>> cache; size_t maxTiles = 24; uint32_t decoded = 0; int budget = 1000;    // budget = new tiles per frame, so touch stays smooth
  static void world(double lat, double lon, double &x, double &y) { x = (lon + 180) / 360; double s = sin(lat * M_PI / 180); y = .5 - log((1 + s) / (1 - s)) / (4 * M_PI); }
  static void unworld(double x, double y, double &lat, double &lon) { lon = x * 360 - 180; lat = atan(sinh(M_PI * (1 - 2 * y))) * 180 / M_PI; }
  static V2 project(const View &v, double lat, double lon) { double x, y, cx, cy; world(lat, lon, x, y); world(v.lat, v.lon, cx, cy); double k = 256 * pow(2, v.zoom), dx = (x - cx) * k, dy = (y - cy) * k, c = cos(v.rot), s = sin(v.rot); return {float(v.r.x + v.r.w * v.ax + dx * c - dy * s), float(v.r.y + v.r.h * v.ay + dx * s + dy * c)}; }
  static void unproject(const View &v, float px, float py, double &lat, double &lon) { double k = 256 * pow(2, v.zoom), ux = px - (v.r.x + v.r.w * v.ax), uy = py - (v.r.y + v.r.h * v.ay), c = cos(v.rot), s = sin(v.rot), cx, cy; world(v.lat, v.lon, cx, cy); unworld(cx + (ux * c + uy * s) / k, cy + (-ux * s + uy * c) / k, lat, lon); }
  bool draw(Gfx &g, const View &v, const Theme &T, const std::vector<Point> *route = nullptr, bool dayStyle = false) {             // false: more tiles still to load
    g.setClip(v.r); g.rect(v.r.x, v.r.y, v.r.w, v.r.h, T.land); bool complete = true; if (pm.ok) {
      // Match ATLAS: same web-mercator zoom numbers, tiles to z15, overzoomed to 19.
      int tz = std::clamp((int)floor(v.zoom + .35), pm.minZ, pm.maxZ); double cx, cy; world(v.lat, v.lon, cx, cy); double ex0 = 1e9, ey0 = 1e9, ex1 = -1e9, ey1 = -1e9; for (int i = 0; i < 4; i++) { double la, lo, x, y; unproject(v, v.r.x + (i & 1) * v.r.w, v.r.y + (i >> 1) * v.r.h, la, lo); world(la, lo, x, y); ex0 = std::min(ex0, x); ex1 = std::max(ex1, x); ey0 = std::min(ey0, y); ey1 = std::max(ey1, y); }
      while (tz > pm.minZ && (floor(ex1 * (1 << tz)) - floor(ex0 * (1 << tz)) + 1) * (floor(ey1 * (1 << tz)) - floor(ey0 * (1 << tz)) + 1) > 16) tz--; int n = 1 << tz; std::vector<Tile *> ts; int left = budget;
      for (int y = std::max(0, (int)floor(ey0 * n)); y <= std::min(n - 1, (int)floor(ey1 * n)); y++) for (int x = std::max(0, (int)floor(ex0 * n)); x <= std::min(n - 1, (int)floor(ex1 * n)); x++) { bool pend = false; Tile *t = get(tz, x, y, left, pend); if (t && !t->empty) ts.push_back(t); if (pend) complete = false; }
      float z = v.zoom; for (Kind k : {K_URBAN, K_SPECIAL, K_PARK, K_FOREST, K_WATER}) fills(g, v, ts, k, k == K_URBAN ? T.urban : k == K_SPECIAL ? T.special : k == K_PARK ? T.park : k == K_FOREST ? T.forest : T.water);
      strokes(g, v, ts, K_RIVER, T.water, wid(z, 8, 1, 16, 6)); if (z >= 12) strokes(g, v, ts, K_RAIL, T.rail, 1.3f); if (z >= 13) strokes(g, v, ts, K_PATH, T.path, wid(z, 13, .8f, 18, 3), 20); if (z >= 14) strokes(g, v, ts, K_SERVICE, T.service, wid(z, 14, 1, 18, 7));
      struct S { Kind k; Color c; float w; }; S rd[] = {{K_MINOR, T.minor, wid(z, 12, .7f, 18, 14)}, {K_MEDIUM, T.medium, wid(z, 10, .8f, 18, 18)}, {K_MAJOR, T.major, wid(z, 8, .8f, 18, 20)}, {K_HIGHWAY, T.highway, wid(z, 5, .8f, 18, 24)}};
      if (z >= 12.5) for (auto &s : rd) if (s.k != K_MINOR || z >= 13.5) strokes(g, v, ts, s.k, T.casing, s.w + (dayStyle ? 1.6f : 2.4f)); for (auto &s : rd) if (s.k != K_MINOR || z >= 11.5) strokes(g, v, ts, s.k, s.c, s.w);
      if (route) drawRoute(g, v, *route, T); labels(g, v, ts, T); } else if (route) drawRoute(g, v, *route, T);
    g.noClip(); return complete;
  }
 private:
  static float wid(float z, float z0, float w0, float z1, float w1) { float t = std::clamp((z - z0) / (z1 - z0), 0.f, 1.3f); return w0 * powf(w1 / w0, t); }
  Tile *get(int z, uint32_t x, uint32_t y, int &left, bool &pend) { for (auto it = cache.begin(); it != cache.end(); ++it) if ((*it)->z == z && (*it)->x == x && (*it)->y == y) { cache.splice(cache.begin(), cache, it); return cache.front().get(); } if (left-- <= 0) { pend = true; return nullptr; } auto t = std::make_unique<Tile>(); t->z = z; t->x = x; t->y = y; std::vector<uint8_t> raw; if (pm.tile(z, x, y, raw)) TileDecoder::decode(raw, *t); decoded++; if (cache.size() >= maxTiles) cache.pop_back(); cache.push_front(std::move(t)); return cache.front().get(); }
  struct Xf { float a, b, c, d, e, f; V2 operator()(const int16_t *p) const { return {a * p[0] + b * p[1] + c, d * p[0] + e * p[1] + f}; } };
  static Xf xf(const View &v, const Tile &t) { double cx, cy, n = 1 << t.z; world(v.lat, v.lon, cx, cy); double k = 256 * pow(2, v.zoom), u = k / n / t.extent, ox = (t.x / n - cx) * k, oy = (t.y / n - cy) * k, c = cos(v.rot), s = sin(v.rot); return {float(u * c), float(-u * s), float(v.r.x + v.r.w * v.ax + ox * c - oy * s), float(u * s), float(u * c), float(v.r.y + v.r.h * v.ay + ox * s + oy * c)}; }
  std::vector<V2> pv_; std::vector<int> pe_;
  void fills(Gfx &g, const View &v, std::vector<Tile *> &ts, Kind k, Color c) { for (Tile *t : ts) { Xf m = xf(v, *t); for (auto &f : t->f) if (f.kind == k) { pv_.clear(); pe_.clear(); for (uint32_t i = 0; i < f.pn; i++) pv_.push_back(m(&t->pts[2 * (f.p0 + i)])); for (uint32_t r = 0; r < f.rn; r++) pe_.push_back(t->rings[f.r0 + r] - f.p0); g.polygon(pv_, pe_, c); } } }
  void strokes(Gfx &g, const View &v, std::vector<Tile *> &ts, Kind k, Color c, float w, int a = 32) { for (Tile *t : ts) { Xf m = xf(v, *t); for (auto &f : t->f) if (f.kind == k) { float ww = f.link || f.rank ? w * .62f : w; int al = a; if (ww < 1) { al = std::max(4, int(a * ww)); ww = 1; } uint32_t s = f.p0; for (uint32_t r = 0; r < f.rn; r++) { uint32_t e = t->rings[f.r0 + r]; V2 q = m(&t->pts[2 * s]); for (uint32_t i = s + 1; i < e; i++) { V2 n = m(&t->pts[2 * i]); if (i + 1 < e && fabsf(n.x - q.x) + fabsf(n.y - q.y) < 1.2f) continue; g.line(q, n, ww, c, al); q = n; } s = e; } } } }
  static void drawRoute(Gfx &g, const View &v, const std::vector<Point> &p, const Theme &T) { float w = wid(v.zoom, 6, 4, 18, 17); for (int pass = 0; pass < 2; pass++) { V2 q{}; bool have = false; for (size_t i = 0; i < p.size(); i++) { V2 n = project(v, p[i].lat * 1e-6, p[i].lon * 1e-6); if (have) { if (i + 1 < p.size() && fabsf(n.x - q.x) + fabsf(n.y - q.y) < 1.5f) continue; g.line(q, n, pass ? w : w + 4, pass ? T.route : T.routeCase); } q = n; have = true; } } }
  void labels(Gfx &g, const View &v, std::vector<Tile *> &ts, const Theme &T) {
    std::vector<Rect> used; std::vector<const std::string *> named; auto free = [&](Rect r) { for (auto &u : used) if (r.x < u.x + u.w && u.x < r.x + r.w && r.y < u.y + u.h && u.y < r.y + r.h) return false; used.push_back(r); return true; };
    for (int rank = 0; rank <= 3; rank++) { if ((rank == 1 && v.zoom < 8) || (rank == 2 && v.zoom < 10.5) || (rank == 3 && v.zoom < 12.5)) break; for (Tile *t : ts) { Xf m = xf(v, *t); for (auto &f : t->f) if (f.kind == K_PLACE && f.rank == rank && f.name >= 0 && (rank || v.zoom < 14.5)) { const std::string &s = t->names[f.name]; if (s.empty() || dup(named, s)) continue; V2 p = m(&t->pts[2 * f.p0]); const Font &F = rank == 0 ? F20 : rank == 1 ? F16 : F13; int w = Gfx::width(F, s.c_str()); Rect r{int(p.x - w / 2), int(p.y - F.line / 2), w, F.line}; if (!v.r.has(p.x, p.y) || !free({r.x - 6, r.y - 4, r.w + 12, r.h + 8})) continue; g.textOutline(r.x, r.y, s.c_str(), F, T.label, T.halo); named.push_back(&s); } } }
    if (v.zoom < 11.5) return; for (Kind k : {K_HIGHWAY, K_MAJOR, K_MEDIUM, K_MINOR}) { if ((k == K_MEDIUM && v.zoom < 13) || (k == K_MINOR && v.zoom < 14.6)) continue; for (Tile *t : ts) { Xf m = xf(v, *t); for (auto &f : t->f) if (f.kind == k && f.name >= 0 && !f.link) { const std::string &s = t->names[f.name]; if (s.size() < 2 || dup(named, s)) continue; const Font &F = k == K_MINOR ? F13 : F13; int w = Gfx::width(F, s.c_str());
            uint32_t s0 = f.p0; for (uint32_t r = 0; r < f.rn; r++) { uint32_t e = t->rings[f.r0 + r]; bool placed = false; float best = 0; V2 A{}, B{}; for (uint32_t i = s0; i + 1 < e; i++) { V2 a = m(&t->pts[2 * i]); uint32_t j = i + 1; V2 b = m(&t->pts[2 * j]); float ang = atan2f(b.y - a.y, b.x - a.x); while (j + 1 < e) { V2 n = m(&t->pts[2 * (j + 1)]); float d = fabsf(remainderf(atan2f(n.y - a.y, n.x - a.x) - ang, 2 * M_PI)); if (d > .12f) break; b = n; j++; } float L = hypotf(b.x - a.x, b.y - a.y); V2 c{(a.x + b.x) / 2, (a.y + b.y) / 2}; if (L > best && c.x > v.r.x + 10 && c.y > v.r.y + 10 && c.x < v.r.x + v.r.w - 10 && c.y < v.r.y + v.r.h - 10) best = L, A = a, B = b; }
              if (best > w * .9f) { float ang = atan2f(B.y - A.y, B.x - A.x); if (ang > M_PI / 2) ang -= M_PI; if (ang < -M_PI / 2) ang += M_PI; V2 c{(A.x + B.x) / 2, (A.y + B.y) / 2}; float ex = fabsf(cosf(ang)) * w / 2 + 9, ey = fabsf(sinf(ang)) * w / 2 + 9; if (free({int(c.x - ex), int(c.y - ey), int(2 * ex), int(2 * ey)})) { g.textRot(c.x, c.y, ang, s.c_str(), F, T.label, T.halo); named.push_back(&s); placed = true; } } s0 = e; if (placed) break; } } } }
  }
  static bool dup(std::vector<const std::string *> &n, const std::string &s) { for (auto p : n) if (*p == s) return true; return false; }
};
}  // namespace nomad
