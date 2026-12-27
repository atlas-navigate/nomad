// NOMAD's ATAK code on a PC: the same sockets and the same mbedTLS as on the phone. test_tak.py runs it.
//   tak_host NAME ADDRESS PUBLIC_ROOTS.pem|-        commands on stdin, one per line; what happens goes to stdout as JSON
#include <csignal>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <thread>
#include "../firmware/core/tak_net.h"
using namespace nomad;

static uint32_t msNow() {
  return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
static std::string rest(std::istream &in) {
  std::string s;
  std::getline(in >> std::ws, s);
  return s;
}

int main(int, char **v) {
  setvbuf(stdout, nullptr, _IOLBF, 0);
  signal(SIGPIPE, SIG_IGN);                             // as on the phone: a write to a closed connection fails, and does not end the program
  static mbedtls_x509_crt roots;
  mbedtls_x509_crt_init(&roots);
  if (std::string(v[3]) != "-") {
    mbedtls_x509_crt_parse_file(&roots, v[3]);
  }
  std::string address = v[2];
  TakOs os;
  os.ms = msNow;
  uint32_t later = 0;
  os.utc = [&] { return uint32_t(time(nullptr)) + later; };
  os.address = [&] { return address; };
  os.publicRoots = [](mbedtls_ssl_config *c) { mbedtls_ssl_conf_ca_chain(c, &roots, nullptr); };
  TakNet net(os);
  Tak tak;
  Fix fix;
  tak.me.name = v[1];
  tak.rnd = [] {
    uint32_t r;
    mbedtls_ctr_drbg_random(&TakRng::get().drbg, (uint8_t *)&r, 4);
    return r;
  };
  tak.send = [&](const TakOut &o) { net.post(o); };
  tak.onMessage = [&](const MeshMsg &m, bool alarm) {
    printf("{\"on\":\"msg\",\"from\":%s,\"private\":%s,\"text\":%s,\"state\":%d,\"alarm\":%s}\n", jsonStr(m.from == Tak::ME ? "ME" : tak.nameOf(m.from)).c_str(), m.to == BROADCAST ? "false" : "true", jsonStr(m.text).c_str(), m.state, alarm ? "true" : "false");
  };
  tak.begin();
  net.setup(tak.me);
  std::thread([&] {
    for (;;) {
      net.step();
    }
  }).detach();
  std::mutex lines;
  std::deque<std::string> todo;
  std::thread([&] {
    std::string l;
    while (std::getline(std::cin, l)) {
      std::lock_guard<std::mutex> g(lines);
      todo.push_back(l);
    }
    std::_Exit(0);
  }).detach();
  std::string saidNews, saidPeople;
  for (;; std::this_thread::sleep_for(std::chrono::milliseconds(10))) {
    std::vector<TakIn> in;
    std::vector<std::pair<uint32_t, bool>> sent;
    net.take(in, sent, tak.net);
    tak.tick(msNow(), os.utc(), fix, 80);
    for (auto &i : in) {
      tak.hear(i);
    }
    for (auto &s : sent) {
      tak.sent(s.first, s.second);
    }
    if (net.takeSignIn(tak.me)) {
      tak.me.server = true;
      net.setup(tak.me);
    }
    char b[600];
    snprintf(b, sizeof b, "{\"on\":\"news\",\"server\":%d,\"sign\":%d,\"wifi\":%s,\"problem\":%s,\"print\":\"%s\",\"uid\":\"%s\"}", tak.net.server, tak.net.sign, tak.net.wifi ? "true" : "false", jsonStr(tak.net.problem).c_str(), tak.net.print.c_str(), tak.me.uid.c_str());
    if (saidNews != b) {
      puts(b);
      saidNews = b;
    }
    std::string p = "{\"on\":\"people\"";
    for (auto &x : tak.people) {
      snprintf(b, sizeof b, ",%s:{\"lat\":%.5f,\"lon\":%.5f,\"pos\":%s,\"team\":%s,\"role\":%s,\"battery\":%d,\"kmh\":%.1f,\"server\":%s,\"host\":\"%s\",\"fresh\":%s}", jsonStr(x.name).c_str(), x.lat, x.lon, x.hasPos ? "true" : "false", jsonStr(x.team).c_str(),
               jsonStr(x.role).c_str(), x.battery, x.kmh, x.onServer ? "true" : "false", x.host.c_str(), tak.fresh(x, os.utc()) ? "true" : "false");
      p += b;
    }
    p += "}";
    if (saidPeople != p) {
      puts(p.c_str());
      saidPeople = p;
    }
    std::string line;
    {
      std::lock_guard<std::mutex> g(lines);
      if (todo.empty()) {
        continue;
      }
      line = todo.front();
      todo.pop_front();
    }
    std::istringstream w(line);
    std::string cmd, a, c, d;
    w >> cmd;
    if (cmd == "wifi") {
      w >> a;
      tak.me.wifi = a == "on";
      net.setup(tak.me);
    } else if (cmd == "signin") {
      w >> a >> c >> d;
      net.signIn(a, c, d);
    } else if (cmd == "yes" || cmd == "no") {
      net.answer(cmd == "yes");
    } else if (cmd == "signout") {
      tak.me.signOut();
      net.setup(tak.me);
    } else if (cmd == "where") {
      fix.valid = bool(w >> fix.lat >> fix.lon);
      tak.changed();
    } else if (cmd == "all" || cmd == "to") {
      uint32_t to = BROADCAST;
      if (cmd == "to") {
        w >> a;
        to = 0;
        for (auto &x : tak.people) {
          to = x.name == a ? x.id : to;
        }
      }
      const char *why = tak.sendText(rest(w), to);
      if (why) {
        printf("{\"on\":\"refused\",\"why\":%s}\n", jsonStr(why).c_str());
      }
    } else if (cmd == "later") {                        // days
      w >> later;
      later *= 86400;
    } else if (cmd == "address") {
      a.clear();
      w >> a;
      address = a;
    }
  }
}
