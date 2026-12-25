// New versions of NOMAD over Wi-Fi: the web, the signature check and the flash, for Updater (../core/update.h).
// NOT YET RUN ON HARDWARE.
#pragma once
#include <Update.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_ota_ops.h>
#include <mbedtls/pk.h>
#include "../core/release_key.h"
#include "../core/update.h"

// Which program this is. A chip of revision 3 can't run the other one, and the other way round.
#if CONFIG_ESP32P4_REV_MIN_FULL >= 300
#define NOMAD_BUILD "nomad"
#else
#define NOMAD_BUILD "nomad_old_chip"
#endif
static const char PROGRAM[] = "NOMAD " NOMAD_VERSION " for " NOMAD_BUILD;               // tools/release.sh looks for this text in the finished program

// ---------------------------------------------------------------- one HTTPS request, for any task that may wait
static esp_err_t webHeader(esp_http_client_event_t *e) {
  if (e->event_id == HTTP_EVENT_ON_HEADER && !strcasecmp(e->header_key, "Location")) {
    *(std::string *)e->user_data = e->header_value;
  }
  return ESP_OK;
}
static int webGet(const std::string &url, std::string &next, const nomad::WebTake &take) {
  esp_http_client_config_t c = {};
  c.url = url.c_str();
  c.crt_bundle_attach = esp_crt_bundle_attach;          // the public authorities a browser trusts too
  c.timeout_ms = 20000;
  c.disable_auto_redirect = true;                       // webFollow does it
  c.event_handler = webHeader;
  c.user_data = &next;
  c.buffer_size = 4096;
  c.buffer_size_tx = 4096;                              // GitHub's download addresses are long
  esp_http_client_handle_t http = esp_http_client_init(&c);
  if (!http) {
    return 0;
  }
  int status = 0;
  if (esp_http_client_open(http, 0) == ESP_OK) {
    int64_t total = esp_http_client_fetch_headers(http);
    status = esp_http_client_get_status_code(http);
    if (status == 200) {
      static thread_local char part[4096];
      int n;
      bool more = true;
      while (more && (n = esp_http_client_read(http, part, sizeof part)) > 0) {
        more = take((const uint8_t *)part, n, total > 0 ? size_t(total) : 0);
      }
      if (!more || n < 0 || !esp_http_client_is_complete_data_received(http)) {
        status = 0;
      }
    }
    esp_http_client_close(http);
  }
  esp_http_client_cleanup(http);
  return status;
}
static void *webAlloc(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }

// ---------------------------------------------------------------- the update
static std::mutex updateLock;
static nomad::UpdateNews updateNow;                     // for the screen
static std::atomic<int> updateAsk{0};                   // 1: look. 2: install
static std::atomic<bool> updateAllowed{false};          // kept fresh by loop()

static bool updateGenuine(const std::string &text, const std::string &signature) {
  uint8_t sum[32];
  mbedtls_pk_context key;
  mbedtls_pk_init(&key);
  bool ok = !mbedtls_pk_parse_public_key(&key, (const uint8_t *)nomad::RELEASE_KEY, strlen(nomad::RELEASE_KEY) + 1) && !mbedtls_sha256((const uint8_t *)text.data(), text.size(), sum, 0) &&
            !mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, sum, sizeof sum, (const uint8_t *)signature.data(), signature.size());
  mbedtls_pk_free(&key);
  return ok;
}
static std::string updateSum(const uint8_t *d, size_t n) {
  uint8_t sum[32];
  char hex[65] = "";
  if (mbedtls_sha256(d, n, sum, 0)) {
    return "";
  }
  for (int i = 0; i < 32; i++) {
    snprintf(hex + i * 2, 3, "%02x", sum[i]);
  }
  return hex;
}
static bool updateWrite(const uint8_t *d, size_t n, const std::function<void(int)> &percent) {
  if (!Update.begin(n, U_FLASH)) {
    return false;
  }
  for (size_t at = 0; at < n; at += 4096) {
    size_t part = std::min<size_t>(4096, n - at);
    if (Update.write(const_cast<uint8_t *>(d) + at, part) != part) {
      Update.abort();
      return false;
    }
    percent(int(at * 100LL / n));
    delay(1);                                           // the other tasks get their turn
  }
  if (!Update.end()) {                                  // the chip checks the whole program here, before it may ever start
    return false;
  }
  std::lock_guard<std::mutex> g(updateLock);
  prefs.putString("updating", updateNow.version.c_str());
  return true;
}
static void updateTask(void *) {
  nomad::UpdateHal h;
  h.get = webGet;
  h.genuine = updateGenuine;
  h.sha256 = updateSum;
  h.alloc = webAlloc;
  h.free = free;
  h.allowed = [] { return updateAllowed.load(); };
  h.writing = [](bool on) { on ? meshLetGo() : meshTakeBack(); };        // nobody watches the radio's wire closely while the flash is written
  h.write = updateWrite;
  h.tell = [](const nomad::UpdateNews &n) {
    std::lock_guard<std::mutex> g(updateLock);
    updateNow = n;
  };
  nomad::Updater u(h, NOMAD_VERSION, NOMAD_BUILD);
  nomad::UpdateClock clock;
  while (u.news.step != nomad::UpdateNews::DONE) {
    int ask = updateAsk.exchange(0);
    if (ask == 2) {
      u.install();
    } else if (ask == 1) {
      clock.asked(millis());
      u.look();
    } else if (clock.due(WiFi.status() == WL_CONNECTED, u.news.looked, millis())) {
      u.look();
    }
    delay(200);
  }
  vTaskDelete(nullptr);
}

// ---------------------------------------------------------------- a new version is on trial
// The bootloader starts a new version once. If NOMAD does not say that all is well before the next restart, it goes back to the old one.
extern "C" bool verifyRollbackLater() { return true; }  // Arduino would say it at once
static bool updateOnTrial() {
  esp_ota_img_states_t s;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &s) == ESP_OK && s == ESP_OTA_IMG_PENDING_VERIFY;
}
static void updateBegin() {
  std::string went = prefs.getString("updating", "").c_str();
  if (!went.empty() && went != NOMAD_VERSION) {
    app->upUndone = went;
  }
  if (!went.empty() && !updateOnTrial()) {
    prefs.remove("updating");
  }
  if (*nomad::RELEASE_KEY) {
    app->onUpdateLook = [] { updateAsk = 1; };
    app->onUpdateInstall = [] { updateAsk = 2; };
    xTaskCreatePinnedToCore(updateTask, "update", 12288, nullptr, 2, nullptr, 0);
  }
}
static void saveMessages();
static void saveBattery();
static void updateNews(uint32_t ms) {
  static uint32_t looked = 0;
  static bool settled = false;
  updateAllowed = app->updateBlocked().empty();
  // A minute without a crash, with a screen, and with a working link to the Wi-Fi chip, so that the next update can come too.
  if (!settled && ms > 60000 && board_p4_get_framebuffer() && wifiReady && hostedIsInitialized()) {
    settled = true;
    if (updateOnTrial() && esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
      prefs.remove("updating");
      app->toast("NOMAD is now version " NOMAD_VERSION);
    }
  }
  if (ms - looked < 300) {
    return;
  }
  looked = ms;
  nomad::UpdateNews n;
  {
    std::lock_guard<std::mutex> g(updateLock);
    n = updateNow;
  }
  if (n.step != app->up.step || n.percent != app->up.percent || n.version != app->up.version || n.problem != app->up.problem || n.looked != app->up.looked) {
    if (n.running() && app->screen == nomad::App::S_UPDATE) {
      idleAt = ms;                                      // the screen stays on while the person watches
    }
    app->up = n;
    app->dirty = true;
  }
  static uint32_t done = 0;
  if (n.step != nomad::UpdateNews::DONE || app->nav.active) {
    done = ms;
  } else if (ms - done > 3000) {
    saveMessages();
    saveBattery();
    ESP.restart();
  }
}
