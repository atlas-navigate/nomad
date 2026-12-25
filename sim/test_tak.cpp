// ATAK messages: what NOMAD writes and reads, who gets what, and 100,000 broken messages.
#include <random>
#include <set>
#include "../firmware/core/tak.h"
#include "check.h"
using namespace nomad;

struct Phone {
  Tak t;
  std::vector<TakOut> out;
  std::vector<std::pair<MeshMsg, bool>> heard;
  std::mt19937 rng;
  uint32_t ms = 1000, now = 1798218000;                 // 25 December 2026, 17:00
  Fix fix;
  explicit Phone(int seed, const char *name = "") : rng(seed) {
    t.send = [this](const TakOut &o) { out.push_back(o); };
    t.rnd = [this] { return uint32_t(rng()); };
    t.onMessage = [this](const MeshMsg &m, bool alarm) { heard.push_back({m, alarm}); };
    t.me.name = name;
    t.begin();
    fix.valid = true;
    fix.lat = 38.9;
    fix.lon = -77.03;
    fix.kmh = 36;
    fix.course = 90;
    fix.accM = 4;
  }
  void wifi(const char *address) {
    t.net.wifi = address != nullptr;
    t.net.address = address ? address : "";
  }
  void server(bool on) { t.net.server = on ? TakNews::ONLINE : TakNews::OFF; }
  void go(uint32_t sec) {
    ms += sec * 1000;
    now += sec;
    t.tick(ms, now, fix, 71);
  }
  std::string last(TakOut::Way w) {
    for (size_t i = out.size(); i--;) {
      if (out[i].way == w) {
        return out[i].data;
      }
    }
    return "";
  }
  int count(TakOut::Way w) {
    int n = 0;
    for (auto &o : out) {
      n += o.way == w;
    }
    return n;
  }
  TakPerson *who(const std::string &name) {
    for (auto &p : t.people) {
      if (p.name == name) {
        return &p;
      }
    }
    return nullptr;
  }
};
static bool has(const std::string &s, const std::string &part) { return s.find(part) != std::string::npos; }
static const char *POINT = "<point lat=\"38.95\" lon=\"-77.1\" hae=\"9999999.0\" ce=\"9999999.0\" le=\"9999999.0\"/>";
static std::string cot(const std::string &uid, const char *type, const std::string &detail, const char *point = POINT) {
  return "<event version=\"2.0\" uid=\"" + uid + "\" type=\"" + type + "\" time=\"2026-12-25T17:00:00Z\" start=\"2026-12-25T17:00:00Z\" stale=\"2026-12-25T17:05:00.5Z\" how=\"m-g\">" + point + "<detail>" + detail + "</detail></event>";
}

static void people() {
  Phone a(1, "Ann & <Bo>"), b(2, "Cole");
  a.wifi("192.168.1.10");
  b.wifi("192.168.1.11");
  a.go(1);
  b.go(1);
  ok(a.count(TakOut::WIFI_ALL) == 1 && a.count(TakOut::SERVER) == 0, "the position goes to the Wi-Fi as soon as it is there, and not to a server that is off");
  b.t.hear({a.last(TakOut::WIFI_ALL), "192.168.1.10"});
  TakPerson *p = b.who("Ann & <Bo>");
  ok(p && p->hasPos && std::fabs(p->lat - 38.9) < 1e-6 && std::fabs(p->lon + 77.03) < 1e-6 && std::fabs(p->kmh - 36) < 0.5 && p->course == 90 && p->battery == 71 && p->team == "Cyan" && p->role == "Team Member",
     "one NOMAD reads what another writes, also a name with & and <");
  ok(p && p->host == "192.168.1.10" && p->port == 4242 && !p->onServer, "with the address it came from");
  ok(b.t.fresh(*p, b.now) && !b.t.fresh(*p, b.now + 181), "and it is out of date after three minutes");
  a.t.hear({a.last(TakOut::WIFI_ALL), "192.168.1.10"});
  ok(a.t.people.empty(), "NOMAD does not list itself");
  a.go(14);
  int n = a.count(TakOut::WIFI_ALL);
  a.go(2);
  ok(n == 1 && a.count(TakOut::WIFI_ALL) == 2, "moving: again after 15 seconds");
  a.fix.kmh = 0;
  a.go(16);
  n = a.count(TakOut::WIFI_ALL);
  a.go(45);
  ok(n == 2 && a.count(TakOut::WIFI_ALL) == 3, "standing: once a minute");

  a.t.me.share = false;
  a.t.changed();
  a.go(1);
  std::string hidden = a.last(TakOut::WIFI_ALL);
  ok(!has(hidden, "38.9") && !has(hidden, "77.03") && !has(hidden, "<track") && has(hidden, "lat=\"0.0\" lon=\"0.0\""), "position not shared: it is nowhere in the message");
  b.t.hear({hidden, "192.168.1.10"});
  ok(!b.who("Ann & <Bo>")->hasPos, "and the other one takes the person off the map");
  a.t.sendText("where am I", BROADCAST);
  ok(!has(a.last(TakOut::WIFI_CHAT), "38.9"), "nor is it in a chat message");

  Phone c(3);
  ok(c.t.me.name.rfind("NOMAD-", 0) == 0 && c.t.me.uid.size() == 22, "a name of its own when none was chosen");
  c.now = 0;
  c.wifi("192.168.1.12");
  c.t.tick(100000, 0, c.fix, 50);
  ok(c.out.empty() && c.t.sendText("hi", BROADCAST) != nullptr, "without the time, NOMAD sends nothing");
  c.now = 1798218000;
  c.go(1);
  ok(c.count(TakOut::WIFI_ALL) == 1, "and starts as soon as it knows it");
}

static void atakPhones() {
  Phone n(4, "NOMAD");
  n.server(true);
  n.wifi("192.168.1.10");
  n.go(1);
  n.t.hear({cot("ANDROID-1", "a-f-G-U-C", "<takv platform=\"ATAK-CIV\"/><contact endpoint=\"192.168.1.20:4242:tcp\" callsign=\"VIPER\"/><__group role=\"Medic\" name=\"Dark Blue\"/><status battery=\"150\"/><track course=\"400\" speed=\"-5\"/>"), "192.168.1.66"});
  TakPerson *p = n.who("VIPER");
  ok(p && takColor(p->team) == 0x00007F && p->role == "Medic" && p->battery == 100 && p->kmh == 0 && p->course == -1, "an ATAK phone, with impossible values cut to size");
  ok(p && p->host == "192.168.1.66", "the address is where it came from, not where it says it is");
  n.t.hear({cot("BUILDING-1", "a-n-G-I", "<contact callsign=\"Old mill\"/>"), ""});
  n.t.hear({cot("shape", "u-d-f", "<contact callsign=\"Line\"/>"), ""});
  ok(!n.who("Old mill") && !n.who("Line"), "markers and drawings are not people");
  n.t.hear({"<?xml version='1.0'?>\n<!-- hello --><ns:event xmlns:ns='x' version='2.0' uid='ANDROID-2' type='a-f-G' start='2026-12-25T17:00:00Z' stale='2026-12-25T17:00:01Z'><point lat='1' lon='2'/><detail><contact callsign='&#x41;&#66;&#xe9;&bogus;' endpoint='*:-1:stcp'/></detail></ns:event>", ""});
  p = n.who("AB\xc3\xa9&bogus;");
  ok(p && p->onServer && p->until == n.now + 30, "single quotes, prefixes, comments, character numbers, and an entity nobody knows");
  n.t.hear({cot("server", "t-x-d-d", "<link uid=\"ANDROID-2\" type=\"a-f-G\" relation=\"p-p\"/>"), ""});
  ok(!n.t.fresh(*p, n.now) && n.t.sendText("hi", p->id) != nullptr, "the server says that somebody left: they can't be reached");
}

static void messages() {
  Phone a(5, "Ann"), b(6, "Bo"), c(7, "Cy");
  for (Phone *p : {&a, &b, &c}) {
    p->server(true);
    p->go(1);
  }
  auto all = [&](const std::string &m) {
    for (Phone *p : {&a, &b, &c}) {
      p->t.hear({m, ""});
    }
  };
  all(a.last(TakOut::SERVER));
  all(b.last(TakOut::SERVER));
  all(c.last(TakOut::SERVER));
  ok(a.t.people.size() == 2 && b.t.people.size() == 2, "everybody knows the others");

  ok(!a.t.sendText("Hello <all> & \"more\"", BROADCAST), "a message to everyone");
  all(a.last(TakOut::SERVER));
  ok(b.heard.size() == 1 && b.heard[0].first.text == "Hello <all> & \"more\"" && b.heard[0].first.to == BROADCAST && b.t.nameOf(b.heard[0].first.from) == "Ann" && b.t.unread() == 1, "arrives as it was written");
  ok(c.heard.size() == 1 && a.t.msgs.size() == 1 && a.t.unread() == 0, "at everybody, and not at NOMAD itself");
  ok(!has(a.last(TakOut::SERVER), "<marti>"), "the server passes it to everyone");
  b.t.hear({a.last(TakOut::SERVER), "192.168.1.5"});
  ok(b.t.msgs.size() == 1, "the same message by Wi-Fi as well: shown once");

  a.out.clear();
  ok(!a.t.sendText("Only Bo", a.who("Bo")->id), "a private message");
  ok(a.out.size() == 1 && a.out[0].way == TakOut::SERVER && has(a.out[0].data, "<marti><dest callsign=\"Bo\"/></marti>"), "goes to the server for one person only");
  uint32_t id = a.t.msgs.back().id;
  a.t.sent(id, true);
  ok(a.t.msgs.back().state == MeshMsg::SENT, "sent");
  all(a.out[0].data);
  ok(b.heard.size() == 2 && b.heard[1].first.to == Tak::ME && b.heard[1].first.text == "Only Bo", "Bo gets it as a private message");
  ok(c.heard.size() == 1, "Cy does not see it, even if the server passes it on");
  a.t.hear({b.last(TakOut::SERVER), ""});
  ok(a.t.msgs.back().state == MeshMsg::DELIVERED, "and Ann sees that it was delivered");
  a.t.sent(id, false);
  ok(a.t.msgs.back().state == MeshMsg::DELIVERED, "a late failure does not undo that");

  a.t.sendText("never answered", a.who("Bo")->id);
  a.go(31);
  ok(a.t.msgs.back().state == MeshMsg::FAILED, "no word from the network for 30 seconds: not sent");
  a.server(false);
  a.go(1);
  ok(a.t.sendText("x", BROADCAST) && a.t.sendText("x", a.who("Bo")->id), "not connected: it says so and keeps the text");

  a.wifi("192.168.1.10");
  a.go(1);
  a.out.clear();
  a.t.hear({b.out[0].data, "192.168.1.11"});
  ok(!a.t.sendText("over Wi-Fi", a.who("Bo")->id) && a.out.size() == 1 && a.out[0].way == TakOut::WIFI_ONE && a.out[0].host == "192.168.1.11" && a.out[0].port == 4242, "without the server, a private message goes straight to the other device");
  ok(!has(a.out[0].data, "<marti>") && has(a.out[0].data, "destinations=\"192.168.1.10:4242:tcp:"), "with the way back in it");

  // As ATAK itself writes them.
  std::string dm = "<__chat parent=\"RootContactGroup\" groupOwner=\"false\" messageId=\"m-1\" chatroom=\"Ann\" id=\"" + a.t.me.uid + "\" senderCallsign=\"VIPER\"><chatgrp uid0=\"ANDROID-1\" uid1=\"" + a.t.me.uid + "\" id=\"" + a.t.me.uid +
                   "\"/></__chat><link uid=\"ANDROID-1\" type=\"a-f-G-U-C\" relation=\"p-p\"/><remarks source=\"BAO.F.ATAK.ANDROID-1\" to=\"" + a.t.me.uid + "\" time=\"2026-12-25T17:00:00Z\">Line one&#10;line two</remarks>";
  a.out.clear();
  a.t.hear({cot("GeoChat.ANDROID-1." + a.t.me.uid + ".m-1", "b-t-f", dm), "192.168.1.20"});
  ok(a.heard.back().first.text == "Line one line two" && a.t.nameOf(a.heard.back().first.from) == "VIPER", "a private message from an ATAK phone that was never heard before");
  ok(a.out.size() == 1 && a.out[0].host == "192.168.1.20" && has(a.out[0].data, "type=\"b-t-f-d\"") && has(a.out[0].data, "uid=\"m-1\""), "it gets its receipt");
  size_t n = a.t.msgs.size();
  std::string team = "<__chat chatroom=\"Red\" id=\"Red\" senderCallsign=\"VIPER\"><chatgrp uid0=\"ANDROID-1\" uid1=\"X\"/></__chat><link uid=\"ANDROID-1\" relation=\"p-p\"/><remarks>secret</remarks>";
  a.t.hear({cot("GeoChat.ANDROID-1.Red.m-2", "b-t-f", team), "192.168.1.20"});
  ok(a.t.msgs.size() == n, "a message for another team is not shown");
  size_t red;
  while ((red = team.find("Red")) != std::string::npos) {
    team.replace(red, 3, "Cyan");
  }
  a.t.hear({cot("GeoChat.ANDROID-1.Cyan.m-3", "b-t-f", team), "192.168.1.20"});
  ok(a.t.msgs.size() == n + 1 && a.t.msgs.back().text == "To Cyan: secret", "one for NOMAD's own team is, and says so");
}

static void alarms() {
  Phone n(8, "NOMAD");
  n.server(true);
  n.go(1);
  std::string on = cot("ANDROID-9-9-1-1", "b-a-o-tbl", "<link uid=\"ANDROID-9\" type=\"a-f-G-U-C\" relation=\"p-p\"/><contact callsign=\"HAWK-Alert\"/><emergency type=\"911 Alert\">HAWK</emergency>");
  n.t.hear({on, ""});
  TakPerson *p = n.who("HAWK");
  ok(p && p->alarm == "911 Alert" && p->hasPos && n.heard.size() == 1 && n.heard[0].second && n.heard[0].first.text == "EMERGENCY: 911 Alert", "an emergency lights the screen and says who and where");
  n.t.hear({on, ""});
  n.t.hear({on, ""});
  ok(n.heard.size() == 1, "repeated by ATAK: told once");
  n.t.hear({cot("ANDROID-9-9-1-1", "b-a-o-can", "<emergency cancel=\"true\">HAWK</emergency>"), ""});
  ok(n.who("HAWK")->alarm.empty() && n.heard.size() == 2 && !n.heard[1].second, "and over when it is cancelled");
}

static void kept() {
  Phone a(9, "Ann");
  a.server(true);
  a.go(1);
  a.t.hear({cot("ANDROID-1", "a-f-G-U-C", "<contact endpoint=\"*:-1:stcp\" callsign=\"VIPER\"/><__group role=\"Medic\" name=\"Red\"/>"), ""});
  uint32_t v = a.who("VIPER")->id;
  a.t.sendText("one", v);
  a.t.sent(a.t.msgs.back().id, true);
  a.t.sendText("two", BROADCAST);
  a.t.hear({cot("GeoChat.x", "b-t-f", "<__chat chatroom=\"All Chat Rooms\" id=\"All Chat Rooms\" messageId=\"q\"/><link uid=\"ANDROID-1\" relation=\"p-p\"/><remarks>three</remarks>"), ""});
  Phone b(10);
  b.t.loadMsgs(a.t.dumpMsgs());
  ok(b.t.msgs.size() == 3 && b.t.msgs[0].text == "one" && b.t.msgs[0].state == MeshMsg::SENT && b.t.nameOf(b.t.msgs[0].to) == "VIPER" && b.t.msgs[1].state == MeshMsg::FAILED && b.t.msgs[2].to == BROADCAST && b.t.unread() == 1,
     "messages and names survive a restart; one that was on its way counts as not sent");
  ok(!b.who("VIPER")->hasPos && !b.t.fresh(*b.who("VIPER"), b.now), "old positions do not");

  a.t.me.host = "tak.example";
  a.t.me.cert = "-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n";
  a.t.me.key = a.t.me.ca = "line\n\"quoted\\\n";
  a.t.me.server = true;
  a.t.me.share = false;
  TakSetup s;
  s.load(a.t.me.dump());
  ok(s.uid == a.t.me.uid && s.cert == a.t.me.cert && s.key == a.t.me.key && s.server && !s.share && !s.wifi && s.signedIn(), "so does the sign-in");
  s.signOut();
  ok(!s.signedIn() && s.key.empty() && !s.server && s.uid == a.t.me.uid, "until it is removed");
  TakSetup empty;
  empty.load("");
  ok(empty.team == "Cyan" && empty.share && !empty.wifi && !empty.server, "a new NOMAD has ATAK switched off");
}

static void stream() {
  std::string all;
  std::vector<std::string> want;
  std::mt19937 rng(11);
  for (int i = 0; i < 300; i++) {
    want.push_back(cot("U" + std::to_string(i), "a-f-G", std::string(rng() % 500, 'x')));
    all += (i % 3 ? "" : "<?xml version=\"1.0\"?>\n") + want.back();
    if (i == 150) {
      all += "<event uid=\"huge\">" + std::string(200000, 'y') + "</event>";
    }
  }
  std::vector<std::string> got;
  XmlCut cut;
  for (size_t at = 0; at < all.size();) {
    size_t n = std::min<size_t>(1 + rng() % 700, all.size() - at);
    cut.feed(all.data() + at, n, [&](const std::string &e) { got.push_back(e); });
    at += n;
  }
  ok(got == want, "300 events cut from a stream in random pieces; one of 200 KB is skipped");
}

static void broken() {
  Phone n(12, "NOMAD");
  n.server(true);
  n.wifi("10.0.0.1");
  n.go(1);
  std::vector<std::string> seeds = {
      cot("ANDROID-1", "a-f-G-U-C", "<contact endpoint=\"1.2.3.4:4242:tcp\" callsign=\"V&#x41;\"/><__group role=\"Medic\" name=\"Red\"/><track speed=\"1e999\" course=\"nan\"/><status battery=\"9\"/>"),
      cot("GeoChat.a.b.c", "b-t-f", "<__chat chatroom=\"All Chat Rooms\" id=\"All Chat Rooms\" messageId=\"q\"><chatgrp uid0=\"a\" uid1=\"b\"/></__chat><remarks><![CDATA[hi]]></remarks>"),
      cot("X-9-1-1", "b-a-o-tbl", "<link uid=\"X\" relation=\"p-p\"/><emergency type=\"911 Alert\">HAWK</emergency>"),
  };
  PbOut c, g, d, e, m;
  c.s(1, "1.2.3.4:4242:tcp");
  c.s(2, "PROTO");
  g.s(1, "Red");
  g.s(2, "HQ");
  d.s(1, "<x y=\"z\"/>");
  d.s(2, c.b);
  d.s(3, g.b);
  e.s(1, "a-f-G-U-C");
  e.s(5, "ANDROID-P");
  e.u(7, 1798218000000);
  e.u(8, 1798218060000);
  e.s(15, d.b);
  m.s(2, e.b);
  seeds.push_back("\xBF\x01\xBF" + m.b);
  n.t.hear({seeds[3], "10.0.0.2"});
  ok(n.who("PROTO") && n.who("PROTO")->role == "HQ" && n.who("PROTO")->until == n.now + 60, "a message in the newer format");
  std::mt19937 rng(13);
  for (int i = 0; i < 100000; i++) {
    std::string s = seeds[rng() % seeds.size()];
    for (int k = rng() % 6; k >= 0; k--) {
      size_t at = rng() % s.size();
      switch (rng() % 4) {
        case 0: s[at] = char(rng()); break;
        case 1: s.resize(at + 1); break;
        case 2: s.insert(at, s.substr(rng() % s.size(), rng() % 60)); break;
        case 3: s[at] = "<>&\"'/= \0;#["[rng() % 12]; break;
      }
    }
    n.t.hear({s, rng() % 2 ? "10.0.0.3" : ""});
    if (i % 1000 == 0) {
      n.go(1);
    }
  }
  bool sane = n.t.people.size() <= 200 && n.t.msgs.size() <= 100;
  std::set<uint32_t> ids;
  for (auto &p : n.t.people) {
    sane &= std::isfinite(p.lat) && std::isfinite(p.lon) && std::fabs(p.lat) <= 90 && std::fabs(p.lon) <= 180 && std::isfinite(p.kmh) && p.name.size() <= 40 && ids.insert(p.id).second;
    for (char ch : p.name) {
      sane &= uint8_t(ch) >= 32;
    }
  }
  for (auto &x : n.t.msgs) {
    sane &= x.text.size() <= 1100 && (x.from == Tak::ME || n.t.person(x.from));
  }
  ok(sane && n.t.strange > 1000, "100,000 broken messages: nothing crashes, and every person and message is still sound");
  Phone r(14);
  std::string saved = n.t.dumpMsgs();
  for (int i = 0; i < 3000; i++) {
    std::string s = saved.substr(0, rng() % (saved.size() + 1));
    if (!s.empty()) {
      s[rng() % s.size()] = char(rng());
    }
    Phone q(i);
    q.t.loadMsgs(s);
  }
  r.t.loadMsgs(saved);
  ok(r.t.msgs.size() == n.t.msgs.size(), "nor does a damaged file of saved messages");
}

int main() {
  people();
  atakPhones();
  messages();
  alarms();
  kept();
  stream();
  broken();
  return bad != 0;
}
