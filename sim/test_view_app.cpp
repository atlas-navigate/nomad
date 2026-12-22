// ATLAS's page on NOMAD without a network: WebSocket frames, when it may come up, touches, typing, and what happens when ATLAS goes away.
#include <random>
#include "../firmware/core/app.h"
#include "check.h"
bool nomad::gunzip(const uint8_t *, size_t, std::vector<uint8_t> &, size_t) { return false; }
using namespace nomad;

static std::string frame(int first, const std::string &body) {                          // as the server sends them
  std::string o(1, char(first));
  if (body.size() < 126) {
    o += char(body.size());
  } else if (body.size() < 65536) {
    o += char(126);
    o += char(body.size() >> 8);
    o += char(body.size());
  } else {
    o += char(127);
    for (int i = 7; i >= 0; i--) {
      o += char(uint64_t(body.size()) >> (8 * i));
    }
  }
  return o + body;
}
static uint32_t ms = 1000;
static std::string sent, coming;                        // what NOMAD sent (unmasked text), and what ATLAS sends
static bool reachable = true, connected = false;
static int opened = 0;
static std::string pinSeen;

int main() {
  // ---- frames, cut in random places
  std::mt19937 rnd(4);
  std::string all, big(70000, 'j');
  all += frame(0x81, "r");
  all += frame(0x82, big);
  all += frame(0x02, "ab");                             // in two parts, with a ping in between
  all += frame(0x89, "p");
  all += frame(0x80, "cd");
  all += frame(0x82, std::string(300, 'x'));
  int wrong = 0;
  for (int round = 0; round < 300; round++) {
    WsReader r;
    std::vector<std::pair<int, std::string>> got;
    r.got = [&](int k, std::string &&s) { got.push_back({k, std::move(s)}); };
    for (size_t at = 0; at < all.size();) {
      size_t n = std::min<size_t>(all.size() - at, 1 + rnd() % (round % 3 ? 9000 : 40000));
      wrong += !r.feed(reinterpret_cast<const uint8_t *>(all.data()) + at, n);
      at += n;
    }
    wrong += got.size() != 5 || got[0].second != "r" || got[1].second != big || got[2].first != 9 || got[3].second != "abcd" || got[3].first != 2 || got[4].second.size() != 300;
  }
  ok(!wrong, "messages come out whole, however they arrive");
  for (int i = 0; i < 100000; i++) {
    WsReader r;
    r.got = [](int, std::string &&) {};
    uint8_t junk[64];
    for (auto &b : junk) {
      b = rnd();
    }
    r.feed(junk, sizeof junk);
  }
  WsReader huge;
  huge.got = [](int, std::string &&) {};
  const uint8_t claim[10] = {0x82, 127, 0, 0, 0, 1, 0, 0, 0, 0};
  ok(!huge.feed(claim, 10), "a picture that claims to be gigantic is refused, and random bytes never crash");
  const uint8_t mask[4] = {1, 2, 3, 4};
  ok(wsFrame(1, "Hi", mask) == std::string("\x81\x82\x01\x02\x03\x04", 6) + char('H' ^ 1) + char('i' ^ 2), "NOMAD's own messages are masked, as the rules ask");

  // ---- the app, with a pretend ATLAS
  ViewHal h;
  h.ms = [] { return ms; };
  h.random = [](uint8_t *p, size_t n) { memset(p, 0, n); };
  h.open = [](const std::string &, const std::string &pin) {
    opened++;
    pinSeen = pin;
    connected = reachable;
    return reachable;
  };
  h.close = [] { connected = false; };
  h.send = [](const std::string &s) {
    if (!reachable) {
      return true;                                      // it vanishes without a word
    }
    if (s.compare(0, 4, "GET ") == 0) {
      coming = "HTTP/1.1 101 Switching Protocols\r\n\r\n" + frame(0x81, "r") + frame(0x81, "f0") + frame(0x82, "picture");
      return true;
    }
    for (size_t i = 0; i < s.size();) {
      size_t n = s[i + 1] & 127;
      sent += s.substr(i + 6, n) + "|";
      i += 6 + n;
    }
    return true;
  };
  h.receive = [](uint8_t *b, size_t n, uint32_t wait) {
    static uint32_t beat = 0;
    if (reachable && coming.empty() && ms - beat >= 500) {
      beat = ms;
      coming = frame(0x81, ".");
    }
    if (coming.empty() || !reachable) {
      ms += wait;
      return 0;
    }
    n = std::min(n, coming.size());
    memcpy(b, coming.data(), n);
    coming.erase(0, n);
    return int(n);
  };
  AtlasView view(h);
  Router router;
  TileMap map;
  MeshClient mesh;
  App a(router, map, mesh);
  a.view_ = &view;
  a.now = 1700000000;
  std::vector<uint16_t> fb(480 * 800);
  auto run = [&](uint32_t time) {
    for (uint32_t end = ms + time; int32_t(end - ms) > 0;) {
      ms += view.step();
      ms += 5;
      a.ms = ms;
      a.tick();
      if (a.dirty) {
        bool fresh = false;
        a.viewPainted = a.screen == App::VIEW && view.picture(&fresh) ? 768 : 0;
        Gfx g(fb.data(), 480, 800);
        a.draw(g);
        if (fresh) {
          view.say("a");
        }
      }
    }
  };
  a.screen = App::HOME;
  ms = 10000;
  run(1000);
  ok(!opened, "nothing is dialled without ATLAS");
  view.target("10.0.0.2", "token", "pin");
  a.st.atlas = AtlasLink::ONLINE;
  for (App::Screen s : {App::CALC, App::CHAT, App::SEARCH, App::ENTRY, App::SETTINGS}) {
    a.screen = s;
    run(1500);
    ok(a.screen == s && !opened, (std::string("ATLAS doesn't interrupt screen ") + std::to_string(int(s))).c_str());
  }
  a.screen = App::MAP;
  a.nav.active = true;
  run(1500);
  ok(a.screen == App::MAP && !opened, "and never navigation");
  a.nav.active = false;
  run(1500);
  ok(a.screen == App::VIEW && opened == 1 && pinSeen == "pin", "it comes up afterwards");
  ok(sent.find("a|") != std::string::npos, "a picture on the screen is confirmed");

  sent.clear();
  ok(!a.finger(100, 300, true), "nothing goes to the page before the note has been read");
  a.finger(0, 0, false);
  a.set.atlasTold = true;
  a.finger(100, 300, true);
  for (int i = 1; i < 5; i++) {
    ms += 30;
    a.ms = ms;
    a.finger(100, 300 + i * 10, true);
  }
  a.finger(0, 0, false);
  run(100);
  ok(sent == "d 100 268|m 100 308|u|", (std::string("touches arrive in the page's own place, moves joined: ") + sent).c_str());
  sent.clear();
  a.finger(100, 10, true);
  a.finger(0, 0, false);
  run(100);
  ok(sent.empty(), "NOMAD's status bar is not part of the page");

  coming += frame(0x81, "f1");
  run(200);
  ok(sent.find("h528|") != std::string::npos, "a text box: the page makes room for the keyboard");
  sent.clear();
  ok(!a.finger(24, 580, true), "the keyboard's keys are NOMAD's own");
  a.finger(0, 0, false);
  a.tap(24, 580);                                       // q, or Q at the start
  run(50);
  a.tap(24, 580);
  run(50);
  a.tap(440, 710);
  run(50);
  a.tap(420, 770);
  run(50);
  ok(sent == "kQ|kq|KBackspace|KEnter|", (std::string("typing: ") + sent).c_str());
  coming += frame(0x81, "f0");
  run(200);
  ok(sent.find("h768|") != std::string::npos, "and the page gets its room back");

  sent.clear();
  coming += frame(0x81, "qDelete it?");
  run(200);
  ok(!a.finger(240, 300, true), "a question waits for an answer first");
  a.finger(0, 0, false);
  int y = 0;
  for (y = 300; y < 600 && sent.empty(); y += 10) {
    a.tap(120, y);
    run(20);
  }
  ok(sent == "y|", "the answer to a question");

  sent.clear();
  a.finger(100, 300, true);
  a.action();
  ok(a.finger(100, 310, true) && a.screen == App::MAP, "the side button works in the middle of a touch");
  a.finger(0, 0, false);
  run(300);
  ok(sent == "d 100 268|c|s0|", (std::string("the page hears that it was hidden: ") + sent).c_str());
  run(3000);
  ok(a.screen == App::MAP, "and ATLAS stays away once the person has left");
  sent.clear();
  a.screen = App::VIEW;
  run(200);
  ok(sent.find("s1|") == 0 && opened == 1, "coming back uses the same connection");
  a.lit = false;
  run(200);
  ok(sent.find("s0|") != std::string::npos, "no pictures while the screen is off");
  a.lit = true;
  run(200);

  reachable = false;
  uint32_t gone = ms;
  while (a.screen == App::VIEW && ms - gone < 10000) {
    run(20);
  }
  printf("      back on NOMAD's screen after %u ms\n", unsigned(ms - gone));
  ok(ms - gone <= 2000 && a.screen == App::HOME, "ATLAS vanishes: NOMAD's own screen within 2 seconds");
  a.screen = App::CALC;
  reachable = true;
  coming.clear();
  run(20000);
  ok(a.screen == App::CALC, "it doesn't come back over a calculation");
  a.screen = App::HOME;
  run(8000);
  ok(a.screen == App::VIEW, "but does otherwise");
  view.target("", "", "");
  run(300);
  ok(!connected && a.screen == App::HOME, "no more ATLAS, no more connection");
  a.set.openAtlas = false;
  a.st.atlas = AtlasLink::SEARCHING;
  run(100);
  a.st.atlas = AtlasLink::ONLINE;
  view.target("10.0.0.2", "token", "pin");
  run(5000);
  ok(a.screen == App::HOME, "never by itself when that is switched off");
  return bad != 0;
}
