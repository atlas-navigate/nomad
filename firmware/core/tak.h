// ATAK: people, positions and messages from a TAK Server, or from ATAK phones on the same Wi-Fi. Portable, no sockets here (tak_net.h has them).
// NOMAD sends plain XML (TAK protocol version 0), which every TAK program has to understand. It reads XML, and version 1 (protobuf) on the local network.
#pragma once
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include "guide.h"
#include "mesh_client.h"
#include "tak_xml.h"
#include "update.h"
namespace nomad {
constexpr const char *TAK_ALL = "All Chat Rooms";
constexpr int TAK_PORT = 4242;                          // where ATAK takes messages for one person

struct TakTeam {
  const char *name;
  uint32_t color;
};
constexpr TakTeam TAK_TEAMS[] = {                       // ATAK's own names and colors
    {"White", 0xFFFFFF}, {"Yellow", 0xFFFF00}, {"Orange", 0xFF7700}, {"Magenta", 0xFF00FF}, {"Red", 0xFF0000}, {"Maroon", 0x7F0000}, {"Purple", 0x7F007F},
    {"Dark Blue", 0x00007F}, {"Blue", 0x0000FF}, {"Cyan", 0x00FFFF}, {"Teal", 0x007F7F}, {"Green", 0x00FF00}, {"Dark Green", 0x007F00}, {"Brown", 0xA0714F},
};
constexpr const char *TAK_ROLES[] = {"Team Member", "Team Lead", "HQ", "Sniper", "Medic", "Forward Observer", "RTO", "K9"};
inline uint32_t takColor(const std::string &team) {
  for (auto &t : TAK_TEAMS) {
    if (!strcasecmp(team.c_str(), t.name)) {
      return t.color;
    }
  }
  return 0xFFFFFF;
}

// What is saved. It holds the private key for the TAK Server, so it is never shown or logged.
struct TakSetup {
  std::string uid, name, team = "Cyan", role = TAK_ROLES[0];
  bool share = true, wifi = false, server = false;
  std::string host, user, cert, key, ca;                // the sign-in to a TAK Server
  bool signedIn() const { return !cert.empty() && !key.empty() && !ca.empty(); }
  void signOut() {
    server = false;
    host.clear();
    user.clear();
    cert.clear();
    std::fill(key.begin(), key.end(), 0);
    key.clear();
    ca.clear();
  }
  std::string dump() const {
    auto on = [](bool b) { return b ? "1" : "0"; };
    return "{\"uid\":" + jsonStr(uid) + ",\"name\":" + jsonStr(name) + ",\"team\":" + jsonStr(team) + ",\"role\":" + jsonStr(role) + ",\"share\":" + on(share) + ",\"wifi\":" + on(wifi) + ",\"server\":" + on(server) +
           ",\"host\":" + jsonStr(host) + ",\"user\":" + jsonStr(user) + ",\"cert\":" + jsonStr(cert) + ",\"key\":" + jsonStr(key) + ",\"ca\":" + jsonStr(ca) + "}";
  }
  void load(const std::string &j) {
    if (jsonGet(j, "uid").empty()) {
      return;
    }
    uid = jsonGet(j, "uid");
    name = jsonGet(j, "name");
    team = jsonGet(j, "team");
    role = jsonGet(j, "role");
    share = jsonGet(j, "share") != "0";
    wifi = jsonGet(j, "wifi") == "1";
    server = jsonGet(j, "server") == "1";
    host = jsonGet(j, "host");
    user = jsonGet(j, "user");
    cert = jsonGet(j, "cert");
    key = jsonGet(j, "key");
    ca = jsonGet(j, "ca");
  }
};

struct TakNews {                                        // from the network task
  enum Server : uint8_t { OFF, NO_WIFI, CONNECTING, ONLINE, TROUBLE } server = OFF;
  enum Sign : uint8_t { NONE, WORKING, ASK, DONE, FAILED } sign = NONE;                  // the sign-in. ASK: is this the right server?
  bool wifi = false;                                    // listening on the local network
  std::string address, problem, print;                  // NOMAD's own address, what went wrong, the server's fingerprint
};
struct TakIn {
  std::string data, from;                               // from: an address on the local network, or empty for the server
};
struct TakOut {
  enum Way : uint8_t { SERVER, WIFI_ALL, WIFI_CHAT, WIFI_ONE } way = SERVER;
  std::string data, host;
  int port = 0;
  uint32_t id = 0;                                      // a message whose fate matters
};

struct TakPerson {
  uint32_t id = 0;                                      // NOMAD's own number for them
  std::string uid, name, team, role, alarm;
  bool hasPos = false, onServer = false;
  double lat = 0, lon = 0;
  float kmh = 0, course = -1;
  int battery = -1, port = TAK_PORT;
  std::string host;                                     // their address on the local network
  uint32_t heard = 0, until = 0;                        // utc. After `until` they are out of date
};

class Tak {
 public:
  TakSetup me;
  TakNews net;
  std::deque<TakPerson> people;
  std::deque<MeshMsg> msgs;                             // from and to are TakPerson ids; NOMAD itself is ME, everyone is BROADCAST
  static constexpr uint32_t ME = 0;
  std::function<void(const TakOut &)> send;
  std::function<uint32_t()> rnd;
  std::function<void(const MeshMsg &, bool alarm)> onMessage;
  int64_t strange = 0;                                  // what could not be read

  void begin() {                                        // after me.load()
    if (me.uid.empty()) {
      char b[32];
      snprintf(b, 32, "NOMAD-%08x%08x", unsigned(rnd()), unsigned(rnd()));
      me.uid = b;
    }
    if (me.name.empty()) {
      me.name = "NOMAD-" + me.uid.substr(me.uid.size() - 4);
    }
  }
  bool on() const { return me.wifi || me.server; }
  bool online() const { return net.server == TakNews::ONLINE; }
  bool reachable() const { return online() || net.wifi; }
  TakPerson *person(uint32_t id) {
    for (auto &p : people) {
      if (p.id == id) {
        return &p;
      }
    }
    return nullptr;
  }
  std::string nameOf(uint32_t id) {
    TakPerson *p = person(id);
    return p ? p->name : "Unknown";
  }
  bool fresh(const TakPerson &p, uint32_t now) const { return now <= p.until; }
  int unread() const {
    int n = 0;
    for (auto &m : msgs) {
      n += m.unread;
    }
    return n;
  }

  // ---------------------------------------------------------------- going out
  void tick(uint32_t ms, uint32_t now, const Fix &fix, int battery) {
    now_ = now;
    ms_ = ms;
    fix_ = fix;
    battery_ = battery;
    bool server = online(), moving = fix.valid && fix.kmh > 3;
    if (now && ((server && !wasOnline_) || (net.wifi && !wasWifi_) || told_ || ms - saidAt_ > (moving ? 15000u : 60000u))) {
      saidAt_ = ms;
      told_ = false;
      if (server) {
        send({TakOut::SERVER, presence("*:-1:stcp"), "", 0, 0});
      }
      if (net.wifi) {
        send({TakOut::WIFI_ALL, presence(net.address + ":" + std::to_string(TAK_PORT) + ":tcp"), "", 0, 0});
      }
    }
    if (now) {
      wasOnline_ = server;
      wasWifi_ = net.wifi;
    }
    while (!waiting_.empty() && ms - waiting_.front().second > 30000) {
      sent(waiting_.front().first, false);
    }
  }
  void changed() { told_ = true; }                      // name, team or sharing: tell the others now

  // Returns why not, or nothing.
  const char *sendText(std::string text, uint32_t to) {
    if (!reachable()) {
      return "Not connected to ATAK";
    }
    if (!now_) {
      return "NOMAD does not know the time yet";
    }
    TakPerson *p = to == BROADCAST ? nullptr : person(to);
    if (to != BROADCAST && !p) {
      return "This person is gone";
    }
    bool byServer = online() && (!p || p->onServer);
    if (p && !byServer && (p->host.empty() || !net.wifi)) {
      return "They can't be reached now";
    }
    text = text.substr(0, 1000);
    char id[40];
    snprintf(id, 40, "%08x-%08x-%08x", unsigned(rnd()), unsigned(rnd()), unsigned(rnd()));
    MeshMsg m;
    m.from = ME;
    m.to = to;
    m.id = hash(id);
    m.time = now_;
    m.text = text;
    m.state = MeshMsg::SENDING;
    keep(m);
    waiting_.push_back({m.id, ms_});
    if (byServer) {
      send({TakOut::SERVER, chat(text, id, p, true), "", 0, m.id});
    }
    if (!p && net.wifi) {
      send({TakOut::WIFI_CHAT, chat(text, id, nullptr, false), "", 0, byServer ? 0 : m.id});
    } else if (p && !byServer) {
      send({TakOut::WIFI_ONE, chat(text, id, p, false), p->host, p->port, m.id});
    }
    return nullptr;
  }
  void sent(uint32_t id, bool ok) {                     // from the network task
    for (size_t i = 0; i < waiting_.size(); i++) {
      if (waiting_[i].first == id) {
        waiting_.erase(waiting_.begin() + i);
        mark(id, ok ? MeshMsg::SENT : MeshMsg::FAILED);
        return;
      }
    }
  }

  // ---------------------------------------------------------------- coming in
  void hear(const TakIn &in) {
    Cot c;
    bool read = !in.data.empty() && uint8_t(in.data[0]) == 0xBF ? !in.from.empty() && fromProto(in.data, c) : fromXml(in.data, c);
    if (!read) {
      strange++;
      return;
    }
    if (c.type == "b-t-f-d" || c.type == "b-t-f-r") {   // delivered, read
      mark(hash(c.messageId.empty() ? c.uid : c.messageId), MeshMsg::DELIVERED);
    } else if (c.uid == me.uid || c.sender() == me.uid) {
      return;                                           // NOMAD hears itself on the local network
    } else if (c.type == "t-x-d-d") {                          // the server says that somebody left
      if (TakPerson *p = find(c.link)) {
        p->until = std::min(p->until, now_ ? now_ - 1 : 0);
        p->onServer = false;
      }
    } else if (!c.type.compare(0, 5, "b-t-f")) {
      heardChat(c, in);
    } else if (!c.type.compare(0, 3, "b-a") && c.emergency) {
      heardAlarm(c, in);
    } else if (!c.type.compare(0, 2, "a-") && !c.name.empty() && (!c.team.empty() || !c.endpoint.empty())) {
      if (TakPerson *p = meet(c.uid, c.name, in)) {
        place(*p, c);
        p->team = c.team.empty() ? p->team : c.team;
        p->role = c.role;
        p->battery = c.battery;
        p->until = now_ + c.lasts;
        size_t a = c.endpoint.find(':');
        int port = a == std::string::npos ? 0 : atoi(c.endpoint.c_str() + a + 1);
        if (!in.from.empty() && port > 0 && port < 65536) {
          p->port = port;                               // the address is the one it really came from, never the one it claims
        }
      }
    }
  }

  // ---------------------------------------------------------------- kept over a restart
  std::string dumpMsgs() {
    PbOut all;
    for (const MeshMsg &m : msgs) {
      uint32_t who = m.from != ME ? m.from : m.to;
      TakPerson *p = who == BROADCAST ? nullptr : person(who);
      PbOut o;
      o.u(1, m.from != ME);
      o.u(2, m.to == BROADCAST);
      o.s(3, p ? p->uid : "");
      o.s(4, p ? p->name : "");
      o.s(5, p ? p->team : "");
      o.u(6, m.id);
      o.u(7, m.time);
      o.u(8, m.state);
      o.u(9, m.unread);
      o.s(10, m.text);
      all.s(1, o.b);
    }
    return all.b;
  }
  void loadMsgs(const std::string &d) {
    PbIn all(d.data(), d.size());
    while (all.next() && all.wire == 2 && msgs.size() < 100) {
      PbIn in = all.sub();
      std::string text[11];
      uint64_t num[11] = {};
      while (in.next()) {
        if (in.field > 0 && in.field < 11) {
          if (in.wire == 2) {
            text[in.field] = in.str();
          } else {
            num[in.field] = in.val;
          }
        }
      }
      uint32_t who = BROADCAST;
      if (!text[3].empty()) {
        TakPerson *p = meet(text[3], text[4], {});
        if (!p) {
          continue;
        }
        p->team = text[5];
        who = p->id;
      } else if (num[1] || !num[2]) {
        continue;
      }
      MeshMsg m;
      m.from = num[1] ? who : ME;
      m.to = num[2] ? BROADCAST : num[1] ? ME : who;
      m.id = num[6];
      m.time = num[7];
      m.state = num[8] <= MeshMsg::FAILED ? MeshMsg::S(num[8]) : MeshMsg::IN;
      if (m.state == MeshMsg::SENDING) {
        m.state = MeshMsg::FAILED;
      }
      m.unread = num[9];
      m.text = clean(text[10], 1000);
      msgs.push_back(m);
    }
    for (auto &p : people) {
      p.onServer = false;
    }
  }

  static std::string when(uint32_t utc) {
    time_t t = utc;
    struct tm m;
    gmtime_r(&t, &m);
    char b[40];
    strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S.000Z", &m);
    return b;
  }

 private:
  struct Cot {                                          // what NOMAD needs from one event
    std::string uid, type, name, endpoint, team, role, link, room, roomId, messageId, senderName, text, alarm;
    std::vector<std::string> group;
    double lat = 0, lon = 0;
    float kmh = 0, course = -1;
    int battery = -1;
    uint32_t lasts = 300;
    bool chat = false, emergency = false, cancel = false;
    std::string sender() const { return !link.empty() ? link : !group.empty() ? group[0] : ""; }
  };
  uint32_t now_ = 0, ms_ = 0, saidAt_ = 0, nextId_ = 1;
  int battery_ = -1;
  Fix fix_;
  bool wasOnline_ = false, wasWifi_ = false, told_ = false;
  std::vector<std::pair<uint32_t, uint32_t>> waiting_;  // messages on their way: id, since when

  static uint32_t hash(const std::string &s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) {
      h = (h ^ c) * 16777619u;
    }
    return h;
  }
  static std::string clean(std::string s, size_t most) {
    s = s.substr(0, most);
    for (auto &c : s) {
      if (uint8_t(c) < 32 || c == 127) {
        c = ' ';
      }
    }
    size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
  }
  static int64_t seconds(const std::string &t) {        // "2026-12-25T17:19:31.072Z". Only good for the time between two of them
    int y, mo, d, h, mi, s;
    if (sscanf(t.c_str(), "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &s) != 6) {
      return 0;
    }
    y -= mo <= 2;
    int64_t days = int64_t(y) * 365 + y / 4 - y / 100 + y / 400 + (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d;
    return days * 86400 + h * 3600 + mi * 60 + s;
  }
  static void number(const std::string &t, double &v) {
    char *end;
    double x = strtod(t.c_str(), &end);
    if (end != t.c_str() && std::isfinite(x)) {
      v = x;
    }
  }
  static uint32_t lasting(int64_t start, int64_t stale) { return start && stale ? uint32_t(std::clamp<int64_t>(stale - start, 30, 3600)) : 300; }

  // ---- reading
  static void readDetail(XmlIn &x, Cot &c) {
    XmlTag t;
    while (x.next(t)) {
      if (t.name == "contact" && !t.closes) {
        c.name = c.name.empty() ? t.get("callsign") : c.name;
        c.endpoint = c.endpoint.empty() ? t.get("endpoint") : c.endpoint;
      } else if (t.name == "__group" && !t.closes) {
        c.team = t.get("name");
        c.role = t.get("role");
      } else if (t.name == "status" && t.has("battery")) {
        c.battery = std::clamp(atoi(t.get("battery").c_str()), 0, 100);
      } else if (t.name == "track" && !t.closes) {
        motion(c, t.get("speed"), t.get("course"));
      } else if ((t.name == "__chat" || t.name == "__chatreceipt") && !t.closes) {
        c.chat = true;
        c.room = t.get("chatroom");
        c.roomId = t.get("id");
        c.messageId = t.get("messageId");
        c.senderName = t.get("senderCallsign");
      } else if (t.name == "chatgrp" && !t.closes) {
        c.group.clear();
        for (auto &a : t.attrs) {
          if (!a.first.compare(0, 3, "uid")) {
            c.group.push_back(a.second);
          }
        }
      } else if (t.name == "link" && !t.closes && (c.link.empty() || t.get("relation") == "p-p")) {
        c.link = t.get("uid");
      } else if (t.name == "remarks" && t.closes) {
        c.text = x.before;
      } else if (t.name == "emergency") {
        if (!t.closes) {
          c.emergency = true;
          c.cancel = t.get("cancel") == "true";
          c.alarm = t.get("type");
        } else if (c.senderName.empty()) {
          c.senderName = x.before;
        }
      }
    }
  }
  static void motion(Cot &c, const std::string &speed, const std::string &course) {
    double v = 0, d = -1;
    number(speed, v);
    number(course, d);
    c.kmh = float(std::clamp(v, 0.0, 1000.0) * 3.6);
    c.course = d >= 0 && d <= 360 ? float(d) : -1;
  }
  static bool fromXml(const std::string &s, Cot &c) {
    XmlIn x(s);
    XmlTag t;
    while (x.next(t)) {
      if (t.closes) {
        continue;
      }
      if (t.name == "event") {
        c.uid = t.get("uid");
        c.type = t.get("type");
        c.lasts = lasting(seconds(t.get("start")), seconds(t.get("stale")));
      } else if (t.name == "point") {
        number(t.get("lat"), c.lat);
        number(t.get("lon"), c.lon);
      } else if (t.name == "detail" && !t.alone) {
        readDetail(x, c);
      }
    }
    return usable(c);
  }
  static bool fromProto(const std::string &s, Cot &c) { // the local network's frame: BF, version 1, BF, then a TakMessage
    if (s.size() < 4 || s[1] != 1 || uint8_t(s[2]) != 0xBF) {
      return false;
    }
    std::string xml;
    PbIn m(s.data() + 3, s.size() - 3);
    int64_t start = 0, stale = 0;
    auto real = [](uint64_t v) {
      double d;
      memcpy(&d, &v, 8);
      return std::isfinite(d) ? d : 0;
    };
    while (m.next()) {
      if (m.field != 2 || m.wire != 2) {
        continue;
      }
      PbIn e = m.sub();
      while (e.next()) {
        if (e.wire == 2 && e.field == 1) {
          c.type = e.str();
        } else if (e.wire == 2 && e.field == 5) {
          c.uid = e.str();
        } else if (e.wire == 0 && e.field == 7) {
          start = e.val / 1000;
        } else if (e.wire == 0 && e.field == 8) {
          stale = e.val / 1000;
        } else if (e.wire == 1 && e.field == 10) {
          c.lat = real(e.val);
        } else if (e.wire == 1 && e.field == 11) {
          c.lon = real(e.val);
        } else if (e.wire == 2 && e.field == 15) {
          PbIn d = e.sub();
          while (d.next()) {
            if (d.wire != 2) {
              continue;
            }
            if (d.field == 1) {
              xml = d.str();
              continue;
            }
            int part = d.field;
            PbIn f = d.sub();
            double speed = 0, course = -1;
            while (f.next()) {
              if (part == 2 && f.wire == 2) {
                (f.field == 1 ? c.endpoint : c.name) = f.str();
              } else if (part == 3 && f.wire == 2) {
                (f.field == 1 ? c.team : c.role) = f.str();
              } else if (part == 5 && f.wire == 0 && f.field == 1) {
                c.battery = int(std::min<uint64_t>(f.val, 100));
              } else if (part == 7 && f.wire == 1) {
                (f.field == 1 ? speed : course) = real(f.val);
              }
            }
            if (part == 7) {
              c.kmh = float(std::clamp(speed, 0.0, 1000.0) * 3.6);
              c.course = course >= 0 && course <= 360 ? float(course) : -1;
            }
          }
        }
      }
    }
    c.lasts = lasting(start, stale);
    XmlIn x(xml);
    readDetail(x, c);
    return usable(c);
  }
  static bool usable(Cot &c) {
    c.name = clean(c.name, 40);
    c.senderName = clean(c.senderName, 40);
    c.team = clean(c.team, 20);
    c.role = clean(c.role, 30);
    c.alarm = clean(c.alarm, 40);
    c.text = clean(c.text, 1000);
    return !c.uid.empty() && c.uid.size() <= 250 && !c.type.empty() && c.link.size() <= 250;
  }

  // ---- people
  TakPerson *find(const std::string &uid) {
    for (auto &p : people) {
      if (p.uid == uid) {
        return &p;
      }
    }
    return nullptr;
  }
  TakPerson *meet(const std::string &uid, const std::string &name, const TakIn &in) {
    if (uid.empty() || uid == me.uid || uid.size() > 250) {
      return nullptr;
    }
    TakPerson *p = find(uid);
    if (!p) {
      if (people.size() >= 200 && !forgetOne()) {
        return nullptr;
      }
      people.push_back({});
      p = &people.back();
      p->uid = uid;
      p->id = nextId_++;
      p->name = "Unknown";
    }
    if (!name.empty()) {
      p->name = clean(name, 40);
    }
    if (!in.data.empty()) {
      p->heard = now_;
      if (in.from.empty()) {
        p->onServer = true;
      } else {
        p->host = in.from;
      }
    }
    return p;
  }
  bool forgetOne() {                                    // the one not heard for longest, and without messages
    size_t worst = people.size();
    for (size_t i = 0; i < people.size(); i++) {
      bool talks = false;
      for (auto &m : msgs) {
        talks |= m.from == people[i].id || m.to == people[i].id;
      }
      if (!talks && (worst == people.size() || people[i].heard < people[worst].heard)) {
        worst = i;
      }
    }
    if (worst == people.size()) {
      return false;
    }
    people.erase(people.begin() + worst);
    return true;
  }
  static void place(TakPerson &p, const Cot &c) {
    bool good = std::fabs(c.lat) <= 90 && std::fabs(c.lon) <= 180 && (c.lat != 0 || c.lon != 0);                         // 0, 0 is how ATAK says "hidden"
    p.hasPos = good;
    p.lat = good ? c.lat : 0;
    p.lon = good ? c.lon : 0;
    p.kmh = c.kmh;
    p.course = c.course;
  }

  // ---- messages
  void keep(const MeshMsg &m) {
    msgs.push_back(m);
    if (msgs.size() > 100) {
      msgs.pop_front();
    }
  }
  void mark(uint32_t id, MeshMsg::S state) {
    for (auto &m : msgs) {
      if (m.id == id && m.from == ME && m.state != MeshMsg::DELIVERED) {
        m.state = state;
        if (onMessage) {
          onMessage(m, false);
        }
      }
    }
  }
  void arrived(TakPerson *p, uint32_t to, const std::string &text, uint32_t id, bool alarm) {
    MeshMsg m;
    m.from = p->id;
    m.to = to;
    m.id = id;
    m.time = now_;
    m.text = text;
    m.unread = true;
    keep(m);
    if (onMessage) {
      onMessage(m, alarm);
    }
  }
  void heardChat(const Cot &c, const TakIn &in) {
    std::string sender = c.sender();
    if (sender.empty() || c.text.empty()) {
      return;
    }
    bool mine = c.roomId == me.uid || (c.group.empty() && c.room == me.name) || (c.group.size() == 2 && c.group[1] == me.uid && c.roomId != TAK_ALL);
    bool all = !mine && (c.room == TAK_ALL || c.roomId == TAK_ALL || c.room == "All Streaming" || c.roomId == "All Streaming" || c.roomId == "Streaming");
    bool team = !mine && !all && !strcasecmp(c.room.c_str(), me.team.c_str());
    for (auto &g : c.group) {
      team |= !mine && !all && g == me.uid;
    }
    if (!mine && !all && !team) {
      return;                                           // a group NOMAD is not in
    }
    std::string mid = c.messageId.empty() ? c.uid : c.messageId;
    uint32_t id = hash(mid);
    TakPerson *p = meet(sender, c.senderName, in);
    if (!p) {
      return;
    }
    bool again = false;
    for (auto &m : msgs) {                              // the same message can come by the server and by Wi-Fi
      again |= m.id == id && m.from == p->id;
    }
    if (!again) {
      arrived(p, mine ? ME : BROADCAST, (team ? "To " + clean(c.room, 30) + ": " : "") + c.text, id, false);
    }
    if (mine && now_) {                                 // tell them it is here
      bool byServer = in.from.empty();
      send({byServer ? TakOut::SERVER : TakOut::WIFI_ONE, receipt(mid, *p, byServer), p->host, p->port, 0});
    }
  }
  void heardAlarm(const Cot &c, const TakIn &in) {
    std::string who = c.link, name = c.senderName;
    if (name.empty()) {
      name = c.name.substr(0, c.name.rfind("-Alert"));
    }
    if (who.empty()) {                                  // a cancel has no link: the event's own name begins with the person's
      for (auto &p : people) {
        if (!p.uid.empty() && !c.uid.compare(0, p.uid.size(), p.uid)) {
          who = p.uid;
        }
      }
    }
    TakPerson *p = meet(who, name, in);
    if (!p) {
      return;
    }
    if (c.cancel) {
      if (!p->alarm.empty()) {
        p->alarm.clear();
        arrived(p, BROADCAST, "The alert is over", hash(c.uid + "over" + std::to_string(now_)), false);
      }
      return;
    }
    std::string what = c.alarm.empty() ? "Alert" : c.alarm;
    if (c.lat != 0 || c.lon != 0) {
      place(*p, c);
      p->until = std::max(p->until, now_ + 300);
    }
    if (p->alarm != what) {                             // ATAK repeats it until it is cancelled
      p->alarm = what;
      arrived(p, BROADCAST, "EMERGENCY: " + what, hash(c.uid + what + std::to_string(now_)), true);
    }
  }

  // ---- writing
  std::string event(const std::string &uid, const char *type, const char *how, uint32_t lasts, const std::string &detail) const {
    char at[160] = "lat=\"0.0\" lon=\"0.0\" hae=\"9999999.0\" ce=\"9999999.0\" le=\"9999999.0\"";                                 // not known, or not shared
    if (me.share && fix_.valid) {
      snprintf(at, sizeof at, "lat=\"%.7f\" lon=\"%.7f\" hae=\"9999999.0\" ce=\"%.1f\" le=\"9999999.0\"", fix_.lat, fix_.lon, fix_.accM > 0 ? fix_.accM : 9999999.0);
    }
    return "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<event version=\"2.0\" uid=\"" + xmlText(uid) + "\" type=\"" + type + "\" time=\"" + when(now_) + "\" start=\"" + when(now_) + "\" stale=\"" +
           when(now_ + lasts) + "\" how=\"" + how + "\"><point " + at + "/><detail>" + detail + "</detail></event>";
  }
  std::string presence(const std::string &endpoint) const {
    std::string d = "<takv device=\"NOMAD\" platform=\"NOMAD\" os=\"\" version=\"" NOMAD_VERSION "\"/><contact endpoint=\"" + xmlText(endpoint) + "\" callsign=\"" + xmlText(me.name) + "\"/><uid Droid=\"" + xmlText(me.name) +
                    "\"/><precisionlocation geopointsrc=\"GPS\" altsrc=\"???\"/><__group name=\"" + xmlText(me.team) + "\" role=\"" + xmlText(me.role) + "\"/>";
    if (battery_ >= 0) {
      d += "<status battery=\"" + std::to_string(battery_) + "\"/>";
    }
    if (me.share && fix_.valid) {
      char b[80];
      snprintf(b, 80, "<track speed=\"%.1f\" course=\"%.1f\"/>", fix_.kmh / 3.6, fix_.course >= 0 ? fix_.course : 0.0);
      d += b;
    }
    return event(me.uid, "a-f-G-U-C", "m-g", 180, d);
  }
  std::string talk(const char *tag, const std::string &mid, const TakPerson *p) const {
    std::string conv = xmlText(p ? p->uid : TAK_ALL), room = xmlText(p ? p->name : TAK_ALL), my = xmlText(me.uid);
    return std::string("<") + tag + " id=\"" + conv + "\" messageId=\"" + xmlText(mid) + "\" senderCallsign=\"" + xmlText(me.name) + "\" chatroom=\"" + room + "\" parent=\"RootContactGroup\" groupOwner=\"false\"><chatgrp id=\"" + conv +
           "\" uid0=\"" + my + "\" uid1=\"" + conv + "\"/></" + tag + "><link uid=\"" + my + "\" type=\"a-f-G-U-C\" relation=\"p-p\"/>";
  }
  static std::string dest(const TakPerson *p) { return p ? "<marti><dest callsign=\"" + xmlText(p->name) + "\"/></marti>" : ""; }       // so that the server passes it to them alone
  std::string chat(const std::string &text, const std::string &mid, const TakPerson *p, bool byServer) const {
    std::string conv = p ? p->uid : TAK_ALL;
    std::string d = talk("__chat", mid, p) + "<__serverdestination destinations=\"" + (byServer ? "" : net.address) + ":" + std::to_string(TAK_PORT) + ":tcp:" + xmlText(me.uid) + "\"/><remarks source=\"BAO.F.ATAK." + xmlText(me.uid) +
                    "\" to=\"" + xmlText(conv) + "\" time=\"" + when(now_) + "\">" + xmlText(text) + "</remarks>" + (byServer ? dest(p) : "");
    return event("GeoChat." + me.uid + "." + conv + "." + mid, "b-t-f", "h-g-i-g-o", 86400, d);
  }
  std::string receipt(const std::string &mid, const TakPerson &p, bool byServer) const { return event(mid, "b-t-f-d", "m-g", 86400, talk("__chatreceipt", mid, &p) + (byServer ? dest(&p) : "")); }
};
}  // namespace nomad
