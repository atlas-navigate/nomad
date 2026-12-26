// Settings: Wi-Fi, ATLAS, display, time, battery, about, reset. Part of App (app.h).
#pragma once
namespace nomad {
inline void App::drawSettings(Gfx &g) {
  page(g, "Settings");
  row(g, "Wi-Fi", st.wifiUp ? st.wifiName : "Not connected", [this] { openWifi(); });
  row(g, "ATLAS", st.atlas == AtlasLink::ONLINE ? "Connected" : st.atlas == AtlasLink::UNPAIRED ? "Not paired" : "Looking", [this] { open(S_ATLAS); });
  row(g, "Mesh radio", radio && radio->powerBad() ? "Power needs fixing" : st.radioOk ? "On" : "Off", [this] { open(S_RADIO); });
  row(g, "ATAK", takState(), [this] { open(S_TAK); });
  row(g, "GPS and compass", "", [this] { open(GPS); });
  row(g, "Display", std::to_string(set.brightness) + "%", [this] { open(S_DISPLAY); });
  row(g, "Date and time", ZONES[set.zone < ZONE_COUNT ? set.zone : 0].name, [this] { open(S_TIME); });
  row(g, "Battery", batteryText(), [this] { open(S_BATTERY); });
  row(g, "Wi-Fi and Bluetooth chip", olderVersion(st.wifiChip, st.wifiChipNew) ? "Update" : "", [this] { open(S_CHIP); });
  row(g, "Software update", up.running() ? "Updating" : up.version.empty() ? "" : "Version " + up.version, [this] { open(S_UPDATE); });
  row(g, "About NOMAD", "Version " NOMAD_VERSION, [this] { open(S_ABOUT); });
  row(g, "Reset", "", [this] { open(S_RESET); });
  endPage(g);
}

// ---------------------------------------------------------------- Wi-Fi
inline void App::openWifi() {
  open(S_WIFI);
  wifiMsg_.clear();
  scanned_ = false;
  if (wifi) {
    scanId_ = wifi->scan(WifiManager::USER);
  }
}
inline void App::joinNet(const Net &n) {
  joining_ = n.ssid;
  wifiMsg_ = "Joining " + n.ssid + "...";
  wifiBad_ = false;
  joinId_ = wifi->join(WifiManager::USER, n, 20000);
  screen = S_WIFI;                                      // back to the list, where the answer appears
  scroll_ = 0;
  while (!trail_.empty() && trail_.back().s != SETTINGS) {
    trail_.pop_back();
  }
}
inline void App::askPassword(const std::string &ssid, const std::string &error) {
  Entry e;
  e.title = "Wi-Fi password";
  e.hint = "For " + ssid;
  e.error = error;
  e.secret = true;
  e.max = 63;
  e.ok = "Join";
  e.done = [this, ssid](const std::string &v) -> std::string {
    if (v.size() < 8) {
      return "A Wi-Fi password has at least 8 characters.";
    }
    joinNet({ssid, v});
    return "";
  };
  ask(e);
}
inline void App::wifiTick() {                           // answers from the Wi-Fi task
  if (!wifi) {
    return;
  }
  WifiEnd end;
  if (scanId_ && wifi->done(scanId_, &end, &nets_)) {
    scanId_ = 0;
    scanned_ = true;
    dirty = true;
  }
  if (!joinId_ || !wifi->done(joinId_, &end)) {
    return;
  }
  joinId_ = 0;
  dirty = true;
  wifiBad_ = end != WifiEnd::OK;
  switch (end) {
    case WifiEnd::OK: wifiMsg_ = "Connected to " + joining_ + "."; break;
    case WifiEnd::WRONG_PASSWORD: wifiMsg_ = "Wrong password for " + joining_ + "."; break;
    case WifiEnd::NOT_FOUND: wifiMsg_ = joining_ + " was not found. Move closer and look again."; break;
    case WifiEnd::NO_ADDRESS: wifiMsg_ = joining_ + " let NOMAD in but gave it no address. Restarting that router may help."; break;
    default: wifiMsg_ = "Could not join " + joining_ + ".";
  }
  if (screen != S_WIFI) {
    toast(end == WifiEnd::OK ? "Wi-Fi connected" : "Wi-Fi did not connect");
  }
}
inline void App::drawWifi(Gfx &g) {
  page(g, "Wi-Fi");
  if (!wifi) {
    note(g, "Wi-Fi is not ready.");
    endPage(g);
    return;
  }
  bool held = wifi->held(), off = wifi->off();
  if (!wifiMsg_.empty()) {
    note(g, wifiMsg_, wifiBad_ ? ORANGE : TXT);
  }
  if (st.wifiUp) {
    row(g, st.wifiName, "Disconnect", [this] {
      wifi->disconnect();
      wifiMsg_ = "Disconnected. NOMAD stays off Wi-Fi until you pick a network.";
      wifiBad_ = false;
    }, held ? "You picked this network. NOMAD stays on it." : "Connected");
  } else if (!joinId_) {
    row(g, off ? "Wi-Fi is off" : "Not connected", "");
  }
  if (held || off) {
    row(g, "Follow ATLAS", "", [this] {
      wifi->followAtlas();
      wifiMsg_ = "NOMAD picks the network again: ATLAS's first, then your saved ones.";
      wifiBad_ = false;
    }, off ? "Turns Wi-Fi back on. NOMAD joins ATLAS's network, or a saved one." : "Lets NOMAD move with ATLAS to another network.");
  }
  heading(g, scanId_ ? "Looking for networks..." : "Networks nearby");
  for (auto &n : nets_) {
    if (n.ssid.empty() || (st.wifiUp && n.ssid == st.wifiName)) {
      continue;
    }
    bool login = n.kind == WifiKind::LOGIN;
    std::string sub = login ? "Needs a user name. NOMAD can't join these." : wifi->knows(n.ssid) ? "Saved" : n.kind == WifiKind::OPEN ? "Open, no password" : "";
    std::string ssid = n.ssid;
    bool isOpen = n.kind == WifiKind::OPEN;
    row(g, ssid, n.rssi > -60 ? "Strong" : n.rssi > -75 ? "Good" : "Weak", login ? std::function<void()>() : [this, ssid, isOpen] {
      if (wifi->knows(ssid)) {
        net_ = ssid;
        open(S_NETWORK);
      } else if (isOpen) {
        joinNet({ssid, ""});
      } else {
        askPassword(ssid);
      }
    }, sub);
  }
  if (scanned_ && !scanId_ && nets_.empty()) {
    note(g, "No networks found. NOMAD's Wi-Fi is 2.4 GHz only: a network that is 5 GHz only can't be seen.");
  }
  if (!scanId_) {
    row(g, "Look again", "", [this] { scanId_ = wifi->scan(WifiManager::USER); });
  }
  row(g, "Join a hidden network", "", [this] {
    Entry e;
    e.title = "Hidden network";
    e.hint = "Type its exact name.";
    e.max = 32;
    e.ok = "Next";
    e.done = [this](const std::string &v) -> std::string {
      if (v.empty()) {
        return "Type a name.";
      }
      std::string name = v;
      choose({"Password", "Does " + name + " have a password?", {{"Yes", 1}, {"No, it is open", 0}}, 1, [this, name](int yes) {
        if (yes) {
          askPassword(name);
        } else {
          joinNet({name, ""});
        }
      }});
      return "";
    };
    ask(e);
  });
  auto saved = wifi->savedNames();
  if (!saved.empty()) {
    heading(g, "Saved networks");
    for (auto &s : saved) {
      row(g, s, "", [this, s] {
        net_ = s;
        open(S_NETWORK);
      });
    }
  }
  note(g, "Networks that ask for a user name, or that open a sign-in web page, don't work with NOMAD. NOMAD's Wi-Fi is 2.4 GHz only.", DIM, F13);
  endPage(g);
}
inline void App::drawNetwork(Gfx &g) {
  page(g, net_.c_str());
  note(g, st.wifiUp && st.wifiName == net_ ? "Connected." : "NOMAD has the password for this network.");
  if (!(st.wifiUp && st.wifiName == net_)) {
    bigButton(g, "Join", ORANGE, 0x10171F, [this] { joinNet(wifi->savedNet(net_)); });
    bigButton(g, "Use another password", LINE, TXT, [this] { askPassword(net_); });
  }
  bigButton(g, "Forget this network", LINE, RED, [this] {
    wifi->forget(net_);
    back();
  });
  endPage(g);
}

// ---------------------------------------------------------------- ATLAS
inline void App::forgetAtlas() {
  confirm({"Forget ATLAS?", "NOMAD deletes its key for this ATLAS and the Wi-Fi networks ATLAS shared. To connect again, the owner has to allow NOMAD again.", "Forget", true, [this] {
    if (onAtlasForget) {
      onAtlasForget();
    }
  }});
}
inline void App::drawAtlasSettings(Gfx &g) {
  page(g, "ATLAS");
  bool paired = st.atlas != AtlasLink::UNPAIRED && st.atlas != AtlasLink::WAIT_APPROVAL;
  row(g, "Status", st.atlas == AtlasLink::ONLINE ? "Connected" : paired ? "Looking for it" : "Not paired", nullptr, st.atlasName);
  toggle(g, "Open ATLAS when connected", set.openAtlas, [this] {
    set.openAtlas = !set.openAtlas;
    onSettings();
  }, "Never while you are navigating or typing.");
  if (paired) {
    row(g, "Forget this ATLAS", "", [this] { forgetAtlas(); });
  } else {
    row(g, "Pair with ATLAS", "", [this] {
      open(ATLAS);
      if (st.atlas == AtlasLink::UNPAIRED && onAtlasPair) {
        onAtlasPair(true);
      }
    }, "Turn on ATLAS's hotspot first. Its owner then taps Allow.");
  }
  endPage(g);
}

// ---------------------------------------------------------------- display and time
inline void App::drawDisplay(Gfx &g) {
  page(g, "Display");
  row(g, "Brightness", std::to_string(set.brightness) + "%", [this] {
    choose({"Brightness", "A bright screen uses the most battery.", {{"100%", 100}, {"80%", 80}, {"60%", 60}, {"40%", 40}, {"20%", 20}, {"8%", 8}}, set.brightness, [this](int v) {
      set.brightness = v;
      onSettings();
    }});
  });
  auto secs = [](int s) { return s == 0 ? std::string("Never") : s < 60 ? std::to_string(s) + " seconds" : std::to_string(s / 60) + (s == 60 ? " minute" : " minutes"); };
  row(g, "Screen turns off after", secs(set.screenSecs), [this, secs] {
    Pick p{"Screen turns off after", "It stays on while you navigate.", {}, set.screenSecs, [this](int v) {
      set.screenSecs = v;
      onSettings();
    }};
    for (int s : {15, 30, 60, 120, 300, 600, 0}) {
      p.items.push_back({secs(s), s});
    }
    choose(p);
  });
  row(g, "Map colors", night ? "Night" : "Day", [this] {
    night = !night;
    onSettings();
  });
  endPage(g);
}
inline void App::drawTime(Gfx &g) {
  page(g, "Date and time");
  char t[24] = "--:--";
  if (now) {
    clock(now, t, 24);
  }
  static const char *FROM[] = {"Nothing yet", "The internet", "ATLAS", "GPS"};
  row(g, "Time now", t);
  row(g, "The time comes from", FROM[st.timeFrom], nullptr, "NOMAD has no clock battery. After it is switched on it asks GPS first, then ATLAS, then the internet.");
  row(g, "Time zone", ZONES[set.zone < ZONE_COUNT ? set.zone : 0].name, [this] {
    Pick p{"Time zone", "Daylight saving time changes by itself. Arizona and Hawaii have none.", {}, set.zone, [this](int v) {
      set.zone = v;
      setZone(v);
      onSettings();
    }};
    for (int i = 0; i < ZONE_COUNT; i++) {
      p.items.push_back({ZONES[i].name, i});
    }
    choose(p);
  });
  row(g, "Clock", st.hour24 ? "24 hour" : "12 hour", [this] {
    st.hour24 = !st.hour24;
    onSettings();
  });
  endPage(g);
}

// ---------------------------------------------------------------- battery, about, reset
inline void App::onBattery(int mv) {
  Load load;
  load.screen = lit;
  load.atlas = screen == VIEW;                          // ATLAS's page is streamed only while it is open
  load.brightness = set.brightness;
  power.sample(mv, load, ms);
  int percent = power.present ? power.percent : -1;
  std::string left = power.left();
  st.millivolts = mv;
  dirty |= percent != st.battery || left != st.batteryLeft || power.charging != st.charging || screen == S_BATTERY;
  st.battery = percent;
  st.batteryLeft = left;
  st.charging = power.charging;
  if (percent < 0 || power.charging || percent > 20) {
    warned_ = 100;
  } else {
    for (int at : {5, 15}) {
      if (percent <= at && warned_ > at) {
        warned_ = at;
        char t[64];
        snprintf(t, 64, "Battery at %d%%. Charge NOMAD soon", percent);
        toast(t);
        if (onBatteryLow) {
          onBatteryLow();
        }
      }
    }
  }
  // NOMAD can't switch the charger off, so all it can do is say it, and light the screen for it.
  if (mv > BATTERY_MAX_MV) {
    high_++;
  } else if (mv < BATTERY_MAX_MV - 100) {
    high_ = 0;
  }
  if ((high_ >= 2) != st.batteryHigh) {
    st.batteryHigh = high_ >= 2;
    dirty = true;
    if (st.batteryHigh) {
      toast("Battery voltage too high. Unplug USB");
      if (onBatteryLow) {
        onBatteryLow();
      }
    }
  }
  if (power.empty && !wasEmpty_ && onBatteryEmpty) {
    onBatteryEmpty();
  }
  wasEmpty_ = power.empty;
}
inline void App::drawBattery(Gfx &g) {
  page(g, "Battery");
  char v[16];
  snprintf(v, 16, "%d.%02d V", st.millivolts / 1000, st.millivolts % 1000 / 10);
  if (st.batteryHigh) {
    warning(g, "The battery voltage is too high. A battery should never be above 4.2 V. Unplug USB, then the battery if there is one. Don't connect a battery again until you know the cause.");
  }
  row(g, "Charge", batteryText());
  row(g, "Time left", st.batteryHigh ? "-" : st.batteryLeft.empty() ? "Working it out" : st.batteryLeft);
  row(g, "Voltage", st.millivolts ? v : "-");
  row(g, "Battery size", std::to_string(set.batteryMah) + " mAh", [this] {
    Entry e;
    e.title = "Battery size";
    e.hint = "The number printed on the battery, in mAh.";
    e.value = std::to_string(set.batteryMah);
    e.numbers = true;
    e.max = 5;
    e.done = [this](const std::string &t) -> std::string {
      int n = atoi(t.c_str());
      if (t.find_first_not_of("0123456789") != std::string::npos || n < 500 || n > 20000) {
        return "Type a number from 500 to 20000.";
      }
      set.batteryMah = n;
      power.setCapacity(n);
      onSettings();
      return "";
    };
    ask(e);
  });
  note(g, "NOMAD can only measure the battery's voltage, so these are estimates. They get better after the battery has been used from full to nearly empty once.", DIM, F13);
  endPage(g);
}

// ---------------------------------------------------------------- new versions of NOMAD
inline std::string App::updateBlocked() const {
  if (nav.active) {
    return "Stop navigating first. NOMAD restarts to update.";
  }
  if (radio && radio->busy()) {
    return "Wait until the mesh radio's settings are saved.";
  }
  if (st.chipUpdate >= 0) {
    return "Wait until the Wi-Fi and Bluetooth chip is updated.";
  }
  if (st.battery >= 0 && st.battery < 30 && !st.charging) {
    return "Charge NOMAD first. An update needs at least 30%, or a charger.";
  }
  return "";
}
inline void App::drawUpdate(Gfx &g) {
  page(g, "Software update");
  row(g, "This version", NOMAD_VERSION);
  if (!onUpdateLook) {
    note(g, "This copy of NOMAD was built without a release key, so it can't update itself. Load a released version over USB once. After that, updates come over Wi-Fi.");
    endPage(g);
    return;
  }
  if (up.step == UpdateNews::DONE) {
    row(g, "New version", up.version);
    note(g, nav.active ? "Installed. NOMAD restarts when you stop navigating." : "Installed. NOMAD restarts now.", GREEN);
  } else if (up.running()) {
    row(g, "New version", up.version);
    note(g, (up.step == UpdateNews::LOADING ? "Downloading: " : "Installing: ") + std::to_string(up.percent) + "%", ORANGE);
    note(g, up.step == UpdateNews::LOADING ? "You can go on using NOMAD." : "Don't switch NOMAD off.");
  } else {
    if (!upUndone.empty()) {
      warning(g, "Version " + upUndone + " did not start properly, so NOMAD went back to this one.");
    }
    if (!up.problem.empty()) {
      warning(g, up.problem);
    }
    if (!up.version.empty()) {
      row(g, "New version", up.version);
      for (size_t at = 0; at < up.notes.size();) {
        size_t end = std::min(up.notes.find('\n', at), up.notes.size());
        note(g, up.notes.substr(at, end - at));
        at = end + 1;
      }
      std::string no = updateBlocked();
      if (!st.wifiUp) {
        no = "Connect to a Wi-Fi network with internet first.";
      }
      if (!no.empty()) {
        note(g, no, ORANGE);
      } else {
        bigButton(g, "Install", ORANGE, 0x10171F, [this] {
          confirm({"Install version " + up.version + "?", "NOMAD downloads it, then restarts. Your settings, messages, saved places and map stay. If the new version does not start properly, NOMAD goes back to this one by itself.", "Install", false, [this] {
            if (updateBlocked().empty() && !up.running() && !up.version.empty()) {
              onUpdateInstall();
            }
          }});
        });
      }
    } else if (up.step == UpdateNews::LOOKING) {
      note(g, "Looking...");
    } else if (!st.wifiUp) {
      note(g, "Connect to a Wi-Fi network with internet. NOMAD then looks for a new version by itself, once a day.");
    } else if (up.looked) {
      note(g, "This is the newest version.", GREEN);
    }
    if (st.wifiUp && up.step == UpdateNews::IDLE) {
      bigButton(g, "Look now", LINE, TXT, [this] { onUpdateLook(); });
    }
    note(g, "New versions come from NOMAD's page on GitHub. NOMAD only installs one that is signed by its makers.", DIM, F13);
  }
  endPage(g);
}
inline void App::drawAbout(Gfx &g) {
  page(g, "About NOMAD");
  row(g, "NOMAD version", NOMAD_VERSION);
  row(g, "Mesh radio firmware", radio && !radio->version.empty() ? radio->version : "Not known yet");
  row(g, "Wi-Fi chip firmware", st.wifiChip.empty() ? "Not known yet" : st.wifiChip);
  if (st.roadsOk) {
    char n[48];
    row(g, "Map card", std::string(R.H.region, strnlen(R.H.region, 32)), nullptr, "Made on " + std::string(R.H.built, strnlen(R.H.built, 32)));
    snprintf(n, 48, "%.1f million", R.H.roads / 1e6);
    row(g, "Road pieces on the card", n);
    snprintf(n, 48, "%.1f million", R.H.places.count / 1e6);
    row(g, "Places on the card", n);
  } else {
    row(g, "Map card", st.sdOk ? "No roads on it" : "Not found");
  }
  row(g, "Licenses and map credit", "", [this] { open(S_LICENSES); });
  note(g, "Map data from OpenStreetMap. openstreetmap.org/copyright", TXT);
  endPage(g);
}
inline void App::drawLicenses(Gfx &g) {
  page(g, "Licenses");
  note(g, "Map data: (c) OpenStreetMap contributors, Open Database License (ODbL). openstreetmap.org/copyright", TXT);
  note(g, "Map drawing data: Protomaps, made from OpenStreetMap.");
  note(g, "Letters: Inter, SIL Open Font License.");
  note(g, "Screen start-up code: MIT (ultramcu) and Apache 2.0 (Waveshare). Touch driver: Apache 2.0.");
  note(g, "QR codes: Project Nayuki, MIT License.");
  note(g, "Drone Remote ID: Open Drone ID, Apache License 2.0.");
  note(g, "Bluetooth maker names: Nordic Semiconductor, BSD 3-Clause License.");
  note(g, "Magnetic north: World Magnetic Model 2025, public domain.");
  note(g, "The mesh radio is a separate device that runs Meshtastic (GPL 3.0). NOMAD's list of its settings is made from Meshtastic's own definition files (GPL 3.0). Meshtastic is a trademark of Meshtastic LLC.");
  endPage(g);
}
inline void App::drawReset(Gfx &g) {
  page(g, "Reset");
  note(g, "This erases what NOMAD itself has saved: its settings, all messages, saved places, saved Wi-Fi networks, the link with ATLAS and the sign-in to a TAK Server.", TXT);
  note(g, "It does not change the mesh radio's settings, and it does not touch the map card.");
  bigButton(g, "Erase NOMAD's settings", LINE, RED, [this] {
    confirm({"Erase everything?", "Settings, messages, saved places, saved networks, the link with ATLAS and the TAK Server sign-in will be gone. This can't be undone. NOMAD then restarts.", "Erase", true, [this] {
      if (onReset) {
        onReset();
      }
    }});
  });
  endPage(g);
}
}  // namespace nomad
