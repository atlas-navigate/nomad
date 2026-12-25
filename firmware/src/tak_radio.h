// ATAK on the phone: gives core/tak_net.h a task, the clock and the browser's list of authorities, and keeps the sign-in and the messages in LittleFS.
// The task does not exist until ATAK is switched on. It never touches Wi-Fi itself: it only asks whether there is a connection (WifiManager owns it).
// Part of main.cpp.
#pragma once
#include <esp_crt_bundle.h>
#include "../core/tak_net.h"

static TakNet *takNet = nullptr;

static bool takKeep(const char *name, const std::string &d) {
  const std::string fresh = std::string(name) + ".new";
  File f = LittleFS.open(fresh.c_str(), "w");
  if (!f || f.write((const uint8_t *)d.data(), d.size()) != d.size()) {
    return false;
  }
  f.close();
  return LittleFS.rename(fresh.c_str(), name);
}
static std::string takKept(const char *name) {
  if (!LittleFS.exists(name)) {
    return "";
  }
  File f = LittleFS.open(name, "r");
  std::string d(f && f.size() < 262144 ? f.size() : 0, 0);
  if (d.empty() || f.read((uint8_t *)&d[0], d.size()) != int(d.size())) {
    return "";
  }
  return d;
}
static void takSaveMessages() {
  if (!app->tak.msgs.empty()) {
    takKeep("/takmsgs", app->tak.dumpMsgs());
  }
}
static void takErase() {
  for (const char *name : {"/tak", "/tak.new", "/takmsgs", "/takmsgs.new"}) {
    LittleFS.remove(name);
  }
}

static void takTask(void *) {
  for (;;) {
    takNet->step();                                     // waits for the network, for 50 ms at least when nothing happens
    vTaskDelay(1);
  }
}
static void takStart() {
  if (takNet) {
    return;
  }
  TakOs os;
  os.ms = [] { return uint32_t(millis()); };
  os.utc = [] { return app->now; };
  os.address = [] { return wifiReady && WiFi.status() == WL_CONNECTED ? std::string(WiFi.localIP().toString().c_str()) : std::string(); };
  os.publicRoots = [](mbedtls_ssl_config *c) { esp_crt_bundle_attach(c); };
  takNet = new TakNet(os);
  xTaskCreatePinnedToCore(takTask, "atak", 16384, nullptr, 2, nullptr, 0);
}
static void takChanged() {                              // switched on or off, another name, signed out
  if (!takKeep("/tak", app->tak.me.dump())) {
    app->toast("The ATAK settings could not be saved");
  }
  if (app->tak.on()) {
    takStart();
  }
  if (takNet) {
    takNet->setup(app->tak.me);
  }
}
static void takBegin() {
  Tak &t = app->tak;
  t.rnd = [] { return esp_random(); };
  t.send = [](const TakOut &o) {
    if (takNet) {
      takNet->post(o);
    }
  };
  t.onMessage = [](const MeshMsg &m, bool alarm) {
    if (m.from != Tak::ME) {
      wake();
    }
    if (alarm) {
      app->toast((app->tak.nameOf(m.from) + ": " + m.text).c_str());
    }
    app->dirty = true;
  };
  t.me.load(takKept("/tak"));
  t.begin();
  t.loadMsgs(takKept("/takmsgs"));
  app->onTak = takChanged;
  app->onTakSignIn = [](const std::string &host, const std::string &user, const std::string &pass) {
    takStart();
    takNet->setup(app->tak.me);
    takNet->signIn(host, user, pass);
  };
  app->onTakAnswer = [](bool yes) { takNet->answer(yes); };
  if (t.on()) {
    takStart();
    takNet->setup(t.me);
  }
}
static void takPoll(uint32_t ms) {                      // from loop()
  static uint32_t looked = 0;
  if (!takNet || ms - looked < 50) {
    return;
  }
  looked = ms;
  std::vector<TakIn> in;
  std::vector<std::pair<uint32_t, bool>> sent;
  TakNews n;
  takNet->take(in, sent, n);
  app->takNews(in, sent, n);
  if (takNet->takeSignIn(app->tak.me)) {
    app->tak.me.server = true;
    takChanged();
  }
  if (n.sign == TakNews::WORKING) {
    idleAt = ms;                                        // the screen stays on until the answer is there
  }
}
