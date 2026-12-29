// Sharing the position with chosen people. Each one gets messages of their own, which only their radio can open.
// The mesh radio never locks its normal position messages for one person (Router.cpp leaves them out), so NOMAD sends its own kind, 257. ATLAS uses 256.
// Checked in the radio's source, 2.7.26: a message marked pki_encrypted is locked for that person or not sent at all, and it is refused when the person's key is not the one NOMAD names.
#pragma once
#include <algorithm>
#include <cmath>
#include "mesh_client.h"
namespace nomad {
constexpr uint32_t FOR_EVER = 0xFFFFFFFFu, TIME_KNOWN = 1700000000u;

struct Friend {
  uint32_t num = 0;
  uint32_t until = 0;                                   // seconds since 1970, or FOR_EVER. 0: stopped, and their NOMAD is still to be told
  std::string key;                                      // their public key when sharing began
  // What follows is not kept when NOMAD is switched off.
  uint32_t id = 0, sentMs = 0, tries = 0;               // the last message
  uint32_t arrived = 0, seen = 0;                       // when their radio got one, and when their NOMAD said so
  int error = 0;
  double lat = 0, lon = 0;
};

class Friends {
 public:
  enum Kind { HERE = 1, STOPPED = 2, GOT_IT = 3 };
  static constexpr size_t MOST = 8;
  std::vector<Friend> list;
  std::function<void()> onChange;                       // keep dump()
  std::function<void(const std::string &)> say;
  bool news = false;                                    // something on the screen changed

  explicit Friends(MeshClient &m) : mesh_(m) {
    mesh_.onFriend = [this](uint32_t from, const std::string &d) { receive(from, d); };
    mesh_.onAnswer = [this](uint32_t id, int error, bool theirs) { answer(id, error, theirs); };
  }
  Friend *find(uint32_t num) {
    for (auto &f : list) {
      if (f.num == num) {
        return &f;
      }
    }
    return nullptr;
  }
  int sharing() const {
    return std::count_if(list.begin(), list.end(), [](const Friend &f) { return f.until != 0; });
  }
  // Returns why not, or nullptr.
  const char *start(uint32_t num, uint32_t until) {
    const MeshNode *n = mesh_.node(num);
    if (!n || n->key.size() != 32) {
      return "Your radio doesn't have this person's key yet";
    }
    Friend *f = find(num);
    if (!f) {
      if (sharing() >= int(MOST)) {
        return "Eight friends are the most";
      }
      list.push_back({});
      f = &list.back();
    }
    *f = {};
    f->num = num;
    f->until = until;
    f->key = n->key;
    changed();
    return nullptr;
  }
  void stop(uint32_t num) {
    if (Friend *f = find(num)) {
      f->until = 0;
      f->tries = 0;
      f->id = 0;
      changed();
    }
  }
  void stopAll() {
    for (auto &f : list) {
      if (f.until) {
        stop(f.num);
      }
    }
  }

  // Call often. now: seconds since 1970, or 0 when the time is not known.
  void tick(uint32_t ms, uint32_t now, bool fixOk, double lat, double lon, bool radioOk) {
    ms_ = ms;
    now_ = now;
    if (now < TIME_KNOWN) {
      return;                                           // without the time, a share for an hour could last longer
    }
    const size_t before = list.size();
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Friend &f) { return (f.until && f.until != FOR_EVER && now >= f.until) || (!f.until && f.tries > 12); }), list.end());
    if (list.size() != before) {
      changed();                                        // their NOMAD knows the end too, and removes the pin by itself
    }
    for (auto &n : mesh_.nodes) {
      if (n.sharedUntil && n.sharedUntil != FOR_EVER && now >= n.sharedUntil) {
        forget(n);
      }
    }
    if (!radioOk || (sentAny_ && ms - sentMs_ < 5000)) {
      return;                                           // one message at a time, to leave the air to others
    }
    for (auto &f : list) {
      if (f.until ? fixOk && due(f, lat, lon) : !f.tries || ms - f.sentMs > 60000u << std::min<uint32_t>(f.tries, 6)) {
        if (f.until) {
          f.lat = lat;
          f.lon = lon;
        }
        f.id = send(f.until ? HERE : STOPPED, f.num, f.key, &f);
        f.sentMs = ms;
        f.tries++;
        return;
      }
    }
  }

  std::string dump() const {
    std::string o;
    for (auto &f : list) {
      char b[32];
      snprintf(b, 32, "%08x %08x ", unsigned(f.num), unsigned(f.until));
      o += b;
      for (unsigned char c : f.key) {
        snprintf(b, 32, "%02x", c);
        o += b;
      }
      o += "\n";
    }
    return o;
  }
  void load(const std::string &s) {
    list.clear();
    for (size_t at = 0; at + 82 < s.size() + 1 && list.size() < 2 * MOST; at = s.find('\n', at) + 1) {
      unsigned num = 0, until = 0;
      char hex[65] = "";
      if (sscanf(s.c_str() + at, "%8x %8x %64[0-9a-f]", &num, &until, hex) == 3 && strlen(hex) == 64 && num) {
        Friend f;
        f.num = num;
        f.until = until;
        for (int i = 0; i < 64; i += 2) {
          f.key += char(strtoul(std::string(hex + i, 2).c_str(), nullptr, 16));
        }
        list.push_back(f);
      }
      if (s.find('\n', at) == std::string::npos) {
        break;
      }
    }
  }

 private:
  MeshClient &mesh_;
  uint32_t ms_ = 0, now_ = 0, sentMs_ = 0;
  bool sentAny_ = false;
  std::vector<std::pair<uint32_t, uint32_t>> thanked_;  // who got an answer, and when

  void changed() {
    news = true;
    if (onChange) {
      onChange();
    }
  }
  // Every quarter of an hour, and after 100 meters, but not within two minutes.
  bool due(const Friend &f, double lat, double lon) const {
    const uint32_t gone = ms_ - f.sentMs;
    const double dy = (lat - f.lat) * 111320, dx = (lon - f.lon) * 111320 * cos(lat * M_PI / 180);
    return !f.tries || gone >= 900000 || (gone >= 120000 && dx * dx + dy * dy > 100. * 100);
  }
  uint32_t send(Kind kind, uint32_t to, const std::string &key, const Friend *f) {
    PbOut o;
    o.u(1, kind);
    if (kind == HERE) {
      PbOut p;                                          // Meshtastic's own position message
      p.f32(1, uint32_t(int32_t(lround(f->lat * 1e7))));
      p.f32(2, uint32_t(int32_t(lround(f->lon * 1e7))));
      p.f32(4, now_);
      o.s(2, p.b);
      o.f32(3, f->until);
      o.u(5, !f->seen);                                 // please answer: is there a NOMAD?
    }
    o.f32(4, now_);
    sentMs_ = ms_;
    sentAny_ = true;
    return mesh_.sendLocked(257, o.b, to, key);
  }
  void forget(MeshNode &n) {
    n.sharedUntil = 0;
    n.hasPos = false;
    news = true;
  }
  void answer(uint32_t id, int error, bool theirs) {
    for (size_t i = 0; i < list.size(); i++) {
      Friend &f = list[i];
      if (!f.id || f.id != id) {
        continue;
      }
      f.error = error;
      news = true;
      if (!error && theirs) {
        f.arrived = now_;
        if (!f.until) {                                 // they know that it ended
          list.erase(list.begin() + i);
          changed();
        }
      }
      return;
    }
  }
  // Only called for messages that were locked for this radio, by the person they claim to be from (mesh_client.h).
  void receive(uint32_t from, const std::string &d) {
    uint32_t kind = 0, until = 0, time = 0;
    bool ask = false, hasLat = false, hasLon = false;
    double lat = 0, lon = 0;
    PbIn p(d.data(), d.size());
    while (p.next()) {
      if (p.field == 1 && p.wire == 0) {
        kind = p.val;
      } else if (p.field == 3 && p.wire == 5) {
        until = p.val;
      } else if (p.field == 4 && p.wire == 5) {
        time = p.val;
      } else if (p.field == 5 && p.wire == 0) {
        ask = p.val;
      } else if (p.field == 2 && p.wire == 2) {
        PbIn q = p.sub();
        while (q.next()) {
          if (q.field == 1 && q.wire == 5) {
            lat = int32_t(q.val) * 1e-7;
            hasLat = true;
          } else if (q.field == 2 && q.wire == 5) {
            lon = int32_t(q.val) * 1e-7;
            hasLon = true;
          }
        }
      }
    }
    MeshNode *n = mesh_.node(from);
    if (!n || from == mesh_.me || now_ < TIME_KNOWN || time > now_ + 600 || time + 86400 < now_) {
      return;
    }
    if (kind == GOT_IT) {
      Friend *f = find(from);
      if (f && f->until) {
        f->seen = now_;
        f->error = 0;
        news = true;
      }
      return;
    }
    if (time <= n->sharedAt) {
      return;                                           // an old message, sent again by somebody else
    }
    // ponytail: sharedAt is forgotten at a restart, so a message up to a day old could then be played back once. Keep it with the messages if that ever matters.
    if (kind == HERE && hasLat && hasLon && fabs(lat) <= 90 && fabs(lon) <= 180 && until > now_) {
      if (!n->sharedUntil && say) {
        say(mesh_.nameOf(from) + " shares their location");
      }
      n->sharedAt = time;
      n->sharedUntil = until;
      n->lat = lat;
      n->lon = lon;
      n->hasPos = true;
      news = true;
      if (ask) {
        thank(*n);
      }
    } else if (kind == STOPPED) {
      if (n->sharedUntil) {
        if (say) {
          say(mesh_.nameOf(from) + " stopped sharing");
        }
        forget(*n);
      }
      n->sharedAt = time;
    }
  }
  void thank(const MeshNode &n) {                       // at most once a minute for each person
    for (auto &t : thanked_) {
      if (t.first == n.num) {
        if (ms_ - t.second >= 60000) {
          t.second = ms_;
          send(GOT_IT, n.num, n.key, nullptr);
        }
        return;
      }
    }
    if (thanked_.size() >= 32) {
      thanked_.erase(thanked_.begin());
    }
    thanked_.push_back({n.num, ms_});
    send(GOT_IT, n.num, n.key, nullptr);
  }
};
}  // namespace nomad
