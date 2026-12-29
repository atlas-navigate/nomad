// Runs the phone's RadioConfig for test_radio.py. One command a line on stdin; answers end with a line that starts with "=".
#include <iostream>
#include <sstream>
#include "../firmware/core/friends.h"
#include "../firmware/core/radio_config.h"
using namespace nomad;

static std::string hex(const std::string &s) {
  static const char *d = "0123456789abcdef";
  std::string o;
  for (unsigned char c : s) {
    o += d[c >> 4];
    o += d[c & 15];
  }
  return o;
}
static std::string unhex(const std::string &s) {
  std::string o;
  for (size_t i = 0; i + 1 < s.size(); i += 2) {
    o += char(strtoul(s.substr(i, 2).c_str(), nullptr, 16));
  }
  return o;
}
static int slotOf(const std::string &s) {
  if (s == "owner") {
    return SLOT_OWNER;
  }
  if (s.rfind("ch", 0) == 0) {
    return SLOT_CHANNEL + atoi(s.c_str() + 2);
  }
  return radioSection(s.c_str() + 2, s[0] == 'm' ? RS_MODULE : RS_CONFIG);
}
static const RadioField *fieldOf(int slot, const std::string &name) {
  for (const RadioField *f : slotFields(slot)) {
    if (name == f->name) {
      return f;
    }
  }
  return nullptr;
}
static RadioValue parse(const RadioField &f, const std::string &v) {
  if (f.type == FT_TEXT || f.type == FT_BYTES || f.type == FT_OTHER) {
    return RadioValue::text(unhex(v));
  }
  if (f.type == FT_FLOAT) {
    return RadioValue::real(atof(v.c_str()));
  }
  return RadioValue::num(atoll(v.c_str()));
}

int main() {
  MeshClient mesh;
  uint32_t r = 12345, now = 0, lastConnect = 0;
  mesh.rnd = [&] { return r = r * 1103515245 + 12345; };
  mesh.write = [](const uint8_t *d, size_t n) { std::cout << "tx " << hex(std::string((const char *)d, n)) << "\n"; };
  RadioConfig c(mesh);
  Friends friends(mesh);
  std::string line, what, a, b, v;
  while (std::getline(std::cin, line)) {
    std::istringstream in(line);
    a = b = v = "";
    in >> what >> a >> b >> v;
    std::string say;
    auto put = [&](const char *no) { say = no ? no : ""; };
    if (what == "rx") {
      std::string d = unhex(a);
      mesh.feed((const uint8_t *)d.data(), d.size(), 5);
    } else if (what == "tick") {
      now = atoll(a.c_str());
      if (!mesh.synced && now - lastConnect > 4000) {   // as loop() does
        lastConnect = now;
        mesh.connect();
      }
      c.tick(now);
    } else if (what == "friend") {
      put(friends.start(atoll(a.c_str()), atoll(b.c_str())));
    } else if (what == "nofriend") {
      friends.stop(atoll(a.c_str()));
    } else if (what == "gps") {                         // seconds since 1970, lat, lon
      static uint32_t t = 0;
      friends.tick(t += 6000, atoll(a.c_str()), true, atof(b.c_str()), atof(v.c_str()), true);
    } else if (what == "pins") {
      for (auto &n : mesh.nodes) {
        if (n.sharedUntil) {
          char t[80];
          snprintf(t, 80, "%u %.6f %.6f %u ", unsigned(n.num), n.lat, n.lon, unsigned(n.sharedUntil));
          say += t;
        }
      }
      for (auto &f : friends.list) {
        say += "friend " + std::to_string(f.num) + " " + std::to_string(f.error) + " " + std::to_string(f.arrived > 0) + " " + std::to_string(f.seen > 0) + " ";
      }
    } else if (what == "power") {
      c.power(a == "1", now);
      if (a == "1") {
        lastConnect = now;
        mesh.connect();
      } else {
        mesh.synced = false;
      }
    } else if (what == "set") {
      int slot = slotOf(a);
      const RadioField *f = fieldOf(slot, b);
      put(c.set(slot, *f, parse(*f, v)));
    } else if (what == "get") {
      int slot = slotOf(a);
      RadioValue x = c.original(slot, *fieldOf(slot, b));
      say = std::to_string(int64_t(x.n)) + " " + hex(x.s);
    } else if (what == "save") {
      c.save(now);
    } else if (what == "cancel") {
      c.cancel();
    } else if (what == "old") {
      c.useOldValues();
    } else if (what == "restore") {
      c.restoreNomad(a == "1");
    } else if (what == "add") {
      put(c.addChannel(atoi(a.c_str()), b, unhex(v)));
    } else if (what == "remove") {
      put(c.removeChannel(atoi(a.c_str())));
    } else if (what == "precision") {
      put(c.setPrecision(atoi(a.c_str()), atoi(b.c_str())));
    } else if (what == "mute") {
      put(c.setMuted(atoi(a.c_str()), b == "1"));
    } else if (what == "link") {
      say = c.channelLink(atoi(a.c_str()));
    } else if (what == "last") {
      say = hex(c.lastKnown());
    } else if (what == "load") {
      c.loadLastKnown(unhex(a));
    } else if (what == "fields") {                      // slot field type limit lock
      for (int s = 0; s < SLOT_COUNT; s++) {
        std::string n = s == SLOT_OWNER ? "owner" : s >= SLOT_CHANNEL ? "ch" + std::to_string(s - SLOT_CHANNEL) : std::string(RADIO_SECTIONS[s].kind == RS_MODULE ? "m." : "c.") + RADIO_SECTIONS[s].name;
        for (const RadioField *f : slotFields(s)) {
          std::cout << "f " << n << " " << f->name << " " << int(f->type) << " " << int(f->limit) << " " << f->many << " " << int(f->parent) << " " << (lockReason(s, *f) ? 1 : 0);
          for (int i = 0; i < f->choiceCount; i++) {
            std::cout << " " << f->choices[i].value;
          }
          std::cout << "\n";
        }
      }
    }
    std::cout << "= " << int(c.step) << " " << c.live() << " " << c.overdue << " " << c.refused << " " << c.diffs.size() << " " << c.powerBad() << " " << (c.advancedReadOnly() ? 1 : 0) << " " << c.changesMesh() << " "
              << c.changed() << "|" << say << "|" << c.why << std::endl;
  }
}
