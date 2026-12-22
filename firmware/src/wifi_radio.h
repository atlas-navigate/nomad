// The Wi-Fi radio itself (on the ESP32-C6), as WifiManager sees it, and the task that runs it. No other file scans or joins.
// NOT YET RUN ON HARDWARE.
#pragma once
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <atomic>
#include "../core/wifi_manager.h"

static nomad::WifiManager *wifi;
static std::atomic<uint8_t> wifiTrouble{0};             // a WifiEnd, from the events of the join going on now
static std::atomic<int> wifiTries{0};
static std::atomic<bool> wifiJoined{false}, wifiReady{false};
struct WifiNews {                                       // for the screen. Asking the C6 takes time, so loop() only reads this copy.
  bool up = false;
  std::string name, chip, chipNew;                      // chipNew: the version this program was made for
};
static std::mutex wifiNewsLock;
static WifiNews wifiNow;

static void wifiEvent(arduino_event_id_t e, arduino_event_info_t info) {
  if (e == ARDUINO_EVENT_WIFI_STA_CONNECTED) {
    wifiJoined = true;
    return;
  }
  if (e != ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    return;
  }
  wifiJoined = false;
  nomad::WifiEnd end;
  switch (info.wifi_sta_disconnected.reason) {
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_MIC_FAILURE:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_AUTH_FAIL:
      end = nomad::WifiEnd::WRONG_PASSWORD;
      break;
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
      end = nomad::WifiEnd::NOT_FOUND;
      break;
    case WIFI_REASON_ASSOC_LEAVE:
      return;                                           // NOMAD left the network before this one
    default:
      end = nomad::WifiEnd::FAILED;
  }
  if (wifiTries.fetch_add(1) == 0) {
    esp_wifi_connect();                                 // one bad moment on the air is not a wrong password
  } else {
    wifiTrouble = (uint8_t)end;
  }
}

static nomad::WifiHal wifiHal() {
  nomad::WifiHal h;
  h.startScan = [](bool listenOnly) {
    WiFi.scanDelete();
    return WiFi.scanNetworks(true, true, listenOnly, listenOnly ? 120 : 200) != WIFI_SCAN_FAILED;      // first true: in the background
  };
  h.scanned = [](std::vector<nomad::WifiSeen> &v) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) {
      return -1;
    }
    if (n < 0) {
      return -2;
    }
    for (int i = 0; i < n; i++) {
      nomad::WifiSeen s;
      s.ssid = WiFi.SSID(i).c_str();
      s.rssi = WiFi.RSSI(i);
      s.channel = WiFi.channel(i);
      memcpy(s.bssid, WiFi.BSSID(i), 6);
      wifi_auth_mode_t a = WiFi.encryptionType(i);
      bool login = a == WIFI_AUTH_WPA2_ENTERPRISE || a == WIFI_AUTH_WPA3_ENTERPRISE || a == WIFI_AUTH_WPA2_WPA3_ENTERPRISE || a == WIFI_AUTH_WPA3_ENT_192 || a == WIFI_AUTH_WPA_ENTERPRISE;
      s.kind = login ? nomad::WifiKind::LOGIN : a == WIFI_AUTH_OPEN || a == WIFI_AUTH_OWE ? nomad::WifiKind::OPEN : nomad::WifiKind::PASSWORD;
      v.push_back(s);
    }
    WiFi.scanDelete();
    return 0;
  };
  h.begin = [](const nomad::Net &n) {
    WiFi.disconnect();
    wifiTrouble = 0;
    wifiTries = 0;
    WiFi.begin(n.ssid.c_str(), n.psk.empty() ? nullptr : n.psk.c_str());
  };
  h.leave = [] {
    wifiTries = 2;                                      // no second try
    WiFi.disconnect();
  };
  h.state = [] {
    nomad::WifiState s;
    s.address = WiFi.status() == WL_CONNECTED;
    s.joined = wifiJoined || s.address;
    if (s.joined) {
      s.ssid = WiFi.SSID().c_str();
    }
    s.trouble = s.address ? nomad::WifiEnd::OK : (nomad::WifiEnd)wifiTrouble.load();
    return s;
  };
  h.save = [](const std::string &j) { prefs.putString("wifi", j.c_str()); };
  return h;
}

// Waits for an answer. Only for tasks that may stand still, never for loop().
static nomad::WifiEnd wifiWait(uint32_t id, uint32_t ms, std::vector<nomad::WifiSeen> *seen = nullptr) {
  nomad::WifiEnd end = nomad::WifiEnd::FAILED;
  uint32_t began = millis();
  while (!wifi->done(id, &end, seen)) {
    if (millis() - began > ms) {
      return nomad::WifiEnd::FAILED;
    }
    delay(30);
  }
  return end;
}

static void wifiTask(void *) {
  WiFi.setPins(18, 19, 14, 15, 16, 17, 54);
  WiFi.persistent(false);                               // passwords are kept in one place, NOMAD's own settings
  WiFi.onEvent(wifiEvent);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  hostedHasUpdate();                                    // reads the C6's version; it changes nothing on it
  uint32_t a = 0, b = 0, c = 0;
  hostedGetSlaveVersion(&a, &b, &c);
  {
    uint32_t x = 0, y = 0, z = 0;
    hostedGetHostVersion(&x, &y, &z);
    std::lock_guard<std::mutex> g(wifiNewsLock);
    wifiNow.chipNew = std::to_string(x) + "." + std::to_string(y) + "." + std::to_string(z);
  }
  if (a) {
    std::lock_guard<std::mutex> g(wifiNewsLock);
    wifiNow.chip = std::to_string(a) + "." + std::to_string(b) + "." + std::to_string(c);
  }
  wifiReady = true;
  bool up = false;
  uint32_t looked = 0;
  for (;;) {
    wifi->poll(millis());
    bool now = WiFi.status() == WL_CONNECTED;
    if (now && !up) {
      MDNS.end();
      MDNS.begin("nomad");
    }
    if (now != up || millis() - looked > 2000) {
      looked = millis();
      std::string name = now ? WiFi.SSID().c_str() : "";
      std::lock_guard<std::mutex> g(wifiNewsLock);
      wifiNow.up = now;
      wifiNow.name = name;
    }
    up = now;
    delay(50);
  }
}
