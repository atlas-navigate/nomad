// Behaviour of NOMAD's screens that a picture can't show. Runs the real App with no map card.
#include <set>
#include "../firmware/core/app.h"
#include "check.h"
namespace nomad {
bool gunzip(const uint8_t *, size_t, std::vector<uint8_t> &, size_t) { return false; }
}
using namespace nomad;

static std::vector<uint16_t> fb(480 * 800);
static Gfx g(fb.data(), 480, 800);

static bool shows(App &a, const char *) {               // a pop-up is a light bar above the tabs
  a.draw(g);
  return fb[(726 - 150 + 6) * 480 + 240] == Gfx::c565(0xF2F5F8);
}

int main() {
  Router r;
  TileMap m;
  MeshClient mesh;
  App a(r, m, mesh);

  // Pop-ups go away by themselves, also before the GPS has a time.
  a.now = 0;
  a.ms = 5000;
  a.screen = App::MSGS;
  a.toast("Hello");
  a.ms += 3900;
  a.tick();
  ok(shows(a, "Hello"), "a pop-up is still there after 3.9 seconds");
  a.ms += 200;
  a.tick();
  ok(!shows(a, "Hello"), "and gone after 4.1 seconds, with no time from the GPS");
  a.ms = 0xFFFFFF00u;
  a.toast("Hello");
  a.ms += 1000;
  a.tick();
  bool early = !shows(a, "Hello");
  a.ms += 3200;
  a.tick();
  ok(!early && !shows(a, "Hello"), "also when the running time starts again at 0");

  // Every printable character can be typed, by pressing where the keys are.
  a.screen = App::CHAT;
  std::set<char> typed;
  int kb = 800 - 240;
  auto press = [&](int x, int y) {
    a.draw(g);
    a.tap(x, y);
  };
  auto sweep = [&] {
    for (int row = 0; row < 3; row++) {
      for (int x = 4; x < 480; x += 12) {
        if (row == 2 && (x < 70 || x > 410)) {
          continue;                                     // shift and backspace
        }
        a.draft.clear();
        press(x, kb + 30 + row * 58);
        if (a.draft.size()) {
          typed.insert(a.draft[0]);
        }
      }
    }
  };
  a.draft.clear();
  sweep();                                              // shift goes off after the first letter
  for (int row = 0; row < 3; row++) {
    for (int x = 4; x < 480; x += 12) {
      if (row == 2 && (x < 70 || x > 410)) {
        continue;
      }
      press(37, kb + 150);
      a.draft.clear();
      press(x, kb + 30 + row * 58);
      if (a.draft.size()) {
        typed.insert(a.draft[0]);
      } else {
        press(37, kb + 150);
      }
    }
  }
  press(48, kb + 210);
  sweep();
  press(37, kb + 150);
  sweep();
  a.draft.clear();
  press(228, kb + 210);
  typed.insert(a.draft.empty() ? 0 : a.draft[0]);
  std::string missing;
  for (char c = 32; c < 127; c++) {
    if (!typed.count(c)) {
      missing += c;
    }
  }
  if (missing.size()) {
    printf("      missing: %s\n", missing.c_str());
  }
  ok(missing.empty(), "the keyboard can type every printable character");

  // The calculator, by pressing where its keys are.
  a.screen = App::HOME;
  a.draw(g);
  auto calc = [&](const char *keys) {
    a.open(App::CALC);
    static const char *ROWS[] = {"C()<", "789/", "456*", "123-", "0.%+", "~=  "};
    for (; *keys; keys++) {
      for (int r = 0; r < 6; r++) {
        for (int c = 0; c < 4; c++) {
          if (ROWS[r][c] == *keys) {
            press(c * 120 + 60, 300 + r * 71 + 35);
          }
        }
      }
    }
    return a.calcShown();
  };
  struct { const char *keys, *shown; } SUMS[] = {
      {"C0.1+0.2=", "0.3"}, {"C2+3*4=", "14"}, {"C1/3=*3=", "1"}, {"C5+-3=", "2"}, {"C5*-3=", "-15"}, {"C5~=", "-5"}, {"C5-3~=", "8"}, {"C5~~=", "5"}, {"C(2+3)~*2=", "-10"},
      {"C12<+1=", "2"}, {"C5/0=", "Can't divide by zero"}, {"C5+=", "Not finished yet"}, {"C200+10%=", "220"}, {"C007=", "7"}, {"C.5*4=", "2"}, {"C1.2.3=", "1.23"}, {"C2+3=7*2=", "14"}, {"C2+3=*2=", "10"}, {"C)5=", "5"}, {"C+5=", "5"}};
  int off = 0;
  for (auto &s : SUMS) {
    std::string got = calc(s.keys);
    if (got != s.shown) {
      off++;
      printf("      %s shows %s, not %s\n", s.keys, got.c_str(), s.shown);
    }
  }
  ok(!off, "the calculator's keys");
  for (int i = 0; i < 30; i++) {
    calc("C1+1=");
  }
  ok(a.calcPast() == 20, "the last 20 results are kept");

  // Battery warnings: once at 15%, once at 5%, and one call when it is empty.
  {
    App b(r, m, mesh);
    int low = 0, empty = 0, highest = 100, rises = 0;
    b.onBatteryLow = [&] { low++; };
    b.onBatteryEmpty = [&] { empty++; };
    b.ms = 1000;
    float at = .3f;
    while (at > 0 && !empty) {
      at -= 330 * 5 / 3600.f / 4000;
      b.ms += 5000;
      b.onBattery(int(Battery::volts(at) - 330 * .15f));
      if (b.st.battery >= 0) {
        rises += b.st.battery > highest;
        highest = b.st.battery;
      }
    }
    printf("      empty was called at %.1f%% real charge\n", at * 100);
    ok(low == 2 && empty == 1 && !rises && at < .05f, "warnings at 15% and 5%, then empty, each once");
    for (int i = 0; i < 10; i++) {
      b.ms += 5000;
      b.onBattery(30);
    }
    ok(b.st.battery == -1 && b.st.batteryLeft == "No battery", "no battery is said so");
  }
  {
    App b(r, m, mesh);
    int woke = 0;
    b.onBatteryLow = [&] { woke++; };
    auto read = [&](int mv, int times) {
      for (int i = 0; i < times; i++) {
        b.ms += 5000;
        b.onBattery(mv);
      }
    };
    read(4200, 40);
    ok(!woke && !b.st.batteryHigh, "a full battery raises no alarm");
    read(4600, 1);
    read(4200, 5);
    ok(!woke && !b.st.batteryHigh, "one stray reading raises no alarm");
    read(4600, 2);
    ok(woke == 1 && b.st.batteryHigh, "above 4.4 V for two readings: NOMAD lights the screen and says so");
    read(4600, 50);
    read(4390, 5);
    read(4600, 5);
    ok(woke == 1 && b.st.batteryHigh, "and only once, also when it hovers around the limit");
    read(3900, 10);
    ok(!b.st.batteryHigh && b.st.battery > 0, "a normal voltage ends the alarm");
    read(5000, 2);
    ok(woke == 2, "and the next time it is said again");
  }

  // ATLAS's page takes more from the battery than NOMAD's own screens, so less time is left while it is open.
  {
    float hours[3];
    const App::Screen on[] = {App::HOME, App::ATLAS, App::VIEW};
    for (int k = 0; k < 3; k++) {
      App b(r, m, mesh);
      b.screen = on[k];
      b.st.atlas = AtlasLink::ONLINE;
      for (int i = 0; i < 400; i++) {
        b.ms += 5000;
        b.onBattery(3900);
      }
      hours[k] = b.power.hoursLeft();
    }
    printf("      home %.1f h, ATLAS tab %.1f h, ATLAS's page %.1f h\n", hours[0], hours[1], hours[2]);
    ok(hours[0] == hours[1] && hours[2] < hours[0] * .9f, "ATLAS's page counts as extra use, its tab does not");
  }

  // When NOMAD may update itself.
  {
    App b(r, m, mesh);
    auto may = [&](int battery, bool charging) {
      b.st.battery = battery;
      b.st.charging = charging;
      return b.updateBlocked().empty();
    };
    ok(may(30, false) && !may(29, false) && may(5, true) && may(-1, false), "an update needs 30% battery, a charger, or USB power without a battery");
    b.st.battery = 90;
    b.nav.active = true;
    bool navigating = b.updateBlocked().empty();
    b.nav.active = false;
    RadioConfig radio(mesh);
    b.radio = &radio;
    radio.step = RadioConfig::RESTARTING;
    bool saving = b.updateBlocked().empty();
    radio.step = RadioConfig::IDLE;
    b.st.chipUpdate = 40;
    bool chip = b.updateBlocked().empty();
    b.st.chipUpdate = -1;
    ok(!navigating && !saving && !chip && b.updateBlocked().empty(), "and never during navigation, while the radio is saved, or during the other chip's update");
  }

  // ATAK and the mesh radio side by side: nothing typed for one may ever go out on the other.
  {
    MeshClient radio;
    std::string onMesh;
    std::vector<TakOut> onTak;
    radio.write = [&](const uint8_t *d, size_t n) { onMesh.append((const char *)d, n); };
    radio.rnd = [] { return 7u; };
    radio.me = 1;
    radio.nodes.push_back({});
    radio.nodes.back().num = 2;                         // the same number as somebody on ATAK
    radio.nodes.back().longName = "Mesh two";
    App b(r, m, radio);
    b.now = 1798218000;
    b.ms = 1000;
    b.st.radioOk = true;
    b.tak.send = [&](const TakOut &o) { onTak.push_back(o); };
    b.tak.rnd = [] { return 9u; };
    b.tak.me.server = true;
    b.tak.begin();
    TakNews n;
    n.server = TakNews::ONLINE;
    auto here = [](const char *uid, const char *name) {
      return TakIn{std::string("<event uid=\"") + uid + "\" type=\"a-f-G\"><point lat=\"1\" lon=\"1\"/><detail><contact callsign=\"" + name + "\" endpoint=\"*:-1:stcp\"/></detail></event>", ""};
    };
    b.takNews({here("U1", "TAK one"), here("U2", "TAK two")}, {}, n);
    onTak.clear();
    auto send = [&](const char *t) {
      b.draft = t;
      b.draw(g);
      b.tap(430, 800 - 30);
    };
    b.openChat(true, 2);
    send("for TAK two");
    b.openChat(true, BROADCAST);
    send("for everyone on ATAK");
    bool quiet = onMesh.empty() && radio.msgs.empty();
    ok(quiet && onTak.size() == 2 && onTak[0].data.find("callsign=\"TAK two\"") != std::string::npos && b.draft.empty(), "what is typed in an ATAK conversation never reaches the mesh radio");
    onTak.clear();
    b.openChat(false, 2);
    send("for Mesh two");
    b.openChat(false, BROADCAST);
    send("for the mesh");
    ok(onTak.empty() && radio.msgs.size() == 2 && onMesh.find("for Mesh two") != std::string::npos, "and what is typed for the mesh never reaches ATAK");
    onMesh.clear();
    n.server = TakNews::TROUBLE;
    b.takNews({}, {}, n);
    b.openChat(true, 2);
    send("offline");
    ok(onMesh.empty() && onTak.empty() && b.draft == "offline", "without a connection an ATAK message stays in the box; the mesh is not a way around");
    b.openChat(false, 2);
    ok(b.draft.empty(), "half a message does not follow into another conversation");
    b.openChat(false, 2);
    b.draft = "still";
    b.openChat(false, 2);
    ok(b.draft == "still", "but it stays in its own");

    // The lists open the right one, also when both have the same number.
    b.takNews({here("U2", "TAK two")}, {}, n);
    b.screen = App::PEOPLE;
    b.draw(g);
    std::set<std::pair<bool, uint32_t>> opened;
    for (int y = 130; y < 380; y += 78) {
      b.screen = App::PEOPLE;
      b.draw(g);
      b.tap(200, y);
      opened.insert({b.chatTak, b.chatWith});
    }
    ok(opened.count({false, 2}) && opened.count({true, 2}) && opened.count({true, 1}), "People opens the person who was tapped");
    ok(b.tak.unread() == 0, "no unread messages from nowhere");
  }
  return bad != 0;
}
