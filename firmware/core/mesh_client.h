// Talks to the Heltec V4 (stock Meshtastic) over UART, using its documented client protocol:
// 0x94 0xC3, 16-bit length, then a ToRadio / FromRadio protobuf. Written from the published field numbers.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <string>
#include <vector>
namespace nomad {
class PbOut { public: std::string b; void vi(uint64_t v) { while (v > 127) b += char(v | 128), v >>= 7; b += char(v); } void u(int f, uint64_t v) { vi(f << 3); vi(v); } void f32(int f, uint32_t v) { vi(f << 3 | 5); b.append((char *)&v, 4); } void s(int f, const std::string &v) { vi(f << 3 | 2); vi(v.size()); b += v; } };
class PbIn { public: const uint8_t *p, *e; int field = 0, wire = 0; uint64_t val = 0; const uint8_t *d = nullptr; size_t n = 0;
  PbIn(const void *a, size_t len) : p((const uint8_t *)a), e(p + len) {}
  uint64_t vi() { uint64_t v = 0; int s = 0; while (p < e && s < 64) { uint8_t c = *p++; v |= uint64_t(c & 127) << s; if (!(c & 128)) return v; s += 7; } return v; }
  bool next() { if (p >= e) return false; uint64_t k = vi(); field = k >> 3; wire = k & 7; val = 0; if (wire == 0) val = vi(); else if (wire == 5) { if (e - p < 4) return false; uint32_t x; memcpy(&x, p, 4); val = x; p += 4; } else if (wire == 1) { if (e - p < 8) return false; memcpy(&val, p, 8); p += 8; } else if (wire == 2) { n = vi(); if (n > size_t(e - p)) return false; d = p; p += n; } else return false; return true; }
  std::string str() const { return std::string((const char *)d, n); } float f() const { uint32_t x = val; float r; memcpy(&r, &x, 4); return r; } PbIn sub() const { return PbIn(d, n); } };

struct MeshNode { uint32_t num = 0; std::string longName, shortName; bool hasPos = false; double lat = 0, lon = 0; float snr = 0, battV = 0; int battery = -1, hops = -1; uint32_t heard = 0;
  std::string key;                                      // their public key
  uint32_t sharedUntil = 0, sharedAt = 0;               // this friend shares their position with you alone (friends.h)
};
struct MeshMsg { uint32_t from = 0, to = 0, id = 0, time = 0; int channel = 0; std::string text; enum S : uint8_t { IN, SENDING, SENT, DELIVERED, FAILED } state = IN; bool unread = false; };
constexpr uint32_t BROADCAST = 0xFFFFFFFFu;

class MeshClient {
 public:
  std::function<void(const uint8_t *, size_t)> write; std::function<uint32_t()> rnd; std::function<void(const MeshMsg &)> onMessage; std::function<void(uint32_t, const std::string &)> onPrivate;
  uint32_t me = 0; bool synced = false; std::vector<MeshNode> nodes; std::deque<MeshMsg> msgs; std::string channelName[8]; bool channelOn[8] = {}, channelMuted[8] = {}; uint32_t restarts = 0, syncs = 0; uint32_t badFrames = 0, lastRx = 0;
  // For RadioConfig: settings as the radio sent them (field of FromRadio, bytes), answers to admin messages, and refusals.
  std::function<void(int, const std::string &)> onSettings; std::function<void(const std::string &)> onAdmin; std::function<void(uint32_t, int)> onRefused;
  std::function<void(uint32_t, const std::string &)> onFriend;                         // kind 257, and only when it was locked for this radio
  std::function<void(uint32_t, int, bool)> onAnswer;                                   // to a message of ours: which, 0 or the error, and whether it came from the other radio
  void connect() { synced = false; cfg_ = rnd() | 1; PbOut o; o.u(3, cfg_); send(o); }
  void heartbeat() { PbOut o; o.s(7, ""); send(o); }                       // keeps the radio's serial session open; call every 5 min
  uint32_t sendText(const std::string &t, uint32_t to, int ch, uint32_t now) { uint32_t id = packet(1, t.substr(0, 200), to, ch, true); MeshMsg m; m.from = me; m.to = to; m.id = id; m.time = now; m.channel = ch; m.text = t.substr(0, 200); m.state = MeshMsg::SENDING; push(m); return id; }
  uint32_t sendPrivate(const std::string &d, uint32_t to) { return packet(256, d, to, 0, true); }
  // Locked for one person. The radio sends it that way or not at all, and only when this is still the person's key.
  uint32_t sendLocked(int port, const std::string &d, uint32_t to, const std::string &key) {
    uint32_t id = rnd();
    id = id ? id : 1;
    PbOut data, m, t;
    data.u(1, port);
    data.s(2, d);
    m.f32(2, to);
    m.s(4, data.b);
    m.f32(6, id);
    m.u(10, 1);
    m.s(16, key);
    m.u(17, 1);
    t.s(1, m.b);
    send(t);
    return id;
  }
  // The phone's GPS becomes the radio's position; the radio then shares it on its own schedule and precision.
  void sharePosition(double lat, double lon, int alt, uint32_t utc) { if (!me) return; PbOut p; p.f32(1, uint32_t(int32_t(lat * 1e7))); p.f32(2, uint32_t(int32_t(lon * 1e7))); p.u(3, uint64_t(int64_t(alt))); if (utc) p.f32(4, utc); packet(3, p.b, me, 0, false); }
  MeshNode *node(uint32_t n) { for (auto &x : nodes) if (x.num == n) return &x; return nullptr; }
  std::string nameOf(uint32_t n) { MeshNode *x = node(n); if (x && !x->longName.empty()) return x->longName; char b[12]; snprintf(b, 12, "!%08x", (unsigned)n); return b; }
  int unread() const { int k = 0; for (auto &m : msgs) k += m.unread; return k; }
  void feed(const uint8_t *d, size_t n, uint32_t now) { now_ = now; while (n--) { uint8_t c = *d++;
      if (st_ == 0) st_ = c == 0x94; else if (st_ == 1) st_ = c == 0xC3 ? 2 : c == 0x94; else if (st_ == 2) { len_ = c << 8; st_ = 3; } else if (st_ == 3) { len_ |= c; buf_.clear(); st_ = len_ > 512 ? (badFrames++, 0) : len_ ? 4 : 0; } else { buf_.push_back(c); if (buf_.size() == len_) { st_ = 0; from(PbIn(buf_.data(), len_)); } } } }
 private:
  friend class RadioConfig;                                                // the only one that may change the radio's settings
  uint32_t sendAdmin(const std::string &d) { uint32_t id = rnd(); if (!id) id = 1; PbOut p; p.u(1, 6); p.s(2, d); p.u(3, 1); PbOut m; m.f32(2, me); m.s(4, p.b); m.f32(6, id); m.u(10, 1); PbOut t; t.s(1, m.b); send(t); return id; }
  uint32_t cfg_ = 0, now_ = 0; int st_ = 0; size_t len_ = 0; std::vector<uint8_t> buf_;
  void send(const PbOut &o) { std::string f; f += char(0x94); f += char(0xC3); f += char(o.b.size() >> 8); f += char(o.b.size()); f += o.b; write((const uint8_t *)f.data(), f.size()); }
  uint32_t packet(int port, const std::string &payload, uint32_t to, int ch, bool ack) { uint32_t id = rnd(); if (!id) id = 1; PbOut d; d.u(1, port); d.s(2, payload); PbOut m; m.f32(2, to); if (ch) m.u(3, ch); m.s(4, d.b); m.f32(6, id); if (ack) m.u(10, 1); PbOut t; t.s(1, m.b); send(t); return id; }
  void push(const MeshMsg &m) { msgs.push_back(m); if (msgs.size() > 300) msgs.pop_front(); if (onMessage) onMessage(msgs.back()); }
  MeshNode &need(uint32_t n) { MeshNode *x = node(n); if (x) return *x; nodes.push_back({}); nodes.back().num = n; return nodes.back(); }
  void user(PbIn u, MeshNode &n) { while (u.next()) { if (u.field == 2) n.longName = u.str(); else if (u.field == 3) n.shortName = u.str(); else if (u.field == 8 && u.wire == 2) n.key = u.str(); } }
  void pos(PbIn p, MeshNode &n) { if (n.sharedUntil) return; double la = 0, lo = 0; bool a = false, b = false; while (p.next()) { if (p.field == 1) la = int32_t(p.val) * 1e-7, a = true; else if (p.field == 2) lo = int32_t(p.val) * 1e-7, b = true; } if (a && b && (la || lo)) n.lat = la, n.lon = lo, n.hasPos = true; }
  void metrics(PbIn m, MeshNode &n) { while (m.next()) { if (m.field == 1) n.battery = m.val; else if (m.field == 2) n.battV = m.f(); } }
  void from(PbIn r) { lastRx = now_; while (r.next()) switch (r.field) {
        case 2: rx(r.sub()); break;
        case 3: { PbIn i = r.sub(); while (i.next()) if (i.field == 1) me = i.val; break; }
        case 4: { PbIn i = r.sub(), j = i; uint32_t num = 0; while (j.next()) if (j.field == 1) num = j.val; if (!num) break; MeshNode &n = need(num); while (i.next()) { if (i.field == 2) { user(i.sub(), n); if (num == me && onSettings) onSettings(4, i.str()); } else if (i.field == 3) pos(i.sub(), n); else if (i.field == 4) n.snr = i.f(); else if (i.field == 5) n.heard = i.val; else if (i.field == 6) metrics(i.sub(), n); else if (i.field == 9) n.hops = i.val; } break; }
        case 7: if (r.val == cfg_) synced = true, syncs++; break;
        case 8: restarts++; connect(); break;                                        // the radio restarted: ask for everything again
        case 5: case 9: case 13: if (onSettings) onSettings(r.field, r.str()); break;
        case 10: { if (onSettings) onSettings(10, r.str()); PbIn i = r.sub(); int idx = 0; std::string nm; bool on = false, mute = false; while (i.next()) { if (i.field == 1) idx = i.val; else if (i.field == 2) { PbIn s = i.sub(); while (s.next()) { if (s.field == 3) nm = s.str(); else if (s.field == 7) { PbIn q = s.sub(); while (q.next()) if (q.field == 2) mute = q.val; } } } else if (i.field == 3) on = i.val; } if (idx >= 0 && idx < 8) channelOn[idx] = on, channelMuted[idx] = mute, channelName[idx] = !on ? "" : nm.empty() ? "Primary" : nm; break; }
      } }
  void rx(PbIn m) {
    uint32_t fr = 0, to = 0, id = 0, t = 0, req = 0; int ch = 0, port = 0, hs = -1, hl = 0; float snr = 0; bool locked = false, bridge = false; std::string pay; while (m.next()) switch (m.field) { case 14: bridge = m.val; break; case 17: locked = m.val; break; case 1: fr = m.val; break; case 2: to = m.val; break; case 3: ch = m.val; break; case 6: id = m.val; break; case 7: t = m.val; break; case 8: snr = m.f(); break; case 9: hl = m.val; break; case 15: hs = m.val; break; case 4: { PbIn d = m.sub(); while (d.next()) { if (d.field == 1) port = d.val; else if (d.field == 2) pay = d.str(); else if (d.field == 6) req = d.val; } } }
    if (fr && fr != me) { MeshNode &n = need(fr); n.heard = t ? t : now_; if (snr) n.snr = snr; if (hs >= 0) n.hops = hs - hl; }
    PbIn p(pay.data(), pay.size()); if (port == 1) { for (auto &x : msgs) if (x.id == id && x.from == fr) return; MeshMsg x; x.from = fr; x.to = to; x.id = id; x.time = t ? t : now_; x.channel = ch; x.text = pay; x.unread = true; push(x); }
    else if (port == 3) pos(p, need(fr)); else if (port == 4) user(p, need(fr)); else if (port == 67) { while (p.next()) if (p.field == 2 && p.wire == 2) metrics(p.sub(), need(fr)); } else if (port == 6 && (fr == me || !fr)) { if (onAdmin) onAdmin(pay); } else if (port == 256) { if (onPrivate) onPrivate(fr, pay); }
    else if (port == 257) {                             // not from an internet bridge: there the server could claim that a message was locked
      if (fr && to == me && locked && !bridge && onFriend) {
        onFriend(fr, pay);
      }
    }
    else if (port == 5 && req) { int err = 0; while (p.next()) if (p.field == 3) err = p.val; if (err && onRefused) onRefused(req, err); if (onAnswer) onAnswer(req, err, fr && fr != me); for (auto &x : msgs) if (x.id == req && x.from == me) x.state = err ? MeshMsg::FAILED : (fr == me || x.to == BROADCAST) ? MeshMsg::SENT : MeshMsg::DELIVERED; } }
};
}  // namespace nomad
