// The Scanner: reading advertisements, drones, taking turns with Wi-Fi, and forgetting everything on leaving.
#include <random>
#include "../firmware/core/scanner.h"
#include "check.h"
using namespace nomad;
typedef std::vector<uint8_t> Bytes;
static Advert parse(const Bytes &b) { return parseAdvert(b.data(), b.size()); }

int main() {
  ok(std::string(companyName(0x004C)) == "Apple" && std::string(companyName(6)) == "Microsoft" && !*companyName(0xFFFE) && !*companyName(-1), "makers by their number");
  int unordered = 0;
  for (int i = 1; i < COMPANY_COUNT; i++) {
    unordered += COMPANY_ID[i] <= COMPANY_ID[i - 1];
  }
  ok(!unordered && *companyName(COMPANY_ID[COMPANY_COUNT - 1]), "the maker table is in order and complete");

  Advert a = parse({2, 1, 6, 5, 9, 'N', 'o', 0xC3, 'x', 3, 0xFF, 0x4C, 0});
  ok(a.name == "Nox" && a.company == 0x4C && !a.tracker, "name and maker");
  Bytes tag = {0x1E, 0xFF, 0x4C, 0x00, 0x12, 0x19};
  tag.resize(31);
  ok(parse(tag).tracker, "an AirTag away from its owner is a tracker");
  ok(!parse({6, 0xFF, 0x4C, 0, 0x12, 2, 0}).tracker, "one that is with its owner is not");
  ok(parse({3, 3, 0xED, 0xFE}).tracker && parse({3, 3, 0x5A, 0xFD}).tracker && parse({5, 0x16, 0xB2, 0xFC, 1, 0}).tracker && parse({4, 0x16, 0xAA, 0xFE, 0x40}).tracker, "Tile, Samsung, the shared standard and Google");
  ok(!parse({4, 0x16, 0xAA, 0xFE, 0x10}).tracker, "an ordinary beacon is not a tracker");

  std::mt19937 rnd(2);
  for (int i = 0; i < 300000; i++) {                    // any bytes at all
    Bytes b(rnd() % 32);
    for (auto &x : b) {
      x = rnd() % 4 ? rnd() % 32 : rnd();
    }
    std::vector<uint8_t> exact(b);                      // no spare room behind it
    parseAdvert(exact.data(), exact.size());
  }
  ok(true, "random advertisements never crash");

  // Taking turns, with a pretend Wi-Fi manager behind it.
  bool blue = false, scanning = false, listenOnly = false, bothOn = false;
  int scans = 0, joins = 0, looks = 0;
  uint32_t ms = 1000, scanBegan = 0;
  WifiHal h;
  h.startScan = [&](bool quiet) {
    scanning = true;
    listenOnly = quiet;
    bothOn |= blue;
    scanBegan = ms;
    scans++;
    return true;
  };
  h.scanned = [&](std::vector<WifiSeen> &v) {
    if (ms - scanBegan < 1800) {
      return -1;
    }
    scanning = false;
    WifiSeen s;
    s.ssid = "Net";
    s.rssi = -50;
    v = {s};
    return 0;
  };
  h.begin = [&](const Net &) { joins++; };
  h.leave = [&] { joins++; };
  h.state = [] {
    WifiState s;
    s.joined = s.address = true;
    s.ssid = "Atlas";
    return s;
  };
  h.save = [](const std::string &) {};
  WifiManager w(h);
  Scanner s;
  s.hal.bluetooth = [&](bool on) {
    blue = on;
    bothOn |= on && scanning;
  };
  s.hal.bluetoothState = [] { return 1; };
  s.hal.lookUp = [&] { looks++; };
  std::vector<MeshNode> nodes(3);
  nodes[0].num = 1;                                     // NOMAD's own radio
  nodes[1].num = 2;
  nodes[1].hops = 0;
  nodes[1].snr = 7;
  nodes[1].heard = 1000000;
  nodes[2].num = 3;
  nodes[2].hops = 2;
  nodes[2].heard = 999000;
  int blueMs = 0;
  auto run = [&](int seconds, bool open) {
    for (int i = 0; i < seconds * 20; i++) {
      ms += 50;
      w.poll(ms);
      s.tick(ms, 1000060, open, &w, true, nodes, 1);
      blueMs += blue ? 50 : 0;
    }
  };
  uint8_t addr[6] = {1, 2, 3, 4, 5, 6};
  Bytes plain = {2, 1, 6};
  s.heardBluetooth(addr, false, -60, plain.data(), plain.size(), ms);
  ok(s.all.empty() && !blue, "nothing is heard or kept before the Scanner is open");
  run(60, true);
  printf("      in 60 s: %d Wi-Fi looks, Bluetooth %d s, %d network questions\n", scans, blueMs / 1000, looks);
  ok(scans >= 4 && blueMs > 40000 && looks == 1, "it takes turns");
  ok(!bothOn, "Bluetooth and Wi-Fi never listen at the same time");
  ok(listenOnly && !joins, "Wi-Fi is only listened to, and the network NOMAD is on is never left");
  Found *near = s.find("m!00000002"), *far = s.find("m!00000003");
  ok(near && far && !s.find("m!00000001") && near->age == 60 && far->age == 1060 && far->hops == 2 && far->signal < -190, "mesh radios with hops and age, without NOMAD's own");
  ok(s.find("wNet") && s.all[0]->key == "wNet", "the strongest is first");

  // A drone, one message at a time as the ordinary Bluetooth signal has it.
  ODID_UAS_Data u;
  odid_initUasData(&u);
  u.BasicID[0].UAType = ODID_UATYPE_AEROPLANE;
  u.BasicID[0].IDType = ODID_IDTYPE_SERIAL_NUMBER;
  strcpy(u.BasicID[0].UASID, "DRONE12345");
  u.Location.Status = ODID_STATUS_AIRBORNE;
  u.Location.Latitude = 38.9;
  u.Location.Longitude = -77.03;
  u.Location.Height = 100;
  u.Location.SpeedHorizontal = 12;
  ODID_BasicID_encoded id;
  ODID_Location_encoded where;
  encodeBasicIDMessage(&id, &u.BasicID[0]);
  encodeLocationMessage(&where, &u.Location);
  auto drone = [&](uint8_t who, const void *m) {
    Bytes v = {29, 0x16, 0xFA, 0xFF, 0x0D, 7};
    v.resize(31);
    memcpy(v.data() + 6, m, 25);
    v[0] = v.size() - 1;
    addr[0] = who;
    s.heardBluetooth(addr, true, -70, v.data(), v.size(), ms);
  };
  drone(9, &where);
  drone(9, &id);
  Found *d = s.find("b06:05:04:03:02:09");
  ok(d && d->kind == F_DRONE && d->name == "DRONE12345" && d->drone->LocationValid && std::fabs(d->drone->Location.Latitude - 38.9) < 1e-5 && std::fabs(d->drone->Location.Height - 100) < 1 && std::fabs(d->drone->Location.SpeedHorizontal - 12) < .5, "a drone's ID, position, height and speed");
  drone(10, &id);
  int same = 0;
  for (auto &f : s.all) {
    same += f->name == "DRONE12345";
  }
  ok(same == 1, "the same drone with a new address is shown once");

  // Far too many devices, random drone messages, and old ones going away.
  for (int i = 0; i < 5000; i++) {
    addr[1] = rnd();
    addr[2] = rnd();
    s.heardBluetooth(addr, true, -int(rnd() % 100), plain.data(), plain.size(), ms);
    Bytes junk(25);
    for (auto &x : junk) {
      x = rnd();
    }
    drone(rnd(), junk.data());
  }
  ok(s.all.size() <= Scanner::MOST, "the list has a limit");
  run(130, true);
  int blueLeft = 0;
  for (auto &f : s.all) {
    blueLeft += f->kind == F_BLUETOOTH;
  }
  ok(!blueLeft, "what is silent for two minutes goes away");
  s.focus = "wNet";
  int before = scans;
  run(20, true);
  ok(scans - before >= 4, "an open Wi-Fi network is looked at more often");
  run(1, false);
  ok(s.all.empty() && !blue && !s.running, "leaving stops it and clears everything");
  before = scans;
  run(30, false);
  ok(scans == before, "and nothing runs afterwards");
  return bad != 0;
}
