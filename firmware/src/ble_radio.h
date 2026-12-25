// Bluetooth listening through the ESP32-C6, devices that announce themselves on the joined network, and the C6's own update.
// Passive only: no scan requests, no connections, no pairing. NOT YET RUN ON HARDWARE.
#pragma once
#include <BLEDevice.h>
#include <atomic>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <host/ble_gap.h>
#include <host/ble_hs.h>
#include <mdns.h>
#include <mutex>
#include <vector>

struct HeardAdvert {
  uint8_t addr[6], size, data[31];
  int8_t rssi;
  bool random;
};
struct HeardDevice {
  std::string name, type, address;
};
static std::mutex heardLock;
static std::vector<HeardAdvert> heardAdverts;           // waiting for loop()
static std::vector<HeardDevice> heardDevices;
static std::atomic<bool> bleWanted{false}, bleOn{false}, lookingUp{false};
static std::atomic<int> bleState{0};                    // 0 starting, 1 works, 2 did not start
static std::atomic<uint32_t> bleBegan{0};
static std::atomic<int> chipPercent{-1};

static int bleHeard(struct ble_gap_event *e, void *) {
  if (e->type == BLE_GAP_EVENT_DISC_COMPLETE) {
    bleOn = false;
    return 0;
  }
  if (e->type != BLE_GAP_EVENT_DISC || e->disc.length_data > 31) {
    return 0;
  }
  HeardAdvert h;
  memcpy(h.addr, e->disc.addr.val, 6);
  h.random = e->disc.addr.type != BLE_ADDR_PUBLIC && e->disc.addr.type != BLE_ADDR_PUBLIC_ID;
  h.rssi = e->disc.rssi;
  h.size = e->disc.length_data;
  memcpy(h.data, e->disc.data, h.size);
  std::lock_guard<std::mutex> g(heardLock);
  if (heardAdverts.size() < 256) {                      // when loop() is busy, later ones will do
    heardAdverts.push_back(h);
  }
  return 0;
}
static void bleTask(void *) {
  for (;;) {
    if (bleWanted && bleState == 0) {
      bleBegan = millis() | 1;
      bleState = BLEDevice::init("") ? 1 : 2;           // may never return when the C6 has old software: see bluetoothState below
    }
    if (bleState == 1 && bleWanted && !bleOn) {
      uint8_t mine = 0;
      ble_gap_disc_params p = {};
      p.passive = 1;
      p.itvl = 160;                                     // listens half of the time, so that Wi-Fi keeps running
      p.window = 80;
      if (ble_hs_id_infer_auto(0, &mine) == 0 && ble_gap_disc(mine, BLE_HS_FOREVER, &p, bleHeard, nullptr) == 0) {
        bleOn = true;
      } else {
        delay(1000);
      }
    } else if (bleOn && !bleWanted) {
      ble_gap_disc_cancel();
      bleOn = false;
    }
    delay(50);
  }
}

static void lookUpTask(void *) {
  static const char *TYPES[][3] = {{"_ipp", "_tcp", "Printer"}, {"_googlecast", "_tcp", "TV or speaker"}, {"_airplay", "_tcp", "TV or speaker"}, {"_raop", "_tcp", "Speaker"}, {"_spotify-connect", "_tcp", "Speaker"},
      {"_hap", "_tcp", "Smart home device"}, {"_matter", "_tcp", "Smart home device"}, {"_smb", "_tcp", "Computer or storage"}, {"_workstation", "_tcp", "Computer"}, {"_http", "_tcp", "Device with a web page"}};
  for (auto &t : TYPES) {
    mdns_result_t *all = nullptr;
    if (WiFi.status() != WL_CONNECTED || !bleWanted) {
      break;
    }
    if (mdns_query_ptr(t[0], t[1], 1200, 20, &all) == ESP_OK) {
      for (mdns_result_t *r = all; r; r = r->next) {
        HeardDevice d;
        d.name = r->instance_name ? r->instance_name : r->hostname ? r->hostname : "";
        d.type = t[2];
        for (mdns_ip_addr_t *a = r->addr; a && d.address.empty(); a = a->next) {
          if (a->addr.type == ESP_IPADDR_TYPE_V4) {
            d.address = IPAddress(a->addr.u_addr.ip4.addr).toString().c_str();
          }
        }
        std::lock_guard<std::mutex> g(heardLock);
        if (heardDevices.size() < 100) {
          heardDevices.push_back(d);
        }
      }
      mdns_query_results_free(all);
    }
  }
  lookingUp = false;
  vTaskDelete(nullptr);
}
static nomad::ScanHal scanHal() {
  nomad::ScanHal h;
  h.bluetooth = [](bool on) { bleWanted = on; };
  h.bluetoothState = [] {
    if (bleState == 0 && bleBegan && millis() - bleBegan > 15000) {
      return 2;                                         // still waiting for the C6
    }
    return bleState.load();
  };
  h.lookUp = [] {
    if (!lookingUp.exchange(true) && xTaskCreatePinnedToCore(lookUpTask, "lookup", 6144, nullptr, 1, nullptr, 0) != pdPASS) {
      lookingUp = false;
    }
  };
  return h;
}
static void scanNews(nomad::Scanner &s, uint32_t ms) {  // from loop()
  std::vector<HeardAdvert> a;
  std::vector<HeardDevice> d;
  {
    std::lock_guard<std::mutex> g(heardLock);
    a.swap(heardAdverts);
    d.swap(heardDevices);
  }
  for (auto &h : a) {
    s.heardBluetooth(h.addr, h.random, h.rssi, h.data, h.size, ms);
  }
  for (auto &h : d) {
    s.heardDevice(h.name, h.type, h.address, ms);
  }
}

// ---------------------------------------------------------------- the C6's own software. Only after Update and a second yes on the screen.
// Arduino's updateEspHostedSlave() doesn't check who it downloads from. This does, and has all of it before the chip is touched.
static bool chipFetch(uint8_t *&data, int &size) {
  esp_http_client_config_t c = {};
  c.url = hostedGetUpdateURL();
  c.crt_bundle_attach = esp_crt_bundle_attach;
  c.timeout_ms = 20000;
  c.disable_auto_redirect = true;
  esp_http_client_handle_t http = esp_http_client_init(&c);
  if (!http) {
    return false;
  }
  bool ok = false;
  if (esp_http_client_open(http, 0) == ESP_OK) {
    size = esp_http_client_fetch_headers(http);
    if (esp_http_client_get_status_code(http) == 200 && size > 200000 && size < 4000000) {
      data = (uint8_t *)heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
      int have = 0, n = 0;
      while (data && have < size && (n = esp_http_client_read(http, (char *)data + have, std::min(4096, size - have))) > 0) {
        have += n;
        chipPercent = int(have * 50LL / size);
      }
      ok = data && have == size && data[0] == 0xE9 && data[12] == 13 && data[13] == 0;                          // an ESP32 program, made for a C6 (chip number 13)
    }
    esp_http_client_close(http);
  }
  esp_http_client_cleanup(http);
  return ok;
}
static void chipTask(void *) {
  uint8_t *data = nullptr;
  int size = 0;
  bool ok = chipFetch(data, size);
  if (ok) {
    meshLetGo();                                        // nobody watches the radio's wire closely while a chip is written
    ok = hostedBeginUpdate();
  }
  if (ok) {
    for (int at = 0; ok && at < size; at += 1400) {
      ok = hostedWriteUpdate(data + at, std::min(1400, size - at));
      chipPercent = 50 + int(at * 50LL / size);
    }
    ok = hostedEndUpdate() && ok;                       // the C6 checks the whole program here, and keeps the old one if it is damaged
    ok = ok && hostedActivateUpdate();
  }
  free(data);
  chipPercent = ok ? 101 : -2;
  if (!ok) {
    meshTakeBack();
  }
  if (ok) {
    delay(3000);
    ESP.restart();
  }
  vTaskDelete(nullptr);
}
static void chipUpdate() {
  if (chipPercent < 0) {
    chipPercent = 0;
    if (xTaskCreatePinnedToCore(chipTask, "chip", 10240, nullptr, 2, nullptr, 0) != pdPASS) {
      chipPercent = -2;
    }
  }
}
