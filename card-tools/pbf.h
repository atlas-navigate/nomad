// Minimal OpenStreetMap .osm.pbf reader (nodes, ways, relations). Needs zlib only.
#pragma once
#include <zlib.h>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace pbf {
struct Buf {
  const uint8_t *p, *e;
  bool more() const { return p < e; }
  uint64_t varint() {
    uint64_t v = 0; int s = 0;
    while (p < e) { uint8_t b = *p++; v |= uint64_t(b & 127) << s; if (!(b & 128)) return v; s += 7; if (s > 63) break; }
    throw std::runtime_error("bad varint");
  }
  int64_t svarint() { uint64_t v = varint(); return int64_t(v >> 1) ^ -int64_t(v & 1); }
  Buf bytes() { uint64_t n = varint(); if (n > uint64_t(e - p)) throw std::runtime_error("bad length"); Buf b{p, p + n}; p += n; return b; }
  std::string_view sv() { Buf b = bytes(); return {(const char *)b.p, size_t(b.e - b.p)}; }
  void skip(int wire) {
    if (wire == 0) varint(); else if (wire == 1) p += 8; else if (wire == 2) bytes(); else if (wire == 5) p += 4;
    else throw std::runtime_error("bad wire type");
    if (p > e) throw std::runtime_error("truncated");
  }
};
struct Tags {
  std::vector<std::pair<std::string_view, std::string_view>> kv;
  std::string_view operator[](std::string_view k) const { for (auto &t : kv) if (t.first == k) return t.second; return {}; }
  bool has(std::string_view k) const { return !(*this)[k].empty(); }
};
struct Member { char type; int64_t ref; std::string_view role; };
struct Handler {
  std::function<void(int64_t, double, double, const Tags &)> node;
  std::function<void(int64_t, const Tags &, const std::vector<int64_t> &)> way;
  std::function<void(int64_t, const Tags &, const std::vector<Member> &)> relation;
};

inline void block(Buf b, Handler &h) {
  std::vector<std::string_view> st; std::vector<Buf> groups;
  int64_t gran = 100, lat0 = 0, lon0 = 0;
  while (b.more()) {
    uint64_t k = b.varint();
    switch (k >> 3) {
      case 1: { Buf s = b.bytes(); while (s.more()) { uint64_t kk = s.varint(); if ((kk >> 3) == 1) st.push_back(s.sv()); else s.skip(kk & 7); } break; }
      case 2: groups.push_back(b.bytes()); break;
      case 17: gran = (int64_t)b.varint(); break;
      case 19: lat0 = (int64_t)b.varint(); break;
      case 20: lon0 = (int64_t)b.varint(); break;
      default: b.skip(k & 7);
    }
  }
  auto S = [&](uint64_t i) { return i < st.size() ? st[i] : std::string_view(); };
  auto packedTags = [&](Buf ks, Buf vs, Tags &t) { while (ks.more() && vs.more()) { auto a = S(ks.varint()); auto c = S(vs.varint()); t.kv.push_back({a, c}); } };
  for (Buf g : groups) while (g.more()) {
    uint64_t k = g.varint(); int f = k >> 3;
    if (f == 2 && h.node) {
      Buf d = g.bytes(), ids{}, la{}, lo{}, kv{};
      while (d.more()) { uint64_t kk = d.varint(); int ff = kk >> 3; if (ff == 1) ids = d.bytes(); else if (ff == 8) la = d.bytes(); else if (ff == 9) lo = d.bytes(); else if (ff == 10) kv = d.bytes(); else d.skip(kk & 7); }
      int64_t id = 0, x = 0, y = 0; Tags t;
      while (ids.more()) {
        id += ids.svarint(); y += la.svarint(); x += lo.svarint(); t.kv.clear();
        while (kv.more()) { uint64_t a = kv.varint(); if (!a) break; uint64_t c = kv.varint(); t.kv.push_back({S(a), S(c)}); }
        h.node(id, 1e-9 * (lat0 + gran * y), 1e-9 * (lon0 + gran * x), t);
      }
    } else if (f == 1 && h.node) {
      Buf d = g.bytes(), ks{}, vs{}; int64_t id = 0, x = 0, y = 0;
      while (d.more()) { uint64_t kk = d.varint(); int ff = kk >> 3; if (ff == 1) id = d.svarint(); else if (ff == 2) ks = d.bytes(); else if (ff == 3) vs = d.bytes(); else if (ff == 8) y = d.svarint(); else if (ff == 9) x = d.svarint(); else d.skip(kk & 7); }
      Tags t; packedTags(ks, vs, t); h.node(id, 1e-9 * (lat0 + gran * y), 1e-9 * (lon0 + gran * x), t);
    } else if (f == 3 && h.way) {
      Buf d = g.bytes(), ks{}, vs{}, rf{}; int64_t id = 0;
      while (d.more()) { uint64_t kk = d.varint(); int ff = kk >> 3; if (ff == 1) id = (int64_t)d.varint(); else if (ff == 2) ks = d.bytes(); else if (ff == 3) vs = d.bytes(); else if (ff == 8) rf = d.bytes(); else d.skip(kk & 7); }
      Tags t; packedTags(ks, vs, t); std::vector<int64_t> r; int64_t a = 0; while (rf.more()) r.push_back(a += rf.svarint());
      h.way(id, t, r);
    } else if (f == 4 && h.relation) {
      Buf d = g.bytes(), ks{}, vs{}, ro{}, me{}, ty{}; int64_t id = 0;
      while (d.more()) { uint64_t kk = d.varint(); int ff = kk >> 3; if (ff == 1) id = (int64_t)d.varint(); else if (ff == 2) ks = d.bytes(); else if (ff == 3) vs = d.bytes(); else if (ff == 8) ro = d.bytes(); else if (ff == 9) me = d.bytes(); else if (ff == 10) ty = d.bytes(); else d.skip(kk & 7); }
      Tags t; packedTags(ks, vs, t); std::vector<Member> m; int64_t a = 0;
      while (me.more() && ro.more() && ty.more()) { a += me.svarint(); auto role = S(ro.varint()); int tt = (int)ty.varint(); m.push_back({"nwr"[tt < 3 ? tt : 0], a, role}); }
      h.relation(id, t, m);
    } else g.skip(k & 7);
  }
}

inline void read(const std::string &path, Handler h) {
  FILE *f = fopen(path.c_str(), "rb"); if (!f) throw std::runtime_error("cannot open " + path);
  std::vector<uint8_t> in, out; uint8_t l[4];
  while (fread(l, 1, 4, f) == 4) {
    uint32_t n = (l[0] << 24) | (l[1] << 16) | (l[2] << 8) | l[3];
    if (n > 65536) throw std::runtime_error("bad blob header");
    in.resize(n); if (fread(in.data(), 1, n, f) != n) break;
    Buf b{in.data(), in.data() + n}; std::string type; uint64_t size = 0;
    while (b.more()) { uint64_t k = b.varint(); if ((k >> 3) == 1) type = std::string(b.sv()); else if ((k >> 3) == 3) size = b.varint(); else b.skip(k & 7); }
    if (size > (64u << 20)) throw std::runtime_error("bad blob size");
    in.resize(size); if (fread(in.data(), 1, size, f) != size) break;
    if (type != "OSMData") continue;
    Buf c{in.data(), in.data() + size}; Buf raw{nullptr, nullptr}, z{nullptr, nullptr}; uint64_t rs = 0;
    while (c.more()) { uint64_t k = c.varint(); if ((k >> 3) == 1) raw = c.bytes(); else if ((k >> 3) == 2) rs = c.varint(); else if ((k >> 3) == 3) z = c.bytes(); else c.skip(k & 7); }
    if (z.p) {
      if (rs > (64u << 20)) throw std::runtime_error("bad raw size");
      out.resize(rs); uLongf dl = rs; if (uncompress(out.data(), &dl, z.p, z.e - z.p) != Z_OK) throw std::runtime_error("inflate failed");
      raw = {out.data(), out.data() + dl};
    }
    if (!raw.p) throw std::runtime_error("unsupported blob compression");
    block(raw, h);
  }
  fclose(f);
}
}  // namespace pbf
