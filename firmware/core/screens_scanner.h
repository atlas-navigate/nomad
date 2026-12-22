// The Scanner's pages, and the page of the chip that does Wi-Fi and Bluetooth. Part of App (app.h).
#pragma once
namespace nomad {
inline void App::scanTick() {
  bool open = lit && (screen == SCAN || screen == SCAN_ITEM || screen == SCAN_HELP);
  if (screen == SCAN) {
    scan.focus.clear();
  }
  scan.tick(ms, now, open, wifi, st.wifiUp, mesh.nodes, mesh.me);
  if (scan.changed) {
    scan.changed = false;
    dirty = true;
  }
}
inline std::string App::since(int s) {
  if (s < 0) {
    return "not heard yet";
  }
  if (s < 5) {
    return "now";
  }
  if (s < 60) {
    return std::to_string(s) + " s ago";
  }
  if (s < 3600) {
    return std::to_string(s / 60) + " min ago";
  }
  return s < 86400 ? std::to_string(s / 3600) + " h ago" : std::to_string(s / 86400) + (s < 172800 ? " day ago" : " days ago");
}
inline bool App::chipOld(const std::string &has, const std::string &wants) {
  int a[3] = {}, b[3] = {};
  if (sscanf(has.c_str(), "%d.%d.%d", a, a + 1, a + 2) != 3 || sscanf(wants.c_str(), "%d.%d.%d", b, b + 1, b + 2) != 3) {
    return false;
  }
  return std::lexicographical_compare(a, a + 3, b, b + 3);
}
inline bool App::scanProblem(Gfx &g) {                  // Bluetooth is not there: say why
  if (!scan.hal.bluetoothState || scan.hal.bluetoothState() != 2) {
    return false;
  }
  if (chipOld(st.wifiChip, st.wifiChipNew)) {
    warning(g, "Bluetooth did not start. The Wi-Fi and Bluetooth chip has old software.");
    bigButton(g, "See the update", ORANGE, 0x10171F, [this] { open(S_CHIP); });
  } else {
    warning(g, "Bluetooth did not start. Switch NOMAD off and on. Wi-Fi networks and mesh radios are still shown.");
  }
  return true;
}
inline void App::drawScan(Gfx &g) {
  header(g, "Scanner", true);
  g.round(g.W - 62, 46, 44, 44, 22, CARD);
  g.textC(g.W - 40, 56, "?", F20, BLUE);
  hit({g.W - 80, 40, 80, 56}, [this] { open(SCAN_HELP); });
  static const char *NAMES[] = {"All", "Bluetooth", "Wi-Fi", "Mesh", "Drones"};
  static const int WIDE[] = {64, 124, 84, 84, 96};
  int x = 8;
  for (int i = 0; i < 5; i++) {
    g.round(x + 2, 100, WIDE[i] - 4, 44, 22, i == filter_ ? ORANGE : CARD);
    g.textC(x + WIDE[i] / 2, 111, NAMES[i], F16, i == filter_ ? 0x10171F : TXT);
    hit({x, 96, WIDE[i], 52}, [this, i] {
      filter_ = i;
      scroll_ = 0;
    });
    x += WIDE[i] + 3;
  }
  pageEnd_ = bar_;
  const int top = 152;
  y_ = top + 4 - scroll_;
  g.setClip({0, top, g.W, pageEnd_ - top});
  scanProblem(g);
  bool any = false;
  for (auto &p : scan.all) {
    const Found &f = *p;
    int group = f.kind == F_BLUETOOTH ? 1 : f.kind == F_MESH ? 3 : f.kind == F_DRONE ? 4 : 2;
    if (filter_ && group != filter_) {
      continue;
    }
    any = true;
    if (y_ + 72 > top && y_ < pageEnd_) {
      g.round(12, y_, g.W - 24, 68, 16, CARD);
      std::string name = !f.name.empty() ? f.name : !f.type.empty() ? f.type : "Unnamed device";
      std::string sub = !f.name.empty() && !f.type.empty() ? f.type : "";
      if (!f.maker.empty() && f.maker != name) {
        sub += (sub.empty() ? "" : ", ") + f.maker;
      }
      if (f.kind == F_MESH && f.hops >= 0) {
        sub += f.hops ? ", " + std::to_string(f.hops) + (f.hops > 1 ? " hops" : " hop") : ", direct";
      }
      sub += (sub.empty() ? "" : ", ") + since(f.age);
      int bars = f.signal < -190 ? 0 : f.signal > -55 ? 4 : f.signal > -67 ? 3 : f.signal > -80 ? 2 : 1;
      if (f.kind == F_MESH && bars) {
        bars = f.snr > 5 ? 4 : f.snr > 0 ? 3 : f.snr > -10 ? 2 : 1;
      }
      for (int i = 0; i < 4 && f.signal > -190; i++) {
        g.round(g.W - 62 + i * 9, y_ + 42 - i * 6, 6, 8 + i * 6, 2, i < bars ? GREEN : LINE);
      }
      if (f.tracker) {
        g.circle(34, y_ + 23, 5, ORANGE);
      } else if (f.kind == F_DRONE) {
        g.circle(34, y_ + 23, 5, BLUE);
      }
      bool dot = f.tracker || f.kind == F_DRONE;
      g.textFit(dot ? 48 : 28, y_ + 12, g.W - 106 - (dot ? 20 : 0), name.c_str(), F16, TXT);
      g.textFit(28, y_ + 38, g.W - 106, sub.c_str(), F13, DIM);
      int from = std::max(y_, top), end = std::min(y_ + 72, pageEnd_);
      std::string key = f.key;
      if (end > from) {
        hit({12, from, g.W - 24, end - from}, [this, key] {
          open(SCAN_ITEM);
          scan.focus = key;
        });
      }
    }
    y_ += 74;
  }
  if (!any) {
    y_ += 20;
    note(g, filter_ == 4 ? "No drones heard. Most drones send Remote ID while they fly, but not every one can be heard here. See ?." : filter_ == 3 ? "No mesh radios heard yet." : "Listening...");
  }
  endPage(g);
}
inline void App::drawScanItem(Gfx &g) {
  const Found *f = scan.find(scan.focus);
  if (!f) {
    page(g, "Scanner");
    note(g, "It has not been heard for a while.");
    endPage(g);
    return;
  }
  std::string name = !f->name.empty() ? f->name : !f->type.empty() ? f->type : "Unnamed device";
  page(g, name.c_str());
  const int drawn = y_;
  g.round(12, drawn, g.W - 24, 190, 16, CARD);
  char b[64];
  if (f->kind == F_NETDEVICE) {
    g.text(30, drawn + 14, "On this Wi-Fi network", F16, TXT);
    g.text(30, drawn + 44, "There is no signal to show: it was heard over the network.", F13, DIM);
  } else if (f->signal < -190) {
    g.text(30, drawn + 14, f->kind == F_MESH && f->hops > 0 ? "Heard through other radios" : "No signal yet", F16, TXT);
    g.text(30, drawn + 44, "Its own signal is not known.", F13, DIM);
  } else {
    if (f->kind == F_MESH) {
      snprintf(b, 64, "%.1f dB above the noise", f->snr);
    } else {
      snprintf(b, 64, "%d dBm", int(std::lround(f->signal)));
    }
    g.text(30, drawn + 14, "Signal", F16, DIM);
    g.text(g.W - 30 - Gfx::width(F16, b), drawn + 14, b, F16, TXT);
    const int x0 = 30, w = g.W - 60, y0 = drawn + 50, h = 108;
    for (int i = 0; i <= 2; i++) {
      g.rect(x0, y0 + i * h / 2, w, 1, LINE);
    }
    const float high = f->kind == F_MESH ? -90 : -30, low = f->kind == F_MESH ? -140 : -100;
    bool have = false;
    V2 last{};
    for (int i = 59; i >= 0; i--) {                     // the newest is on the right
      if (!f->past[i]) {
        continue;
      }
      V2 p{x0 + w * (59 - i) / 59.f, y0 + h * std::clamp((high - f->past[i]) / (high - low), 0.f, 1.f)};
      if (have) {
        g.line(last, p, 3, BLUE);
      } else {
        g.circle(p.x, p.y, 2, BLUE);
      }
      last = p;
      have = true;
    }
    g.text(x0, y0 + h + 8, "1 minute ago", F13, DIM);
    g.text(x0 + w - Gfx::width(F13, "now"), y0 + h + 8, "now", F13, DIM);
  }
  y_ += 200;
  if (f->tracker) {
    note(g, "This is made to find lost things, such as keys. If it isn't yours and it keeps moving along with you, look for it. A phone can help to find it.", ORANGE);
  }
  row(g, "Last heard", since(f->age));
  if (!f->type.empty()) {
    row(g, "Kind", f->type);
  }
  if (!f->maker.empty()) {
    row(g, "Maker", f->maker);
  }
  if (f->kind == F_MESH && f->hops >= 0) {
    row(g, "Distance over the mesh", f->hops ? std::to_string(f->hops) + (f->hops > 1 ? " hops" : " hop") : "Direct");
  }
  if (f->drone) {
    const ODID_UAS_Data &d = *f->drone;
    note(g, "Self-reported. The drone says this about itself, and it can be wrong or faked.", ORANGE);
    std::string id = Scanner::droneId(d);
    row(g, "ID", id.empty() ? "Not heard yet" : id);
    if (d.LocationValid) {
      const ODID_Location_data &l = d.Location;
      row(g, "State", l.Status == ODID_STATUS_GROUND ? "On the ground" : l.Status == ODID_STATUS_AIRBORNE ? "Flying" : l.Status == ODID_STATUS_EMERGENCY ? "Emergency" : "Not said");
      bool placed = (l.Latitude != 0 || l.Longitude != 0) && std::fabs(l.Latitude) <= 90 && std::fabs(l.Longitude) <= 180;
      if (placed) {
        snprintf(b, 64, "%.5f, %.5f", l.Latitude, l.Longitude);
        row(g, "Position", b);
        if (fix.valid) {
          double dy = (l.Latitude - fix.lat) * 111320, dx = (l.Longitude - fix.lon) * 111320 * cos(fix.lat * M_PI / 180);
          distText(std::sqrt(dx * dx + dy * dy), b, 64);
          row(g, "From here", b);
        }
      } else {
        row(g, "Position", "Not known");
      }
      if (l.Height > -1000) {
        snprintf(b, 64, "%.0f ft", l.Height * 3.28084);
        row(g, "Height", b, nullptr, l.HeightType == ODID_HEIGHT_REF_OVER_GROUND ? "Above the ground" : "Above where it took off");
      } else if (l.AltitudeGeo > -1000) {
        snprintf(b, 64, "%.0f ft", l.AltitudeGeo * 3.28084);
        row(g, "Height", b, nullptr, "Above sea level, about");
      } else {
        row(g, "Height", "Not known");
      }
      if (l.SpeedHorizontal < 254.5f) {
        snprintf(b, 64, "%.0f mph", l.SpeedHorizontal * 2.23694);
        row(g, "Speed", b);
      } else {
        row(g, "Speed", "Not known");
      }
    }
  }
  for (size_t at = 0; at < f->extra.size();) {
    size_t tab = f->extra.find('\t', at), end = f->extra.find('\n', at);
    if (tab == std::string::npos || end == std::string::npos) {
      break;
    }
    row(g, f->extra.substr(at, tab - at), f->extra.substr(tab + 1, end - tab - 1));
    at = end + 1;
  }
  endPage(g);
}
inline void App::drawScanHelp(Gfx &g) {
  page(g, "About the Scanner");
  scanProblem(g);
  note(g, "The Scanner only listens. It never connects to anything, and never disturbs anything. Nothing is saved: the list is gone when you leave.", TXT);
  heading(g, "It can find");
  note(g, "Bluetooth devices that announce themselves, with who made them. Item trackers such as AirTags have an orange dot.");
  note(g, "2.4 GHz Wi-Fi networks. When NOMAD is on a network, also devices there that announce themselves, such as printers. For that it asks the network one short question a minute.");
  note(g, "Mesh radios your own radio has heard, with how many hops away they are.");
  note(g, "Drones that send Remote ID over ordinary Bluetooth.");
  heading(g, "It can't find");
  note(g, "Drones that send Remote ID only over Wi-Fi or long-range Bluetooth, and drones that send none.");
  note(g, "Airplanes. NOMAD has no receiver for them.");
  note(g, "Older Bluetooth devices such as many headsets and car kits (Classic Bluetooth), and devices that are already connected and stay silent.");
  note(g, "Phones and laptops on other people's Wi-Fi, and 5 GHz networks.");
  heading(g, "Good to know");
  note(g, "This is not a count of people. One person can carry many devices, and a phone changes its address every few minutes, so it can show up more than once.");
  note(g, "Signal says roughly how near something is. Walls and bodies weaken it.");
  endPage(g);
}

// ---------------------------------------------------------------- the ESP32-C6
inline void App::drawChip(Gfx &g) {
  page(g, "Wi-Fi and Bluetooth chip");
  bool old = chipOld(st.wifiChip, st.wifiChipNew);
  row(g, "Its software", st.wifiChip.empty() ? "Not known yet" : st.wifiChip);
  row(g, "NOMAD is made for", st.wifiChipNew.empty() ? "-" : st.wifiChipNew);
  if (st.chipUpdate == 101) {
    note(g, "Updated. NOMAD restarts now.", GREEN);
  } else if (st.chipUpdate >= 0) {
    note(g, "Updating: " + std::to_string(st.chipUpdate) + "%. Don't switch NOMAD off.", ORANGE);
  } else {
    if (st.chipUpdate == -2) {
      warning(g, "The update did not work. The old software is still there. Check the Wi-Fi and try again.");
    }
    if (!old) {
      note(g, st.wifiChip.empty() ? "NOMAD could not read it. Switch NOMAD off and on." : "No update is needed.");
    } else if (!st.wifiUp) {
      note(g, "It needs an update. Connect to a Wi-Fi network with internet first.", ORANGE);
    } else {
      note(g, "It needs an update. NOMAD downloads it from Espressif, the maker of the chip.");
      bigButton(g, "Update", ORANGE, 0x10171F, [this] {
        confirm({"Update the chip?", "Keep NOMAD plugged into USB power until it is done. Wi-Fi stops for a few minutes, and NOMAD restarts at the end.", "Update", false, [this] {
          if (onChipUpdate) {
            onChipUpdate();
          }
        }});
      });
    }
  }
  endPage(g);
}
}  // namespace nomad
