// Two NOMADs, each with a radio that follows Meshtastic's rules (Router.cpp, 2.7.26). Only the chosen friend may ever get the position.
#include <cstdio>
#include <map>
#include "../firmware/core/friends.h"
#include "check.h"
using namespace nomad;

static uint32_t utc = 1800000000, ms = 1000;
struct Phone {
  MeshClient mesh;
  Friends friends{mesh};
  uint32_t num;
  std::string key;
  uint32_t seed;
  double lat = 38.9, lon = -77.0;
  bool fix = true, radio = true;
  int saved = 0;
  std::string told, disk;
  std::vector<std::string> air;                         // what the radio was given: ToRadio.packet
  Phone(uint32_t n) : num(n), key(32, char(n)), seed(n) {
    mesh.me = n;
    mesh.rnd = [this] { return seed = seed * 1103515245 + 12345; };
    mesh.write = [this](const uint8_t *d, size_t len) {
      PbIn t(d + 4, len - 4);
      while (t.next()) {
        if (t.field == 1) {
          air.push_back(t.str());
        }
      }
    };
    friends.onChange = [this] {
      saved++;
      disk = friends.dump();
    };
    friends.say = [this](const std::string &s) { told = s; };
  }
  void feed(const PbOut &fromRadio) {
    std::string f = {char(0x94), char(0xC3), char(fromRadio.b.size() >> 8), char(fromRadio.b.size())};
    f += fromRadio.b;
    mesh.feed((const uint8_t *)f.data(), f.size(), utc);
  }
  void meet(const Phone &p, bool withKey = true) {      // NodeInfo from the radio's list
    PbOut u, n, r;
    u.s(2, "Phone " + std::to_string(p.num));
    if (withKey) {
      u.s(8, p.key);
    }
    n.u(1, p.num);
    n.s(2, u.b);
    r.s(4, n.b);
    feed(r);
  }
  void tick() { friends.tick(ms, utc, fix, lat, lon, radio); }
};
struct Packet { uint32_t to = 0, id = 0; int port = 0; bool locked = false; std::string key, payload; };
static Packet read(const std::string &s) {
  Packet p;
  PbIn m(s.data(), s.size());
  while (m.next()) {
    if (m.field == 2) {
      p.to = m.val;
    } else if (m.field == 6) {
      p.id = m.val;
    } else if (m.field == 16) {
      p.key = m.str();
    } else if (m.field == 17) {
      p.locked = m.val;
    } else if (m.field == 4) {
      PbIn d = m.sub();
      while (d.next()) {
        if (d.field == 1) {
          p.port = d.val;
        } else if (d.field == 2) {
          p.payload = d.str();
        }
      }
    }
  }
  return p;
}
static void deliver(Phone &to, uint32_t from, const Packet &p, bool locked, bool bridge = false) {
  PbOut d, m, r;
  d.u(1, p.port);
  d.s(2, p.payload);
  m.f32(1, from);
  m.f32(2, p.to);
  m.s(4, d.b);
  m.f32(6, p.id);
  if (bridge) {
    m.u(14, 1);
  }
  if (locked) {
    m.u(17, 1);
  }
  r.s(2, m.b);
  to.feed(r);
}
static void answer(Phone &to, uint32_t from, uint32_t id, int error) {
  PbOut e, d, m, r;
  e.u(3, error);
  d.u(1, 5);
  d.s(2, e.b);
  d.f32(6, id);
  m.f32(1, from);
  m.f32(2, to.num);
  m.s(4, d.b);
  r.s(2, m.b);
  to.feed(r);
}
static std::map<uint32_t, Phone *> all;
static int openOnes = 0, toStrangers = 0, packets = 0;
static bool reach = true;
// The radios: what was sent is carried to its receiver, and answered.
static void carry() {
  for (bool more = true; more;) {
    more = false;
    for (auto &one : all) {
      Phone &from = *one.second;
      auto air = from.air;
      from.air.clear();
      for (auto &s : air) {
        Packet p = read(s);
        packets++;
        more = true;
        openOnes += !p.locked || p.key.size() != 32 || p.port != 257;
        Phone *to = all.count(p.to) ? all[p.to] : nullptr;
        if (!to) {
          toStrangers++;
          continue;
        }
        if (p.key != to->key) {
          answer(from, from.num, p.id, 34);             // the radio refuses
          continue;
        }
        if (!reach) {
          answer(from, from.num, p.id, 5);
          continue;
        }
        deliver(*to, from.num, p, true);
        answer(from, to->num, p.id, 0);
      }
    }
  }
}
static void run(int seconds) {
  for (int i = 0; i < seconds; i++) {
    ms += 1000;
    utc++;
    for (auto &p : all) {
      p.second->tick();
    }
    carry();
  }
}

int main() {
  Phone a(11), b(22), c(33);
  all = {{11, &a}, {22, &b}, {33, &c}};
  for (Phone *x : {&a, &b, &c}) {
    for (Phone *y : {&a, &b, &c}) {
      if (x != y) {
        x->meet(*y);
      }
    }
  }
  auto sees = [](Phone &x, Phone &y) {
    MeshNode *n = x.mesh.node(y.num);
    return n && n->hasPos && n->sharedUntil && fabs(n->lat - y.lat) < 1e-6 && fabs(n->lon - y.lon) < 1e-6;
  };

  ok(!a.friends.start(22, FOR_EVER), "a friend is picked");
  run(8);
  ok(sees(b, a) && !c.mesh.node(11)->hasPos, "only that friend gets the position");
  ok(b.told == "Phone 11 shares their location", "and is told so");
  Friend *f = a.friends.find(22);
  ok(f && f->arrived && f->seen, "it is known that it arrived, and that a NOMAD read it");
  packets = 0;
  run(600);
  ok(packets == 0, "standing still: nothing for a quarter of an hour");
  run(400);
  ok(packets == 1, "then one message, without asking for an answer again");
  a.lat += .01;
  packets = 0;
  run(130);
  ok(packets == 1 && sees(b, a), "a kilometer further: sent within two minutes");
  for (int i = 0; i < 600; i++) {
    a.lat += .0005;
    run(1);
  }
  ok(packets <= 6, "in a car: never more often than every two minutes");

  // The channel's position is less exact, and must not move a friend's pin.
  Packet open;
  open.port = 3;
  open.to = BROADCAST;
  PbOut coarse;
  coarse.f32(1, uint32_t(int32_t(385000000)));
  coarse.f32(2, uint32_t(int32_t(-775000000)));
  open.payload = coarse.b;
  const double was = b.mesh.node(11)->lat;
  deliver(b, 11, open, false);
  ok(b.mesh.node(11)->lat == was, "a channel's rough position doesn't replace a friend's");

  // Forged, open, old and broken messages
  auto here = [](double lat, uint32_t until, uint32_t time) {
    PbOut p, o;
    p.f32(1, uint32_t(int32_t(lat * 1e7)));
    p.f32(2, uint32_t(int32_t(-77e7)));
    o.u(1, Friends::HERE);
    o.s(2, p.b);
    o.f32(3, until);
    o.f32(4, time);
    o.u(5, 1);
    Packet k;
    k.port = 257;
    k.to = 33;
    k.id = 77;
    k.payload = o.b;
    return k;
  };
  c.told.clear();
  deliver(c, 22, here(40, FOR_EVER, utc), false);
  deliver(c, 22, here(40, FOR_EVER, utc), true, true);
  Packet other = here(40, FOR_EVER, utc);
  other.to = 11;
  deliver(c, 22, other, true);
  deliver(c, 22, here(40, FOR_EVER, utc - 90000), true);
  deliver(c, 22, here(40, FOR_EVER, utc + 3600), true);
  deliver(c, 22, here(120, FOR_EVER, utc), true);
  deliver(c, 22, here(40, utc - 5, utc), true);
  ok(!c.mesh.node(22)->hasPos && c.told.empty() && c.air.empty(), "not locked, from an internet bridge, for somebody else, too old, from the future, impossible, or already over: refused");
  bool alive = true;
  for (int i = 0; i < 20000; i++) {                     // anything at all
    Packet k = here(40, FOR_EVER, utc - 90000);
    k.payload.resize(c.mesh.rnd() % (k.payload.size() + 1));
    for (int j = 0; j < 3 && !k.payload.empty(); j++) {
      k.payload[c.mesh.rnd() % k.payload.size()] = char(c.mesh.rnd() >> 16);
    }
    deliver(c, 22, k, true);
    const MeshNode *n = c.mesh.node(22);
    alive &= !n->hasPos || (fabs(n->lat) <= 90 && fabs(n->lon) <= 180);
  }
  c.air.clear();
  ok(alive, "20,000 damaged messages do no harm");

  // Stopping
  Packet old = here(41, FOR_EVER, utc);
  old.to = 22;
  a.friends.stop(22);
  ok(a.friends.sharing() == 0, "stopped at once");
  a.lat += 1;
  run(8);
  ok(!b.mesh.node(11)->hasPos && b.told == "Phone 11 stopped sharing" && a.friends.list.empty(), "the friend's NOMAD removes the pin, and that is known");
  deliver(b, 11, old, true);
  ok(!b.mesh.node(11)->hasPos, "an old message, played back by a stranger, doesn't bring the pin back");
  deliver(b, 11, open, false);
  ok(b.mesh.node(11)->hasPos && !b.mesh.node(11)->sharedUntil, "what a channel shows is shown again");

  // Out of reach when it is stopped
  a.friends.start(33, FOR_EVER);
  run(8);
  reach = false;
  a.friends.stop(33);
  run(300);
  ok(c.mesh.node(11)->hasPos && a.friends.list.size() == 1, "out of reach: the pin is still there, and NOMAD knows it");
  reach = true;
  run(1200);
  ok(!c.mesh.node(11)->hasPos && a.friends.list.empty(), "back in reach: told after all");
  reach = false;
  a.friends.start(33, FOR_EVER);
  run(8);
  ok(a.friends.find(33)->error == 5 && !a.friends.find(33)->arrived, "out of reach is known");
  a.friends.stop(33);
  packets = 0;
  run(60000);
  ok(a.friends.list.empty() && packets <= 13, "it gives up after a day's part, instead of filling the air");
  reach = true;

  // Time limits
  a.friends.start(22, utc + 3600);
  run(3000);
  ok(sees(b, a), "for an hour: still there after 50 minutes");
  a.radio = false;                                      // even when nobody can be told
  run(700);
  ok(!b.mesh.node(11)->hasPos && a.friends.list.empty(), "over after an hour, on both sides, without a message");
  a.radio = true;

  // Restart
  a.friends.start(22, FOR_EVER);
  a.friends.start(33, utc + 500);
  Phone a2(11);
  a2.meet(b);
  a2.meet(c);
  a2.friends.load(a.disk);
  ok(a2.friends.list.size() == 2 && a2.friends.dump() == a.disk && a2.friends.find(22)->key == b.key, "friends survive a restart");
  a2.fix = false;
  const uint32_t t = utc;
  utc = 0;
  a2.friends.tick(ms, 0, true, 1, 1, true);
  utc = t;
  ok(a2.air.empty(), "nothing is sent before the time is known");
  all[11] = &a2;
  run(20);
  ok(a2.air.empty() && !b.mesh.node(11)->sharedUntil, "nor without GPS");
  a2.fix = true;
  run(20);
  ok(sees(b, a2) && sees(c, a2), "then it goes on, one friend after the other");
  Friends junk(a2.mesh);
  for (const char *s : {"", "\n", "zz", "0000000b 00000000 12\n", "ffffffff ffffffff ", "0000000b 00000000 zz\n\n\n"}) {
    junk.load(s);
    alive &= junk.list.empty();
  }
  ok(alive, "a damaged file is ignored");

  // Keys
  Phone d(44), e(55);
  d.meet(e, false);
  ok(d.friends.start(55, FOR_EVER) != nullptr && d.friends.start(66, FOR_EVER) != nullptr && d.friends.list.empty(), "without the friend's key nothing starts");
  all = {{11, &a}, {22, &b}};
  a.friends.list.clear();
  a.friends.start(22, FOR_EVER);
  b.key = std::string(32, 'x');                         // somebody else now has this number
  b.mesh.node(11)->hasPos = false;
  b.mesh.node(11)->sharedUntil = 0;
  run(8);
  ok(a.friends.find(22)->error == 34 && !b.mesh.node(11)->sharedUntil, "a changed key is noticed, and nothing is sent");
  for (uint32_t i = 100; i < 120; i++) {
    Phone x(i);
    a.meet(x);
    a.friends.start(i, FOR_EVER);
  }
  ok(a.friends.sharing() == int(Friends::MOST), "eight friends are the most");
  ok(openOnes == 0 && toStrangers == 0, "in all of this, not one message was open or went to anybody else");
  return bad != 0;
}
