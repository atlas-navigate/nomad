// Everything the Scanner has heard: Bluetooth, Wi-Fi, mesh radios and drones. It only listens. Nothing is saved, and leaving the
// Scanner clears it.
#pragma once
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "ble_parse.h"
#include "mesh_client.h"
#define ODID_DISABLE_PRINTF
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wstringop-truncation"
#include "opendroneid/opendroneid.c"
#pragma GCC diagnostic pop
#undef ENABLE_DEBUG
#include "wifi_manager.h"
namespace nomad {
enum FoundKind : uint8_t { F_BLUETOOTH, F_WIFI, F_NETDEVICE, F_MESH, F_DRONE };
struct Found {
  FoundKind kind = F_BLUETOOTH;
  std::string key, name, type, maker, extra;            // extra: address, channel and so on, as "Name\tvalue\n"
  bool tracker = false;
  float signal = -200;                                  // dBm, smoothed. -200: unknown
  float snr = 0;
  int hops = -1;
  uint32_t heard = 0;                                   // running milliseconds
  int32_t age = 0;                                      // seconds since then
  int8_t past[60] = {};                                 // the signal in the last 60 seconds, newest first. 0: nothing heard
  int8_t newest = 0;
  std::shared_ptr<ODID_UAS_Data> drone;
};
struct ScanHal {
  std::function<void(bool)> bluetooth;                  // listen or stop. Must not wait
  std::function<int()> bluetoothState;                  // 0 starting, 1 works, 2 did not start
  std::function<void()> lookUp;                         // ask the joined network which devices announce themselves. Must not wait
};

class Scanner {
 public:
  static constexpr size_t MOST = 200;
  ScanHal hal;
  std::vector<std::unique_ptr<Found>> all;              // strongest first
  std::string focus;                                    // the one that is open
  bool running = false;
  bool changed = false;

  Found *find(const std::string &key) {
    for (auto &f : all) {
      if (f->key == key) {
        return f.get();
      }
    }
    return nullptr;
  }
  void heardBluetooth(const uint8_t addr[6], bool random, int rssi, const uint8_t *data, size_t n, uint32_t ms) {
    if (!running) {
      return;
    }
    Advert a = parseAdvert(data, n);
    char at[20];
    snprintf(at, 20, "%02X:%02X:%02X:%02X:%02X:%02X", addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
    Found &f = need(std::string("b") + at, a.drone ? F_DRONE : F_BLUETOOTH);
    if (!a.name.empty()) {
      f.name = a.name;
    }
    if (!a.type.empty() && (!f.tracker || a.tracker)) {
      f.type = a.type;
      f.tracker = a.tracker;
    }
    if (a.company >= 0) {
      f.maker = companyName(a.company);
    }
    f.extra = std::string("Address\t") + at + "\n" + (random ? "Address type\tRandom, changes now and then\n" : "");
    signal(f, rssi, ms);
    if (a.drone) {
      f.kind = F_DRONE;
      f.type = "Drone";
      if (!f.drone) {
        f.drone = std::make_shared<ODID_UAS_Data>();
        odid_initUasData(f.drone.get());
      }
      decodeOpenDroneID(f.drone.get(), a.drone);
      std::string id = droneId(*f.drone);
      if (!id.empty()) {
        f.name = id;
        all.erase(std::remove_if(all.begin(), all.end(), [&](const std::unique_ptr<Found> &o) { return o.get() != &f && o->kind == F_DRONE && o->name == id; }), all.end());      // the same drone with a new address
      }
    }
  }
  void heardDevice(const std::string &name, const std::string &type, const std::string &address, uint32_t ms) {         // on the joined network
    if (!running || name.empty()) {
      return;
    }
    Found &f = need("n" + name + address, F_NETDEVICE);
    f.name = name;
    if (f.type.empty()) {
      f.type = type;
    }
    f.extra = address.empty() ? "" : "Network address\t" + address + "\n";
    f.heard = ms;
  }

  // From App::tick. open: the Scanner is on a lit screen.
  void tick(uint32_t ms, uint32_t now, bool open, WifiManager *wifi, bool joined, const std::vector<MeshNode> &nodes, uint32_t me) {
    if (!open) {
      stop();
      return;
    }
    if (!running) {
      running = true;
      turn_ = BLUE;
      since_ = ms;
      lookedAt_ = ms - 60000;
      second_ = ms - 1000;
      listen(true);
    }
    turns(ms, wifi, joined);
    if (ms - second_ < 1000) {
      return;
    }
    second_ = ms;
    changed = true;
    mesh(ms, now, nodes, me);
    for (auto &f : all) {
      std::copy_backward(f->past, f->past + 59, f->past + 60);
      f->past[0] = f->newest;
      f->newest = 0;
      if (f->kind != F_MESH) {
        f->age = int32_t(ms - f->heard) / 1000;
      }
    }
    all.erase(std::remove_if(all.begin(), all.end(), [&](const std::unique_ptr<Found> &f) { return f->kind != F_MESH && f->age > (f->kind == F_BLUETOOTH || f->kind == F_WIFI ? 120 : 300) && f->key != focus; }), all.end());
    if (++sorted_ >= 2) {                               // not more often, or a row moves away under the finger
      sorted_ = 0;
      std::stable_sort(all.begin(), all.end(), [](const std::unique_ptr<Found> &a, const std::unique_ptr<Found> &b) {
        int x = int(a->signal) / 4, y = int(b->signal) / 4;
        return x != y ? x > y : a->age / 30 < b->age / 30;
      });
    }
  }
  void stop() {
    if (!running) {
      return;
    }
    running = false;
    listen(false);
    all.clear();
    all.shrink_to_fit();
    focus.clear();
    wifiId_ = 0;
  }

  static std::string droneId(const ODID_UAS_Data &d) {
    for (int i = 0; i < ODID_BASIC_ID_MAX_MESSAGES; i++) {
      if (d.BasicIDValid[i] && d.BasicID[i].UASID[0]) {
        std::string s;
        for (const char *c = d.BasicID[i].UASID; *c && s.size() < ODID_ID_SIZE; c++) {
          if (*c > 32 && *c < 127) {
            s += *c;
          }
        }
        return s;
      }
    }
    return "";
  }

 private:
  enum Turn : uint8_t { BLUE, WIFI_ASK, WIFI_WAIT } turn_ = BLUE;
  uint32_t since_ = 0, lookedAt_ = 0, second_ = 0, wifiId_ = 0;
  int sorted_ = 0;
  bool listening_ = false;

  void listen(bool on) {
    if (on != listening_ && hal.bluetooth) {
      hal.bluetooth(on);
    }
    listening_ = on;
  }
  // Bluetooth and Wi-Fi share one antenna, so they take turns: ten seconds of Bluetooth, then one look at Wi-Fi.
  void turns(uint32_t ms, WifiManager *wifi, bool joined) {
    Found *f = focus.empty() ? nullptr : find(focus);
    const bool onlyBlue = f && (f->kind == F_BLUETOOTH || f->kind == F_DRONE), onlyWifi = f && f->kind == F_WIFI;
    if (turn_ == BLUE) {
      if (joined && hal.lookUp && ms - lookedAt_ >= 60000) {
        lookedAt_ = ms;
        hal.lookUp();
      }
      if (wifi && !onlyBlue && ms - since_ >= (onlyWifi ? 1500 : 10000)) {
        listen(false);
        turn_ = WIFI_ASK;
        since_ = ms;
      }
    } else if (turn_ == WIFI_ASK) {
      if (ms - since_ >= 100) {                         // time for Bluetooth to stop
        wifiId_ = wifi->scan(WifiManager::SCANNER);
        turn_ = WIFI_WAIT;
        since_ = ms;
      }
    } else {
      std::vector<WifiSeen> seen;
      WifiEnd end;
      bool over = wifi->done(wifiId_, &end, &seen);
      if (over && end == WifiEnd::OK) {
        for (auto &w : seen) {
          network(w, ms);
        }
      }
      if (over || ms - since_ > 30000) {
        turn_ = BLUE;
        since_ = ms;
        listen(!onlyWifi);
      }
    }
  }
  Found &need(const std::string &key, FoundKind kind) {
    if (Found *f = find(key)) {
      return *f;
    }
    if (all.size() >= MOST) {                           // the one that was heard longest ago makes room
      size_t old = 0;
      for (size_t i = 1; i < all.size(); i++) {
        if (all[i]->key != focus && (all[old]->key == focus || all[i]->age > all[old]->age)) {
          old = i;
        }
      }
      all.erase(all.begin() + old);
    }
    all.push_back(std::make_unique<Found>());
    all.back()->key = key;
    all.back()->kind = kind;
    return *all.back();
  }
  static void signal(Found &f, int rssi, uint32_t ms) {
    rssi = std::clamp(rssi, -127, -1);
    f.signal = f.signal < -190 ? rssi : f.signal + (rssi - f.signal) * .3f;
    f.newest = int8_t(rssi);
    f.heard = ms;
    f.age = 0;
  }
  void network(const WifiSeen &w, uint32_t ms) {
    char at[20], b[8];
    snprintf(at, 20, "%02X:%02X:%02X:%02X:%02X:%02X", w.bssid[0], w.bssid[1], w.bssid[2], w.bssid[3], w.bssid[4], w.bssid[5]);
    Found &f = need("w" + (w.ssid.empty() ? std::string(at) : w.ssid), F_WIFI);
    f.name = w.ssid;
    f.type = w.ssid.empty() ? "Hidden Wi-Fi network" : "Wi-Fi network";
    snprintf(b, 8, "%d", w.channel);
    f.extra = std::string("Password\t") + (w.kind == WifiKind::OPEN ? "None, open" : w.kind == WifiKind::LOGIN ? "Needs a user name" : "Yes") + "\nChannel\t" + b + "\nAddress\t" + at + "\n";
    signal(f, w.rssi, ms);
  }
  void mesh(uint32_t ms, uint32_t now, const std::vector<MeshNode> &nodes, uint32_t me) {
    for (auto &n : nodes) {
      if (n.num == me || !n.num) {
        continue;
      }
      char id[12];
      snprintf(id, 12, "!%08x", (unsigned)n.num);
      Found &f = need(std::string("m") + id, F_MESH);
      f.name = n.longName.empty() ? id : n.longName;
      f.type = "Mesh radio";
      f.hops = n.hops;
      f.snr = n.snr;
      f.age = now && n.heard && now > n.heard ? int32_t(now - n.heard) : now && n.heard ? 0 : -1;
      bool fresh = f.heard != n.heard;
      f.heard = n.heard;
      if (n.hops == 0 && n.snr != 0) {                  // the signal of a relayed message would be the relay's
        f.signal = -117 + n.snr;                        // about right: LoRa noise is near -117 dBm
        if (fresh) {
          f.newest = int8_t(std::clamp(f.signal, -127.f, -1.f));
        }
      } else {
        f.signal = -200;
      }
      f.extra = std::string("Number\t") + id + "\n" + (n.battery > 0 ? "Battery\t" + (n.battery > 100 ? std::string("Plugged in") : std::to_string(n.battery) + "%") + "\n" : "");
    }
  }
};
}  // namespace nomad
