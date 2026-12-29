// NOMAD on the ESP32-P4: connects the portable core (../core) to the screen, card, GPS, mesh radio and Wi-Fi.
// Compiles for the ESP32-P4, but NOT YET RUN ON HARDWARE. The core is tested on a PC (see ../../sim); this file is the bring-up work.
#include <Arduino.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_heap_caps.h>
#include <esp_sntp.h>
#include <mbedtls/base64.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/pkcs5.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ssl.h>
#include <atomic>
#include <mutex>
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/sdmmc_host.h"
#include "driver/uart.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp32-hal-hosted.h"
#include "miniz.h"
#include "sd_pwr_ctrl_by_on_chip_ldo.h"
#include "sdmmc_cmd.h"
#include "../core/app.h"
#include "../core/radio_wire.h"
#include "../core/chachapoly.h"
#include "../core/ublox.h"
#include "pins.h"
extern "C" {
#include "board_p4.h"
}
using namespace nomad;
SET_LOOP_TASK_STACK_SIZE(32 * 1024);                                          // routing, drawing and the compass setup all run in loop()

static void *psram(size_t n) { return heap_caps_aligned_alloc(128, (n + 127) & ~size_t(127), MALLOC_CAP_SPIRAM); }

// ---------------------------------------------------------------- gzip (miniz)
namespace nomad {
bool gunzip(const uint8_t *in, size_t n, std::vector<uint8_t> &out, size_t maxOut) {
  if (n < 18 || in[0] != 0x1F || in[1] != 0x8B || in[2] != 8) return false;
  uint8_t fl = in[3]; size_t p = 10; if (fl & 4) p += 2 + in[p] + (in[p + 1] << 8); if (fl & 8) while (p < n && in[p++]); if (fl & 16) while (p < n && in[p++]); if (fl & 2) p += 2; if (p + 8 >= n) return false;
  uint32_t size; memcpy(&size, in + n - 4, 4); if (!size || size > maxOut) return false; out.resize(size);
  tinfl_decompressor *d = (tinfl_decompressor *)malloc(sizeof(tinfl_decompressor)); if (!d) return false; tinfl_init(d); size_t il = n - p - 8, ol = size;
  tinfl_status s = tinfl_decompress(d, in + p, &il, out.data(), out.data(), &ol, TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF); free(d); return s == TINFL_STATUS_DONE && ol == size;
}
}

// ---------------------------------------------------------------- microSD, raw sectors
static sdmmc_card_t sd; static uint8_t *sdBuf; static std::mutex sdLock; static uint32_t sdStart = 0; constexpr size_t SD_BUF = 64 * 1024;
static bool sdRead(uint64_t off, void *dst, size_t n) {
  std::lock_guard<std::mutex> g(sdLock); uint8_t *d = (uint8_t *)dst;
  while (n) { uint32_t in = off % 512; size_t m = std::min<size_t>(n, SD_BUF - in), sec = (in + m + 511) / 512; bool ok = false; for (int t = 0; t < 3 && !ok; t++) ok = sdmmc_read_sectors(&sd, sdBuf, sdStart + off / 512, sec) == ESP_OK; if (!ok) return false; memcpy(d, sdBuf + in, m); d += m; off += m; n -= m; }
  return true;
}
static bool sdBegin() {
  static sd_pwr_ctrl_handle_t pwr; sd_pwr_ctrl_ldo_config_t ldo = {.ldo_chan_id = 4}; if (sd_pwr_ctrl_new_on_chip_ldo(&ldo, &pwr) != ESP_OK) return false;
  sdBuf = (uint8_t *)heap_caps_aligned_alloc(128, SD_BUF, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA); if (!sdBuf) return false;
  sdmmc_host_t h = SDMMC_HOST_DEFAULT(); h.slot = SDMMC_HOST_SLOT_0; h.max_freq_khz = SDMMC_FREQ_HIGHSPEED; h.pwr_ctrl_handle = pwr;
  sdmmc_slot_config_t s = SDMMC_SLOT_CONFIG_DEFAULT(); s.width = 4; s.clk = GPIO_NUM_43; s.cmd = GPIO_NUM_44; s.d0 = GPIO_NUM_39; s.d1 = GPIO_NUM_40; s.d2 = GPIO_NUM_41; s.d3 = GPIO_NUM_42; s.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
  sdmmc_host_init(); if (sdmmc_host_init_slot(SDMMC_HOST_SLOT_0, &s) != ESP_OK || sdmmc_card_init(&h, &sd) != ESP_OK) return false;
  uint8_t mbr[512]; sdStart = 0; if (!sdRead(0, mbr, 512) || mbr[510] != 0x55 || mbr[511] != 0xAA) return false; for (int i = 0; i < 4; i++) { const uint8_t *e = mbr + 446 + 16 * i; if (e[4] == 0xDA) { memcpy(&sdStart, e + 8, 4); return true; } } return false;
}

// ---------------------------------------------------------------- shared objects
static Router router; static TileMap tiles; static MeshClient meshc; static App *app; static Nmea nmea; static Preferences prefs;
static HardwareSerial GpsPort(1), MeshPort(2); static std::mutex linkLock; static AtlasLink *link_;
struct ToMesh { uint32_t to; std::string d; }; static std::vector<ToMesh> outMesh; static std::vector<std::pair<uint32_t, std::string>> inMesh; static volatile int pairAsk = 0; static Status fromLink; static std::string linkToast; static bool linkNews = false;   // 1 pair, 2 forget
static uint32_t idleAt = 0; static bool screenOn = true; 
static Clock wallClock;                                 // used by loop() only
static std::atomic<uint32_t> atlasTime{0}, netTime{0};  // fresh answers for it
static RadioConfig *radioCfg;
static void meshLetGo();                                // the wire into the mesh radio: before a restart or any firmware update
static void meshTakeBack();                             // when that update did not happen
#include "wifi_radio.h"
#include "updater.h"
#include "ble_radio.h"

// ---------------------------------------------------------------- HTTPS with ATLAS's pinned key
static std::string b64url(const uint8_t *d, size_t n) { uint8_t o[64]; size_t l = 0; mbedtls_base64_encode(o, sizeof o, &l, d, n); std::string s((char *)o, l); for (auto &c : s) if (c == '+') c = '-'; else if (c == '/') c = '_'; while (!s.empty() && s.back() == '=') s.pop_back(); return s; }
static Http https(const std::string &ip, const char *method, const std::string &path, const std::string &body, const std::string &bearer, const std::string &pin, uint32_t timeout) {
  Http r; mbedtls_net_context net; mbedtls_ssl_context ssl; mbedtls_ssl_config conf; static mbedtls_entropy_context ent; static mbedtls_ctr_drbg_context rng; static bool seeded = false; if (!seeded) { mbedtls_entropy_init(&ent); mbedtls_ctr_drbg_init(&rng); if (mbedtls_ctr_drbg_seed(&rng, mbedtls_entropy_func, &ent, (const uint8_t *)"nomad", 5)) return r; seeded = true; }
  mbedtls_net_init(&net); mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&conf); uint32_t t0 = millis();
  do {
    { WiFiClient probe; if (!probe.connect(ip.c_str(), 443, std::min<uint32_t>(timeout, 3000))) break; probe.stop(); }      // fails fast when nobody is there
    if (mbedtls_net_connect(&net, ip.c_str(), "443", MBEDTLS_NET_PROTO_TCP) || mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)) break;
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_NONE);                                                          // identity is checked below, against the pin, before anything is sent
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &rng); mbedtls_ssl_conf_read_timeout(&conf, timeout); if (mbedtls_ssl_setup(&ssl, &conf)) break; mbedtls_ssl_set_hostname(&ssl, nullptr); mbedtls_ssl_set_bio(&ssl, &net, mbedtls_net_send, nullptr, mbedtls_net_recv_timeout);
    int e; while ((e = mbedtls_ssl_handshake(&ssl)) == MBEDTLS_ERR_SSL_WANT_READ || e == MBEDTLS_ERR_SSL_WANT_WRITE) {} if (e) break;
    const mbedtls_x509_crt *crt = mbedtls_ssl_get_peer_cert(&ssl); if (!crt) break; uint8_t sum[32]; mbedtls_sha256(crt->pk_raw.p, crt->pk_raw.len, sum, 0); std::string got = b64url(sum, 32); if (!pin.empty() && got != pin) { log_w("ATLAS key mismatch: refused"); break; } if (pin.empty() && !bearer.empty()) break;      // never send the token to an unpinned peer
    std::string q = std::string(method) + " " + path + " HTTP/1.1\r\nHost: " + ip + "\r\nConnection: close\r\n"; if (!bearer.empty()) q += "Authorization: Bearer " + bearer + "\r\n"; if (!body.empty()) q += "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n"; else if (*method == 'P') q += "Content-Length: 0\r\n"; q += "\r\n" + body;
    size_t w = 0; while (w < q.size()) { int k = mbedtls_ssl_write(&ssl, (const uint8_t *)q.data() + w, q.size() - w); if (k <= 0) break; w += k; } if (w < q.size()) break;
    std::string a; uint8_t b[1024]; while (a.size() < 65536 && millis() - t0 < timeout + 5000) { int k = mbedtls_ssl_read(&ssl, b, sizeof b); if (k <= 0) break; a.append((char *)b, k); } size_t h = a.find("\r\n\r\n"); if (h == std::string::npos || a.size() < 12) break; r.status = atoi(a.c_str() + 9); r.body = a.substr(h + 4);
    size_t dt = a.find("\r\nDate: "); if (!pin.empty() && dt != std::string::npos && dt < h) atlasTime = r.date = httpDate(a.c_str() + dt + 8);      // only the pinned ATLAS may set the clock
    if (a.substr(0, h).find("chunked") != std::string::npos) { std::string o; size_t p = 0; while (p < r.body.size()) { size_t n = strtoul(r.body.c_str() + p, nullptr, 16); p = r.body.find("\r\n", p); if (!n || p == std::string::npos) break; o += r.body.substr(p + 2, n); p += n + 4; } r.body = o; }
  } while (false);
  mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&conf); mbedtls_net_free(&net); return r;
}
static bool aead(const std::string &k, const std::string &n, const std::string &a, const std::string &in, std::string &out, bool seal) { return chachapoly(k, n, a, in, out, seal); }
#include "atlas_screen.h"

// ---------------------------------------------------------------- ATLAS task (own core, may block)
static AtlasHal hal() {
  AtlasHal h; h.ms = [] { return (uint32_t)millis(); }; h.linked = [] { return WiFi.status() == WL_CONNECTED; }; h.ssid = [] { return WiFi.status() == WL_CONNECTED ? std::string(WiFi.SSID().c_str()) : std::string(); };
  h.scan = [] {
    std::vector<WifiSeen> seen;
    std::vector<std::string> names;
    wifiWait(wifi->scan(WifiManager::ATLAS), 30000, &seen);
    for (auto &n : seen) {
      names.push_back(n.ssid);
    }
    return names;
  };
  h.join = [](const Net &n, uint32_t ms) { return wifiWait(wifi->join(WifiManager::ATLAS, n, ms), ms + 20000) == WifiEnd::OK; };
  h.held = [] { return wifi->held(); };
  h.resolve = [](const std::string &host) { std::string s = host.substr(0, host.rfind(".local")); IPAddress ip = MDNS.queryHost(s.c_str(), 2000); return ip == IPAddress() ? std::string() : std::string(ip.toString().c_str()); };
  h.beacon = [](uint32_t ms) { WiFiUDP u; std::string r; if (!u.begin(5050)) return r; IPAddress bc = WiFi.localIP(); IPAddress m = WiFi.subnetMask(); for (int i = 0; i < 4; i++) bc[i] |= ~m[i]; u.beginPacket(bc, 5050); u.write((const uint8_t *)"ATLAS-DISCOVER", 14); u.endPacket(); uint32_t t = millis(); while (millis() - t < ms) { int n = u.parsePacket(); if (n > 0) { std::string b(n, 0); u.read((uint8_t *)&b[0], n); if (b[0] == '{') { r = b; break; } } delay(20); } u.stop(); return r; };
  h.https = https; h.aead = aead; h.random = [](uint8_t *p, size_t n) { esp_fill_random(p, n); }; h.mesh = [](uint32_t to, const std::string &d) { std::lock_guard<std::mutex> g(linkLock); outMesh.push_back({to, d}); }; h.save = [](const std::string &s) { prefs.putString("atlas", s.c_str()); }; h.log = [](const std::string &s) { log_i("ATLAS: %s", s.c_str()); }; return h;
}
static void publish(const char *msg = "") { std::lock_guard<std::mutex> g(linkLock); Status &s = fromLink; linkNews = true; if (*msg) linkToast = msg; s.atlas = link_->state; s.atlasName = link_->name; s.atlasHost = link_->host; s.pairCode = link_->code; s.atlasWifi = WiFi.SSID().c_str(); if (atlasView) { bool on = link_->state == AtlasLink::ONLINE; atlasView->target(on ? link_->lastIp : "", on ? link_->token : "", on ? link_->pin : ""); } }
static Net atlasHotspot() {                                                  // factory hotspot: "atlas-xxxxxxxxx.local", password is the code in the name
  std::vector<WifiSeen> seen;
  wifiWait(wifi->scan(WifiManager::USER), 30000, &seen);
  for (auto &n : seen) {
    const std::string &s = n.ssid;
    if (s.rfind("atlas-", 0) == 0 && s.size() > 12 && s.rfind(".local") == s.size() - 6) {
      return {s, s.substr(6, s.size() - 12)};
    }
  }
  return {};
}
static void linkTask(void *) {
  AtlasLink link(hal()); link_ = &link; while (!wifiReady) delay(50); String saved = prefs.getString("atlas", ""); if (saved.length()) link.load(saved.c_str());
  for (;;) {
    { std::lock_guard<std::mutex> g(linkLock); char b[12]; snprintf(b, 12, "!%08x", (unsigned)meshc.me); if (meshc.me) link.myNode = b; }
    std::vector<std::pair<uint32_t, std::string>> in; { std::lock_guard<std::mutex> g(linkLock); in.swap(inMesh); } for (auto &m : in) link.onMesh(m.first, m.second);
    if (pairAsk == 1) { pairAsk = 0; wifi->followAtlas(); Net n = atlasHotspot(); if (n.ssid.empty() || !link.ask(n, "NOMAD")) publish("Atlas not found. Turn on its hotspot"); else publish(); } else if (pairAsk == 2) { pairAsk = 0; link.forget(); std::string on = WiFi.SSID().c_str(); if (!wifi->held() && !wifi->knows(on)) wifi->forget(on); }
    uint32_t wait; if (link.state == AtlasLink::WAIT_APPROVAL) { int r = link.pollApproval(); if (r < 0) publish("Atlas said no"); wait = 1500; } else wait = link.step(); publish();
    for (uint32_t t = millis(); millis() - t < wait && !pairAsk;) { { std::lock_guard<std::mutex> g(linkLock); if (!inMesh.empty()) break; } delay(50); }
  }
}

// ---------------------------------------------------------------- messages survive a power-off
static void takSaveMessages();
static void saveMessages() { File f = LittleFS.open("/msgs.new", "w"); if (!f) return; size_t k = meshc.msgs.size() > 100 ? meshc.msgs.size() - 100 : 0; for (size_t i = k; i < meshc.msgs.size(); i++) { auto &m = meshc.msgs[i]; uint32_t h[6] = {m.from, m.to, m.id, m.time, uint32_t(m.channel | m.state << 8 | m.unread << 16), (uint32_t)m.text.size()}; f.write((uint8_t *)h, 24); f.write((const uint8_t *)m.text.data(), m.text.size()); } f.close(); LittleFS.rename("/msgs.new", "/msgs"); takSaveMessages(); }
static void loadMessages() { File f = LittleFS.open("/msgs", "r"); uint32_t h[6]; while (f && f.read((uint8_t *)h, 24) == 24 && h[5] < 300) { MeshMsg m; m.from = h[0]; m.to = h[1]; m.id = h[2]; m.time = h[3]; m.channel = h[4] & 255; m.state = MeshMsg::S(h[4] >> 8 & 255); m.unread = h[4] >> 16 & 1; m.text.resize(h[5]); if (h[5] && f.read((uint8_t *)&m.text[0], h[5]) != (int)h[5]) break; meshc.msgs.push_back(m); } }

// ---------------------------------------------------------------- compass and motion chip (LSM303AGR), on the touch driver's bus
static i2c_master_dev_handle_t accDev, magDev; static bool motionOk = false;
static bool regW(i2c_master_dev_handle_t d, uint8_t r, uint8_t v) { uint8_t b[2] = {r, v}; return i2c_master_transmit(d, b, 2, 20) == ESP_OK; }
static bool regR(i2c_master_dev_handle_t d, uint8_t r, uint8_t *o, size_t n) { return i2c_master_transmit_receive(d, &r, 1, o, n, 20) == ESP_OK; }
static void motionBegin() {
  i2c_master_bus_handle_t bus; if (i2c_master_get_bus_handle(I2C_NUM_0, &bus) != ESP_OK) return; i2c_device_config_t dc = {}; dc.dev_addr_length = I2C_ADDR_BIT_LEN_7; dc.scl_speed_hz = 400000; dc.device_address = 0x19; if (i2c_master_bus_add_device(bus, &dc, &accDev) != ESP_OK) return; dc.device_address = 0x1E; if (i2c_master_bus_add_device(bus, &dc, &magDev) != ESP_OK) return;
  uint8_t a = 0, m = 0; if (!regR(accDev, 0x0F, &a, 1) || !regR(magDev, 0x4F, &m, 1) || a != 0x33 || m != 0x40) { log_w("no compass"); return; }                        // chip identity codes
  motionOk = regW(accDev, 0x20, 0x57) && regW(accDev, 0x23, 0x88) && regW(magDev, 0x60, 0x8C) && regW(magDev, 0x61, 0x02) && regW(magDev, 0x62, 0x10);                  // 100 Hz, 2 g, high resolution; compass 100 Hz with temperature and offset correction
}
static bool motionRead(V3 &a, V3 &m) {
  uint8_t b[6]; if (!regR(accDev, 0x28 | 0x80, b, 6)) return false; auto s = [&](int i) { return float(int16_t(b[i] | b[i + 1] << 8)); }; a = {s(0) / 16384, s(2) / 16384, s(4) / 16384}; if (!regR(magDev, 0x68 | 0x80, b, 6)) return false; m = {s(0) * .15f, s(2) * .15f, s(4) * .15f}; return true;             // g and microtesla
}

static void lightScreen() { board_p4_set_brightness(std::max(5, app->set.brightness * 255 / 100)); }
static void batteryEmpty();
static void wake() { idleAt = millis(); if (!screenOn) { screenOn = true; lightScreen(); app->dirty = true; if (app->power.empty) app->toast("The battery is empty. Charge NOMAD"); } }

// ---------------------------------------------------------------- what the person chose
static void loadChoices() {
  Choices &c = app->set;
  c.brightness = prefs.getUChar("bright", c.brightness);
  c.screenSecs = prefs.getUShort("screenoff", c.screenSecs);
  c.batteryMah = prefs.getUShort("mah", c.batteryMah);
  c.openAtlas = prefs.getBool("openatlas", c.openAtlas);
  c.atlasTold = prefs.getBool("atlastold", c.atlasTold);
  c.look = prefs.getUChar("look", c.look);
  c.accent = prefs.getUChar("accent", c.accent);
  c.gpsSystems = prefs.getUChar("gnss", c.gpsSystems);
  c.gpsMove = prefs.getUChar("gpsmove", c.gpsMove);
  c.chessLevel = std::min<uint8_t>(prefs.getUChar("chess", c.chessLevel), A_FRIEND);
  c.checkersLevel = std::min<uint8_t>(prefs.getUChar("checkers", c.checkersLevel), A_FRIEND);
  c.snakeBest = prefs.getUShort("snake", 0);
  c.flappyBest = prefs.getUShort("flappy", 0);
  c.zone = prefs.getUChar("zone", 0);
  app->night = prefs.getBool("night", true);
  app->st.hour24 = prefs.getBool("hour24", false);
  setZone(c.zone);
}
static void saveChoices() {
  const Choices &c = app->set;
  prefs.putUChar("bright", c.brightness);
  prefs.putUShort("screenoff", c.screenSecs);
  prefs.putUShort("mah", c.batteryMah);
  prefs.putBool("openatlas", c.openAtlas);
  prefs.putBool("atlastold", c.atlasTold);
  prefs.putUChar("look", c.look);
  prefs.putUChar("accent", c.accent);
  prefs.putUChar("gnss", c.gpsSystems);
  prefs.putUChar("gpsmove", c.gpsMove);
  prefs.putUChar("chess", c.chessLevel);
  prefs.putUChar("checkers", c.checkersLevel);
  prefs.putUShort("snake", c.snakeBest);
  prefs.putUShort("flappy", c.flappyBest);
  prefs.putUChar("zone", c.zone);
  prefs.putBool("night", app->night);
  prefs.putBool("hour24", app->st.hour24);
  lightScreen();
}
static void saveBattery() { prefs.putBytes("battery", &app->power.save, sizeof app->power.save); }
static void loadBattery() {
  BatterySave b;
  if (prefs.getBytes("battery", &b, sizeof b) == sizeof b) {
    app->power.restore(b);
  }
  app->power.capacity = app->set.batteryMah;            // not setCapacity: what was saved already belongs to this size
}
// Only NOMAD's own things. The mesh radio keeps its settings, and the map card is never written.
static void takErase();
static void eraseEverything() {
  wifi->forgetAll();
  prefs.clear();
  LittleFS.remove("/msgs");
  LittleFS.remove("/msgs.new");
  LittleFS.remove("/radio");
  LittleFS.remove("/radio.new");
  LittleFS.remove("/places");
  LittleFS.remove("/places.new");
  takErase();
  ESP.restart();                                        // lets go of the radio's wire on the way (meshLetGo)
}

// The radio's last known settings, without keys, for when its switch is off.
static void saveRadio() {
  static std::string last;
  std::string now = radioCfg->lastKnown();
  if (now == last) {
    return;
  }
  File f = LittleFS.open("/radio.new", "w");
  if (f && f.write((const uint8_t *)now.data(), now.size()) == now.size()) {
    f.close();
    LittleFS.rename("/radio.new", "/radio");
    last = now;
  }
}
static void loadRadio() {
  File f = LittleFS.open("/radio", "r");
  if (f && f.size() < 16384) {
    std::string d(f.size(), 0);
    if (f.read((uint8_t *)&d[0], d.size()) == (int)d.size()) {
      radioCfg->loadLastKnown(d);
    }
  }
}
static GainSetup gpsGain; static uint32_t gpsRestartAt = 0; static GpsSystemsSetup gpsUses;
static void gpsSetup() { for (auto &f : {gpsUseL5(app->useL5), gpsMessages(app->set.gpsMove), gpsReadGain()}) GpsPort.write(f.data(), f.size()); }
static uint32_t gpsBauds[] = {38400, 115200, 9600}; static int gpsTry = 0; static uint32_t gpsSince = 0;

// The mesh switch can cut the radio's power while NOMAD runs, and there is no resistor on the wire into the radio. RadioWire decides when that wire may be driven.
// Its task has a high priority, because loop() can be busy for a while with a route or a map tile.
static RadioWire meshWire;
static std::mutex meshWireLock;
static std::atomic<int> meshPowerNews{0};               // 1: the radio came on. -1: it went off

// The only function that changes the MESH_TX pin.
static bool meshTxPin(bool drive) {
  if (!drive) {
    gpio_config_t c = {};
    c.pin_bit_mask = 1ULL << MESH_TX;
    c.mode = GPIO_MODE_INPUT;
    c.pull_up_en = GPIO_PULLUP_DISABLE;
    c.pull_down_en = GPIO_PULLDOWN_DISABLE;
    c.intr_type = GPIO_INTR_DISABLE;
    gpio_config(&c);
    return true;
  }
  if (uart_wait_tx_done(UART_NUM_2, 0) != ESP_OK) {
    return false;                                       // old bytes are still running out of the UART, into nothing
  }
  uart_set_pin(UART_NUM_2, MESH_TX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  gpio_set_drive_capability((gpio_num_t)MESH_TX, GPIO_DRIVE_CAP_0);      // after uart_set_pin, which resets it
  gpio_set_pull_mode((gpio_num_t)MESH_TX, GPIO_FLOATING);
  return true;
}

// A radio with power holds its line high, and every byte it sends ends with a high bit. So a look that is longer than one byte (87 us) always sees it.
static bool meshLineHigh() {
  int64_t began = esp_timer_get_time();
  do {
    if (gpio_get_level((gpio_num_t)MESH_RX)) {
      return true;
    }
  } while (esp_timer_get_time() - began < 120);
  return false;
}

static void meshWireTask(void *) {
  for (;;) {
    bool high = meshLineHigh();
    int change;
    {
      std::lock_guard<std::mutex> g(meshWireLock);
      change = meshWire.poll(high, millis());
    }
    if (change) {
      meshPowerNews = change;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// Runs before every restart, and before any chip is written.
static void meshLetGo() {
  std::lock_guard<std::mutex> g(meshWireLock);
  meshWire.hold();
}
static void meshTakeBack() {
  std::lock_guard<std::mutex> g(meshWireLock);
  meshWire.resume();
}

static void meshBegin() {
  MeshPort.setRxBufferSize(4096);
  MeshPort.begin(115200, SERIAL_8N1, MESH_RX, -1);       // no TX pin
  gpio_set_pull_mode((gpio_num_t)MESH_RX, GPIO_PULLDOWN_ONLY);            // begin() turns a pull-up on, which would make a dead radio look alive
  meshc.write = [](const uint8_t *d, size_t n) {
    if (meshWire.live()) {
      MeshPort.write(d, n);
    }
  };
  esp_register_shutdown_handler(meshLetGo);
  xTaskCreate(meshWireTask, "meshwire", 3072, nullptr, 20, nullptr);
}

static void meshPowerChanged() {
  int change = meshPowerNews.exchange(0);
  if (!change) {
    return;
  }
  static bool first = true;
  radioCfg->power(change > 0, millis());
  if (change > 0) {
    meshc.connect();
  } else {
    meshc.synced = false;
  }
  if (change < 0 || !first) {
    app->toast(change > 0 ? "Mesh radio on" : "Mesh radio off");
  }
  first = false;
  wake();
}

#include "tak_radio.h"
#include "serial_report.h"

void setup() {
  meshWire.setPin = meshTxPin;
  meshTxPin(false);                                     // before anything else
  Serial.begin(115200); prefs.begin("nomad"); LittleFS.begin(true); board_p4_display_init(); board_p4_touch_init(); pinMode(BTN_ACTION, INPUT_PULLUP); analogReadResolution(12); pinMode(AMP_EN, OUTPUT); digitalWrite(AMP_EN, LOW);  // no speaker: the board's amplifier stays off
  motionBegin();
  bool card = sdBegin(); app = new App(router, tiles, meshc); app->ms = millis(); app->st.sdOk = card; app->st.roadsOk = card && router.open(cardFile(sdRead, "roads"), 1536, psram); app->st.mapOk = card && tiles.pm.s.open(cardFile(sdRead, "map"), 256, psram) && tiles.pm.header(); tiles.budget = 1; loadChoices(); lightScreen(); app->screen = App::HOME;
  if (card) {
    router.houses.open(cardFile(sdRead, "houses"), 64, psram);                           // not on cards from before 2027
  }
  if (!app->st.roadsOk) app->toast(card ? "Card has no road file" : "Insert the NOMAD card"); app->onTurn = [](const char *) { wake(); }; app->onAtlasPair = [](bool) { pairAsk = 1; }; app->onAtlasForget = [] { pairAsk = 2; };
  { Compass::Cal c; if (prefs.getBytes("compass", &c, sizeof c) == sizeof c) app->compass.load(&c, sizeof c); app->useL5 = prefs.getBool("l5", true); app->onL5 = [](bool on) { prefs.putBool("l5", on); gpsSetup(); }; }
  meshc.rnd = [] { return esp_random(); }; meshc.onMessage = [](const MeshMsg &m) { if (m.state == MeshMsg::IN && !(m.to == BROADCAST && meshc.channelMuted[m.channel & 7])) wake(); app->dirty = true; }; meshc.onPrivate = [](uint32_t from, const std::string &d) { std::lock_guard<std::mutex> g(linkLock); inMesh.push_back({from, d}); }; loadMessages();
  radioCfg = app->radio = new RadioConfig(meshc);
  radioCfg->onKnown = saveRadio;
  app->friends.load(prefs.getString("friends", "").c_str());
  app->friends.onChange = [] { prefs.putString("friends", app->friends.dump().c_str()); };
  app->friends.say = [](const std::string &s) { app->toast(s.c_str()); };
  loadRadio();
  wifi = app->wifi = new WifiManager(wifiHal());
  wifi->load(prefs.getString("wifi", "").c_str());
  startAtlasView(*app);
  app->scan.hal = scanHal();
  app->onChipUpdate = chipUpdate;
  loadBattery();
  app->onBatteryLow = wake;
  app->onBatteryEmpty = batteryEmpty;
  app->onSettings = saveChoices;
  app->onReset = eraseEverything;
  static TaskHandle_t thinker = nullptr;                // the computer player. The lowest priority, so that radio and network go first
  xTaskCreatePinnedToCore([](void *) {
    for (;;) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      const uint32_t began = millis(), positions = app->think();
      Serial.printf("game: %u positions in %u ms\n", unsigned(positions), unsigned(millis() - began));
    }
  }, "games", 24576, nullptr, 1, &thinker, 0);
  app->onThink = [] { xTaskNotifyGive(thinker); };
  app->lock.rnd = [] { return esp_random(); };
  app->lock.hash = [](const std::string &code, const uint8_t *salt, uint8_t *out) { mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, (const uint8_t *)code.data(), code.size(), salt, 16, 10000, 32, out); };
  app->lock.onSave = [] { return prefs.putBytes("lock", &app->lock.save, sizeof app->lock.save) == sizeof app->lock.save; };
  LockSave kept;
  if (prefs.getBytes("lock", &kept, sizeof kept) == sizeof kept) {
    app->lock.load(kept);
  }
  updateBegin();
  takBegin();
  app->places.load(takKept("/places"));
  app->onPlaces = [] { return takKeep("/places", app->places.dump()); };
  reportStart(card);
  meshBegin();                                          // meshc connects when the radio's line comes up
  GpsPort.setRxBufferSize(2048); GpsPort.begin(gpsBauds[0], SERIAL_8N1, GPS_RX, GPS_TX); gpsSince = millis(); xTaskCreatePinnedToCore(wifiTask, "wifi", 8192, nullptr, 5, nullptr, 0); xTaskCreatePinnedToCore(bleTask, "ble", 6144, nullptr, 3, nullptr, 0); xTaskCreatePinnedToCore(linkTask, "atlas", 16384, nullptr, 4, nullptr, 0); idleAt = millis();
}

// Internet time, asked for once Wi-Fi is up. It only counts when GPS and ATLAS have none (Clock).
static void netTimeCame(struct timeval *tv) { netTime = tv->tv_sec; }
static void wifiNews(uint32_t ms) {
  static uint32_t looked = 0;
  if (!wifiReady || ms - looked < 500) {
    return;
  }
  looked = ms;
  WifiNews n;
  {
    std::lock_guard<std::mutex> g(wifiNewsLock);
    n = wifiNow;
  }
  app->st.wifiChip = n.chip;
  app->st.wifiChipNew = n.chipNew;
  if (chipPercent != app->st.chipUpdate) {
    app->st.chipUpdate = chipPercent;
    app->dirty = true;
    idleAt = ms;                                        // the screen stays on while the chip is updated
  }
  if (n.up != app->st.wifiUp || n.name != app->st.wifiName) {
    app->st.wifiUp = n.up;
    app->st.wifiName = n.name;
    app->dirty = true;
  }
  if (n.up && !esp_sntp_enabled()) {
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    sntp_set_time_sync_notification_cb(netTimeCame);
    esp_sntp_init();
  }
}

// Nearly empty: keep everything and go dark. A touch still lights the screen for ten seconds, to say why.
static void batteryEmpty() {
  saveMessages();
  saveChoices();
  saveBattery();
  screenOn = false;
  board_p4_backlight(false);
}

void loop() {
  static uint32_t timeAt = 0, beat = 0, sync = 0, pos = 0, bat = 0; static int tx = 0, ty = 0, sx = 0, sy = 0; static bool down = false, moved = false, held = false; static uint32_t downAt = 0; uint32_t ms = millis(); uint8_t b[256]; int n; app->ms = ms;
  while ((n = GpsPort.available()) > 0) { n = GpsPort.read(b, std::min(n, 256)); for (int i = 0; i < n; i++) { if (gpsGain.feed(b[i])) { for (auto &f : {gpsLowGain(), gpsRestart()}) GpsPort.write(f.data(), f.size()); gpsRestartAt = ms | 1; } if (nmea.feed(b[i])) { if (nmea.fix.utc) wallClock.set(GPS_TIME, nmea.fix.utc, ms), timeAt = ms; app->onFix(nmea.fix); } } }
  if (gpsRestartAt && ms - gpsRestartAt > 2000) { gpsRestartAt = 0; gpsUses = {}; gpsSetup(); }          // the restart cleared the other settings
  if (nmea.gst && gpsUses.due(app->set.gpsSystems, ms)) {                              // the accuracy message shows that the receiver listens
    auto f = gpsSystems(app->set.gpsSystems);
    GpsPort.write(f.data(), f.size());
  }
  if (!nmea.sentences && ms - gpsSince > 2500) { gpsTry = (gpsTry + 1) % 3; GpsPort.updateBaudRate(gpsBauds[gpsTry]); gpsSince = ms; }          // find the module's speed
  { static uint32_t asked = 0; if (nmea.sentences && !nmea.gst && ms - asked > 3000) { asked = ms; gpsSetup(); } if (nmea.sentences && ms - timeAt > 5000 && timeAt) nmea.gst = 0, gpsUses.restarted(ms), asked = asked ? asked : ms; }                    // repeat until the accuracy message shows the settings arrived
  { static uint32_t mot = 0; V3 a, m; if (motionOk && screenOn && ms - mot >= 50) { mot = ms; if (motionRead(a, m) && app->onMotion(a, m)) prefs.putBytes("compass", &app->compass.cal, sizeof app->compass.cal); } }
  if (uint32_t t = atlasTime.exchange(0)) wallClock.set(ATLAS_TIME, t, ms);
  if (uint32_t t = netTime.exchange(0)) wallClock.set(INTERNET_TIME, t, ms);
  app->now = wallClock.now(ms);
  app->st.timeFrom = wallClock.from();
  { static uint32_t minute = 0; if (app->now / 60 != minute) minute = app->now / 60, app->dirty = true; }       // the clock on the screen
  wifiNews(ms);
  updateNews(ms);
  takPoll(ms);
  scanNews(app->scan, ms);
  while ((n = MeshPort.available()) > 0) { n = MeshPort.read(b, std::min(n, 256)); meshc.feed(b, n, app->now); }
  meshPowerChanged();
  { std::lock_guard<std::mutex> g(linkLock); if (linkNews) { linkNews = false; Status &a = app->st, &f = fromLink; app->dirty |= a.atlas != f.atlas || a.atlasWifi != f.atlasWifi; a.atlas = f.atlas; a.atlasName = f.atlasName; a.atlasHost = f.atlasHost; a.atlasWifi = f.atlasWifi; a.pairCode = f.pairCode; if (!linkToast.empty()) app->toast(linkToast.c_str()), linkToast.clear(); } }
  { std::vector<ToMesh> o; { std::lock_guard<std::mutex> g(linkLock); o.swap(outMesh); } for (auto &m : o) meshc.sendPrivate(m.d, m.to); }
  if (!meshc.synced && ms - sync > 4000) { sync = ms; meshc.connect(); } if (meshc.synced && ms - beat > 240000) { beat = ms; meshc.heartbeat(); } app->st.radioOk = meshc.synced; if (nmea.fix.valid && ms - pos > 60000) { pos = ms; meshc.sharePosition(nmea.fix.lat, nmea.fix.lon, 0, nmea.fix.utc); }
  app->friends.tick(ms, app->now, nmea.fix.valid, nmea.fix.lat, nmea.fix.lon, meshc.synced);
  if (app->friends.news) {
    app->friends.news = false;
    app->dirty = true;
  }
  {                                                     // the battery: many readings, averaged over five seconds
    static uint32_t read = 0, kept = 0;
    static float sum = 0;
    static int count = 0;
    if (ms - read >= 250) {
      read = ms;
      sum += analogReadMilliVolts(BAT_ADC);
      count++;
    }
    if (ms - bat > 5000 && count) {
      bat = ms;
      app->onBattery(int(sum / count * BAT_SCALE));
      sum = count = 0;
      if (ms - kept > 1800000) {
        kept = ms;
        saveBattery();
      }
    }
  }
  static bool btn = false; bool bn = !digitalRead(BTN_ACTION); if (bn && !btn) { if (screenOn) app->action(); wake(); } btn = bn;
  int x = 0, y = 0; bool p = false; board_p4_touch_read(&x, &y, &p);
  if (screenOn && !down && app->finger(x, y, p)) {       // it belongs to ATLAS's page
    wake();
  } else if (p) { bool was = screenOn; wake(); if (!down) { down = true; moved = held = !was; downAt = ms; sx = tx = x; sy = ty = y; } else { if (!moved && abs(x - sx) + abs(y - sy) > 14) moved = true; if (moved && !held) app->drag(x - tx, y - ty); else if (!moved && !held && ms - downAt > 650) held = true, app->longPress(x, y); tx = x; ty = y; } } else if (down) { down = false; if (!moved && !held) app->tap(sx, sy); }
  app->lit = screenOn;
  app->tick(); if (screenOn && (app->power.empty ? ms - idleAt > 10000 : !app->nav.active && app->set.screenSecs && ms - idleAt > app->set.screenSecs * 1000u)) { screenOn = false; board_p4_backlight(false); saveMessages(); saveBattery(); }           // the map stays lit while navigating
  if (screenOn || app->lock.locked) {                    // the lock screen is drawn in the dark too, so that lighting up never shows the page before
    drawScreen(*app, ms);
  }
  reportStatus(ms);
  delay(screenOn ? 5 : 40);
}
