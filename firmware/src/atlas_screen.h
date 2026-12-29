// ATLAS's page on the board: the TLS connection, and the P4's own JPEG decoder. NOT YET RUN ON HARDWARE.
// Two tasks: one keeps the connection, one decodes a picture straight into the screen buffer that loop() lends it.
#pragma once
#include <atomic>
#include <driver/jpeg_decode.h>
#include <esp_random.h>
#include <lwip/sockets.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ssl.h>
#include "../core/atlas_view.h"

static mbedtls_net_context viewNet;
static mbedtls_ssl_context viewSsl;
static mbedtls_ssl_config viewConf;
static bool viewUp = false;

static void viewClose() {
  if (viewUp) {
    mbedtls_ssl_free(&viewSsl);
    mbedtls_ssl_config_free(&viewConf);
    mbedtls_net_free(&viewNet);
  }
  viewUp = false;
}
static int viewPoll(bool toRead, uint32_t ms) {          // 1: ready, 0: not yet, -1: broken
  if (viewNet.fd < 0) {
    return -1;
  }
  fd_set set;
  FD_ZERO(&set);
  FD_SET(viewNet.fd, &set);
  timeval t = {time_t(ms / 1000), suseconds_t(ms % 1000 * 1000)};
  return select(viewNet.fd + 1, toRead ? &set : nullptr, toRead ? nullptr : &set, nullptr, &t);
}
static bool viewWait(int e, uint32_t began, uint32_t most) {                            // for mbedtls calls that are not finished
  if ((e != MBEDTLS_ERR_SSL_WANT_READ && e != MBEDTLS_ERR_SSL_WANT_WRITE) || millis() - began > most) {
    return false;
  }
  return viewPoll(e == MBEDTLS_ERR_SSL_WANT_READ, 100) >= 0;
}
static bool viewOpen(const std::string &ip, const std::string &pin) {
  viewClose();
  {
    WiFiClient probe;                                   // fails fast when nobody is there
    if (WiFi.status() != WL_CONNECTED || !probe.connect(ip.c_str(), 443, 3000)) {
      return false;
    }
    probe.stop();
  }
  mbedtls_net_init(&viewNet);
  mbedtls_ssl_init(&viewSsl);
  mbedtls_ssl_config_init(&viewConf);
  viewUp = true;
  if (mbedtls_net_connect(&viewNet, ip.c_str(), "443", MBEDTLS_NET_PROTO_TCP) || mbedtls_ssl_config_defaults(&viewConf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)) {
    return false;
  }
  int one = 1;
  setsockopt(viewNet.fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);                   // touches must not wait for each other
  mbedtls_net_set_nonblock(&viewNet);
  mbedtls_ssl_conf_authmode(&viewConf, MBEDTLS_SSL_VERIFY_NONE);                        // the key is checked below, before anything is sent
  mbedtls_ssl_conf_rng(&viewConf, [](void *, unsigned char *b, size_t n) {
    esp_fill_random(b, n);
    return 0;
  }, nullptr);
  if (mbedtls_ssl_setup(&viewSsl, &viewConf)) {
    return false;
  }
  mbedtls_ssl_set_hostname(&viewSsl, nullptr);
  mbedtls_ssl_set_bio(&viewSsl, &viewNet, mbedtls_net_send, mbedtls_net_recv, nullptr);
  const uint32_t began = millis();
  int e;
  while ((e = mbedtls_ssl_handshake(&viewSsl)) != 0) {
    if (!viewWait(e, began, 8000)) {
      return false;
    }
  }
  const mbedtls_x509_crt *crt = mbedtls_ssl_get_peer_cert(&viewSsl);
  uint8_t sum[32];
  if (!crt || mbedtls_sha256(crt->pk_raw.p, crt->pk_raw.len, sum, 0)) {
    return false;
  }
  if (pin.empty() || b64url(sum, 32) != pin) {
    log_w("ATLAS key mismatch: refused");
    return false;
  }
  return true;
}
static nomad::ViewHal viewHal() {
  nomad::ViewHal h;
  h.open = viewOpen;
  h.close = viewClose;
  h.ms = [] { return uint32_t(millis()); };
  h.random = [](uint8_t *p, size_t n) { esp_fill_random(p, n); };
  h.send = [](const std::string &s) {
    const uint32_t began = millis();
    for (size_t at = 0; at < s.size();) {
      int k = mbedtls_ssl_write(&viewSsl, reinterpret_cast<const uint8_t *>(s.data()) + at, s.size() - at);
      if (k > 0) {
        at += k;
      } else if (!viewWait(k, began, 1500)) {
        return false;
      }
    }
    return true;
  };
  h.receive = [](uint8_t *b, size_t n, uint32_t ms) {
    if (!mbedtls_ssl_get_bytes_avail(&viewSsl) && !mbedtls_ssl_check_pending(&viewSsl)) {
      int p = viewPoll(true, ms);
      if (p <= 0) {
        return p < 0 ? -1 : 0;
      }
    }
    int k = mbedtls_ssl_read(&viewSsl, b, n);
    if (k > 0) {
      return k;
    }
#ifdef MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET
    if (k == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {
      return 0;
    }
#endif
    return k == MBEDTLS_ERR_SSL_WANT_READ || k == MBEDTLS_ERR_SSL_WANT_WRITE ? 0 : -1;
  };
  return h;
}
static nomad::AtlasView *atlasView = nullptr;
static void viewTask(void *) {
  for (;;) {
    if (uint32_t w = atlasView->step()) {
      delay(w);
    }
  }
}

// ---------------------------------------------------------------- pictures
static constexpr size_t JPEG_MOST = 512 * 1024;
static TaskHandle_t jpegTaskHandle = nullptr;
static nomad::AtlasView::Picture jpegIn;                // these two are set before the task is woken, and not touched until it is done
static uint16_t *jpegOut = nullptr;
static std::atomic<int> jpegRows{-1};                   // -1: still decoding. 0: the picture was no good

static int jpegDecode(jpeg_decoder_handle_t engine, uint8_t *room) {
  jpeg_decode_picture_info_t info = {};
  if (!engine || !room || jpegIn->size() > JPEG_MOST) {
    return 0;
  }
  memcpy(room, jpegIn->data(), jpegIn->size());         // the decoder wants memory of its own kind
  if (jpeg_decoder_get_info(room, jpegIn->size(), &info) != ESP_OK || info.width != nomad::AtlasView::W || info.height == 0 || info.height > nomad::AtlasView::H || info.height % 16) {
    return 0;
  }
  jpeg_decode_cfg_t c = {};
  c.output_format = JPEG_DECODE_OUT_FORMAT_RGB565;
  c.rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_BGR;         // low byte first, as the screen has it
  c.conv_std = JPEG_YUV_RGB_CONV_STD_BT601;
  uint32_t made = 0;
  if (jpeg_decoder_process(engine, &c, room, jpegIn->size(), reinterpret_cast<uint8_t *>(jpegOut), nomad::AtlasView::W * nomad::AtlasView::H * 2, &made) != ESP_OK) {
    return 0;
  }
  return info.height;
}
static void jpegTask(void *) {
  jpeg_decode_engine_cfg_t e = {};
  e.timeout_ms = 60;
  jpeg_decoder_handle_t engine = nullptr;
  if (jpeg_new_decoder_engine(&e, &engine) != ESP_OK) {
    engine = nullptr;
  }
  jpeg_decode_memory_alloc_cfg_t m = {};
  m.buffer_direction = JPEG_DEC_ALLOC_INPUT_BUFFER;
  size_t got = 0;
  uint8_t *room = static_cast<uint8_t *>(jpeg_alloc_decoder_mem(JPEG_MOST, &m, &got));
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    jpegRows = jpegDecode(engine, room);
  }
}
static void startAtlasView(nomad::App &app) {
  atlasView = new nomad::AtlasView(viewHal());
  app.view_ = atlasView;
  xTaskCreatePinnedToCore(viewTask, "view", 12288, nullptr, 4, nullptr, 0);
  xTaskCreatePinnedToCore(jpegTask, "jpeg", 6144, nullptr, 4, &jpegTaskHandle, 0);
}

// Draws the screen, from loop(). Never waits: while a picture is being decoded into the buffer, it returns and looks again next time.
static void drawScreen(nomad::App &app, uint32_t ms) {
  static uint32_t drawn = 0;
  static bool lent = false, fresh = false;
  uint16_t *fb = board_p4_get_framebuffer();
  if (!fb) {
    return;
  }
  if (lent) {
    if (jpegRows < 0) {
      return;
    }
    lent = false;
    app.viewPainted = jpegRows;
  } else {
    const bool view = app.screen == nomad::App::VIEW && !app.lock.locked;
    if (!app.dirty || ms - drawn < (view || app.quick() ? 30u : 60u)) {
      return;
    }
    app.viewPainted = 0;
    fresh = false;
    if (view && jpegTaskHandle && (jpegIn = atlasView->picture(&fresh))) {
      jpegOut = fb + nomad::VIEW_TOP * nomad::AtlasView::W;
      jpegRows = -1;
      lent = true;
      xTaskNotifyGive(jpegTaskHandle);
      return;
    }
  }
  drawn = ms;
  Gfx g(fb, 480, 800);
  app.draw(g);
  board_p4_flush_region(0, 0, 480, 800, fb);
  board_p4_present();
  if (fresh) {
    fresh = false;
    atlasView->say("a");                                // it is on the screen: the next one, please
  }
}
