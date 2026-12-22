// The Wi-Fi manager against a pretend radio: who gets the radio, what is said when a join fails, and hand-picked networks.
#include <map>
#include "../firmware/core/wifi_manager.h"
#include "check.h"
using namespace nomad;

struct Radio {
  struct Station {
    std::string psk;
    int rssi;
    bool address = true, hidden = false;
  };
  std::map<std::string, Station> air;
  WifiState st;
  std::string saved;
  Net want;
  uint32_t now = 1000, began = 0, scanEnd = 0;
  bool trying = false, scanning = false;
  int begins = 0, scans = 0;

  WifiHal hal() {
    WifiHal h;
    h.startScan = [this](bool) {
      scans++;
      scanning = true;
      scanEnd = now + 2000;
      return true;
    };
    h.scanned = [this](std::vector<WifiSeen> &v) {
      if (now < scanEnd) {
        return -1;
      }
      scanning = false;
      for (auto &a : air) {
        if (!a.second.hidden) {
          WifiSeen s;
          s.ssid = a.first;
          s.rssi = a.second.rssi;
          v.push_back(s);
          s.rssi -= 20;                                 // a second, weaker station with the same name
          v.push_back(s);
        }
      }
      return 0;
    };
    h.begin = [this](const Net &n) {
      begins++;
      st = {};
      want = n;
      trying = true;
      began = now;
    };
    h.leave = [this] {
      st = {};
      trying = false;
    };
    h.state = [this] {
      if (st.joined && !air.count(st.ssid)) {
        st = {};
      }
      if (trying && now - began > 3000) {
        trying = false;
        auto a = air.find(want.ssid);
        if (a == air.end()) {
          st.trouble = WifiEnd::NOT_FOUND;
        } else if (a->second.psk != want.psk) {
          st.trouble = WifiEnd::WRONG_PASSWORD;
        } else {
          st.joined = true;
          st.address = a->second.address;
          st.ssid = want.ssid;
        }
      }
      return st;
    };
    h.save = [this](const std::string &s) { saved = s; };
    return h;
  }
};

static Radio r;
static WifiManager *w;
static void run(uint32_t ms) {
  for (uint32_t t = 0; t < ms; t += 50) {
    r.now += 50;
    w->poll(r.now);
  }
}
static WifiEnd join(WifiManager::Who who, const char *ssid, const char *psk) {
  uint32_t id = w->join(who, {ssid, psk}, 15000);
  WifiEnd e = WifiEnd::FAILED;
  for (int i = 0; i < 600; i++) {
    run(50);
    if (w->done(id, &e)) {
      return e;
    }
  }
  ok(false, "a join never finished");
  return e;
}

int main() {
  r.air = {{"Home", {"home-pass", -50}}, {"Cafe", {"", -70}}, {"atlas-x.local", {"x", -40}}, {"Dead", {"pw", -60, false}}, {"Secret", {"shh", -55, true, true}}};
  WifiManager m(r.hal());
  w = &m;

  uint32_t id = m.scan(WifiManager::USER);
  run(3000);
  std::vector<WifiSeen> v;
  ok(m.done(id, nullptr, &v) && v.size() == 4 && v[0].ssid == "atlas-x.local" && v[3].ssid == "Cafe", "a scan lists each name once, strongest first");
  ok(!m.done(id), "an answer is given once");

  ok(join(WifiManager::USER, "Home", "wrong") == WifiEnd::WRONG_PASSWORD, "wrong password is said");
  ok(join(WifiManager::USER, "Nowhere", "x") == WifiEnd::NOT_FOUND, "not found is said");
  ok(join(WifiManager::USER, "Dead", "pw") == WifiEnd::NO_ADDRESS, "no address is said");
  ok(m.savedNames().empty() && r.saved.empty(), "failed networks are not saved");

  ok(join(WifiManager::ATLAS, "atlas-x.local", "x") == WifiEnd::OK && !m.held(), "ATLAS may join when nobody picked a network");
  ok(join(WifiManager::USER, "Home", "home-pass") == WifiEnd::OK && m.held() && m.knows("Home"), "a hand-picked network is joined, held and saved");
  int before = r.begins;
  ok(join(WifiManager::ATLAS, "atlas-x.local", "x") == WifiEnd::REFUSED && r.begins == before && r.st.ssid == "Home", "ATLAS may not take NOMAD off it");
  ok(join(WifiManager::ATLAS, "Home", "") == WifiEnd::OK && r.begins == before, "joining where NOMAD already is does not break the link");
  id = m.scan(WifiManager::ATLAS);
  run(3000);
  ok(m.done(id) && r.st.ssid == "Home", "ATLAS may still look around");

  Radio::Station home = r.air["Home"];
  r.air.erase("Home");
  run(1000);
  r.air["Home"] = home;
  run(8000);
  ok(r.st.ssid == "Home" && m.held(), "a short drop-out is joined again, and stays hand-picked");
  r.air.erase("Home");
  run(20000);
  ok(!m.held(), "a lost network is let go");
  ok(join(WifiManager::ATLAS, "atlas-x.local", "x") == WifiEnd::OK, "then NOMAD follows ATLAS again");
  r.air["Home"] = home;

  ok(join(WifiManager::USER, "Home", "home-pass") == WifiEnd::OK && m.held(), "picked again");
  m.followAtlas();
  ok(join(WifiManager::ATLAS, "atlas-x.local", "x") == WifiEnd::OK, "Follow ATLAS lets ATLAS move it");

  m.disconnect();
  run(120000);
  ok(!r.st.joined && m.off() && join(WifiManager::ATLAS, "atlas-x.local", "x") == WifiEnd::REFUSED, "Disconnect stays disconnected");
  m.followAtlas();
  run(130000);
  ok(r.st.ssid == "Home" && !m.held(), "without ATLAS, a saved network is joined by itself");

  uint32_t slow = m.join(WifiManager::ATLAS, {"atlas-x.local", "x"}, 15000);
  run(500);
  ok(join(WifiManager::USER, "Cafe", "") == WifiEnd::OK && r.st.ssid == "Cafe", "a person does not wait for ATLAS's join");
  WifiEnd e = WifiEnd::OK;
  ok(m.done(slow, &e) && e == WifiEnd::REFUSED, "and ATLAS is told");

  ok(join(WifiManager::USER, "Secret", "shh") == WifiEnd::OK, "a hidden network can be joined by name");
  WifiManager again(r.hal());
  again.load(r.saved);
  ok(again.savedNames() == m.savedNames() && again.savedNet("Home").psk == "home-pass" && again.savedNames()[0] == "Secret", "saved networks come back after a restart");
  m.followAtlas();
  m.forget("Cafe");
  m.forget("Home");
  ok(!m.knows("Home") && r.saved.find("home-pass") == std::string::npos, "forgetting removes the password");
  r.st = {};
  run(200000);
  ok(r.st.ssid == "Secret", "a saved hidden network is found again");
  m.forgetAll();
  run(70000);
  ok(!r.st.joined && m.savedNames().empty(), "forget all");
  r.scans = 0;
  run(300000);
  ok(r.scans == 0, "with nothing saved and nobody asking, the radio stays quiet");
  return bad != 0;
}
