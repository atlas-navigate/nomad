// Pictures of the home screen and every settings page, with a pretend radio and pretend Wi-Fi networks behind them.
#pragma once
#include "../firmware/core/app.h"
namespace nomad {
struct Pages {                                          // a friend of App, so it can open any page
  App &a;
  std::function<void(const char *)> shot;
  Gfx &g;
  RadioConfig *radio = nullptr;
  std::function<void()> atEnd;                          // runs while the pretend radio and Wi-Fi are still there

  // The first thing on this page that is too small for a finger, or nothing. Rows cut off by the edge of a list don't count.
  std::string tooSmall() {
    for (auto &h : a.hits_) {
      Rect r = h.r;
      bool cut = r.y == (a.screen == App::SCAN ? 152 : 96) || r.y + r.h == a.pageEnd_;           // where the list begins
      if (r.w < 48 || (r.h < 48 && !cut) || r.x + r.w < 48 || r.x > 432) {
        char b[80];
        snprintf(b, 80, "%d,%d size %d x %d", r.x, r.y, r.w, r.h);
        return b;
      }
    }
    return "";
  }

  // Every text color on everything it is drawn on, in the look that is on now.
  std::vector<std::pair<std::string, float>> contrasts() {
    auto light = [](Color c) {
      auto one = [](float v) { return v <= .04045f ? v / 12.92f : powf((v + .055f) / 1.055f, 2.4f); };
      return .2126f * one((c >> 16) / 255.f) + .7152f * one((c >> 8 & 255) / 255.f) + .0722f * one((c & 255) / 255.f);
    };
    auto brightest = [&](const std::vector<uint16_t> &v, int from, int to) {
      Color most = 0;
      float l = -1;
      for (int i = from * 480; i < to * 480; i++) {
        const Color c = Color((v[i] >> 11) * 255 / 31) << 16 | Color((v[i] >> 5 & 63) * 255 / 63) << 8 | Color((v[i] & 31) * 255 / 31);
        if (light(c) > l) {
          l = light(c);
          most = c;
        }
      }
      return most;
    };
    std::vector<std::pair<std::string, float>> out;
    auto pair = [&](const char *what, Color text, Color on) {
      const float x = light(text), y = light(on);
      out.push_back({what, (std::max(x, y) + .05f) / (std::min(x, y) + .05f)});
    };
    const Color page = brightest(App::back_.calm, 0, 800), glass = brightest(App::back_.glass, 0, 800), sky = brightest(App::back_.wall, 0, 180), top = brightest(App::back_.wall, 0, 34);
    const Color day = mix(0xFFFFFF, App::BG, 27 / 32.f), tab = mix(brightest(App::back_.glass, 726, 800), App::ACCENT, 5 / 32.f);
    for (auto on : {std::make_pair("a page", page), std::make_pair("glass", glass), std::make_pair("glass over a white map", day), std::make_pair("the top of the home screen", top)}) {
      for (auto t : {std::make_pair("text", App::TXT), std::make_pair("quiet text", App::DIM), std::make_pair("highlight", App::ACCENT), std::make_pair("green", App::GREEN), std::make_pair("red", App::RED), std::make_pair("orange", App::ORANGE)}) {
        pair((std::string(t.first) + " on " + on.first).c_str(), t.second, on.second);
      }
    }
    pair("the date on the sky", App::TXT, sky);
    pair("the tab that is open", App::ACCENT, tab);
    pair("text on the direction card", App::TXT, App::NAV);
    pair("street on the direction card", App::SOFTTXT, App::NAV);
    pair("my own message", App::TXT, App::MINE);
    pair("letters of a person", App::SOFTTXT, App::SOFT);
    pair("a channel mark", App::TXT, App::LINE);
    pair("a key", App::TXT, App::CARD);
    pair("the space key", App::DIM, App::CARD);
    pair("a button", App::INK, App::ACCENT);
    pair("a red button", App::INK, App::RED);
    pair("a warning", App::WARMTXT, App::WARM);
    return out;
  }
  static std::string frame(int field, const std::string &d) {
    PbOut o;
    o.s(field, d);
    std::string f = "\x94\xc3";
    f += char(o.b.size() >> 8);
    f += char(o.b.size());
    return f + o.b;
  }
  void tell(const std::string &d) { a.mesh.feed((const uint8_t *)d.data(), d.size(), a.now); }
  void section(int slot, const std::string &body) {
    PbOut o;
    o.s(RADIO_SECTIONS[slot].num, body);
    tell(frame(RADIO_SECTIONS[slot].kind == RS_CONFIG ? 5 : 9, o.b));
  }
  std::string toastText() const { return a.toast_; }
  void readOut(int power) {
    PbOut meta;
    meta.s(1, "2.7.26.54e0d8d");
    tell(frame(13, meta.b));
    PbOut user, node;
    user.s(2, "Nomad radio");
    user.s(3, "NMD");
    node.u(1, a.mesh.me);
    node.s(2, user.b);
    tell(frame(4, node.b));
    for (int i = 0; i < RADIO_SECTION_COUNT; i++) {
      std::string b;
      auto put = [&](const char *n, int64_t v) { b = radioSet(b, *radioField(i, n), RadioValue::num(v)); };
      std::string n = RADIO_SECTIONS[i].name;
      if (n == "lora") {
        put("use_preset", 1);
        put("region", 1);
        put("hop_limit", 3);
        put("tx_enabled", 1);
        put("tx_power", power);
      } else if (n == "position") {
        put("position_broadcast_secs", 900);
        put("position_broadcast_smart_enabled", 1);
        put("gps_mode", 2);
      } else if (n == "display") {
        put("screen_on_secs", 10);
      } else if (n == "security") {
        b = radioSet(b, *radioField(i, "public_key"), RadioValue::text(std::string(32, 'k')));
        b = radioSet(b, *radioField(i, "private_key"), RadioValue::text(std::string(32, 'p')));
        put("serial_enabled", 1);
      } else if (n == "serial") {
        put("enabled", 1);
        put("rxd", 44);
        put("txd", 43);
        put("mode", 2);
        put("baud", 11);
      } else if (n == "mqtt") {
        b = radioSet(b, *radioField(i, "address"), RadioValue::text("mqtt.meshtastic.org"));
        b = radioSet(b, *radioField(i, "password"), RadioValue::text("secret"));
      }
      section(i, b);
    }
    for (int c = 0; c < 8; c++) {
      std::string b;
      PbOut idx;
      idx.u(1, c);
      b = c ? idx.b : "";
      if (c < 2) {
        b = radioSet(b, CH_FIELDS[CH_KEY], RadioValue::text(c ? std::string(32, 'q') : std::string(1, 1)));
        b = radioSet(b, CH_FIELDS[CH_NAME], RadioValue::text(c ? "Hikers" : ""));
        b = radioSet(b, CH_FIELDS[CH_ROLE], RadioValue::num(c ? 2 : 1));
        b = radioSet(b, CH_FIELDS[CH_MODULE], RadioValue::text(radioSet("", IN_MODULE_PRECISION, RadioValue::num(c ? 32 : 13))));
      }
      tell(frame(10, b));
    }
    a.mesh.synced = true;
    a.mesh.syncs++;
    radio->tick(a.ms);
  }
  // One picture for every screenful of a long page.
  void all(const std::string &name) {
    a.scroll_ = 0;
    int last = -1;
    for (int i = 1; i < 12; i++) {
      a.draw(g);
      a.draw(g);
      if (a.scroll_ == last) {
        break;
      }
      last = a.scroll_;
      shot((i == 1 ? name : name + "_" + std::to_string(i)).c_str());
      a.scroll_ += 560;
    }
    a.scroll_ = 0;
  }
  void go(App::Screen s) {
    a.trail_.clear();
    a.screen = App::HOME;
    a.open(App::SETTINGS);
    a.open(s);
  }
  void updates() {
    Status keep = a.st;
    go(App::S_UPDATE);
    shot("update_no_key");
    a.onUpdateLook = [] {};
    a.onUpdateInstall = [] {};
    a.st.wifiUp = false;
    shot("update_no_wifi");
    a.st.wifiUp = true;
    a.up.step = UpdateNews::LOOKING;
    shot("update_looking");
    a.up.step = UpdateNews::IDLE;
    a.up.looked = true;
    shot("update_newest");
    a.up.looked = false;
    a.up.problem = "GitHub could not be reached. Check that this Wi-Fi has internet.";
    shot("update_unreachable");
    a.up.problem.clear();
    a.up.version = "1.3.0";
    a.up.notes = "The next turn is shown earlier.\nThe map card is read faster.\nThe Scanner knows more kinds of devices.";
    all("update_available");
    a.screen = App::HOME;
    shot("home_update");
    go(App::S_UPDATE);
    a.confirm({"Install version 1.3.0?", "NOMAD downloads it, then restarts. Your settings, messages, saved places and map stay. If the new version does not start properly, NOMAD goes back to this one by itself.", "Install", false, [] {}});
    shot("update_confirm");
    a.back();
    a.st.battery = 12;
    all("update_battery_low");
    a.st.battery = 82;
    a.up.step = UpdateNews::LOADING;
    a.up.percent = 37;
    shot("update_loading");
    a.up.step = UpdateNews::WRITING;
    shot("update_writing");
    a.up.step = UpdateNews::DONE;
    shot("update_done");
    a.up.step = UpdateNews::IDLE;
    a.upUndone = "1.3.0";
    all("update_went_back");
    a.upUndone.clear();
    a.st = keep;
  }
  static std::string cot(const std::string &uid, const char *type, double lat, double lon, const std::string &detail) {
    char b[300];
    snprintf(b, 300, "<event version=\"2.0\" uid=\"%s\" type=\"%s\" start=\"2026-12-25T17:00:00Z\" stale=\"2026-12-25T17:05:00Z\"><point lat=\"%.5f\" lon=\"%.5f\"/><detail>", uid.c_str(), type, lat, lon);
    return b + detail + "</detail></event>";
  }
  // People and messages from ATAK around this place. The page stays switched on afterwards.
  void takPeople(double lat, double lon) {
    auto person = [&](const char *uid, const char *name, const char *team, const char *role, double dy, double dx, int battery) {
      a.tak.hear({cot(uid, "a-f-G-U-C", lat + dy, lon + dx, std::string("<contact endpoint=\"*:-1:stcp\" callsign=\"") + name + "\"/><__group name=\"" + team + "\" role=\"" + role + "\"/><status battery=\"" + std::to_string(battery) + "\"/>"), ""});
    };
    auto says = [&](const char *uid, const char *name, const std::string &to, const char *id, const char *text) {
      a.tak.hear({cot("GeoChat.x", "b-t-f", 0, 0, "<__chat id=\"" + to + "\" chatroom=\"" + to + "\" senderCallsign=\"" + name + "\" messageId=\"" + id + "\"/><link uid=\"" + uid + "\" relation=\"p-p\"/><remarks>" + text + "</remarks>"), ""});
    };
    if (a.tak.me.uid.empty()) {
      a.tak.rnd = [] { return 0x5EEDu; };
      a.tak.send = [](const TakOut &) {};
      a.tak.me.name = "JAY";
      a.tak.begin();
    }
    a.tak.me.server = true;
    a.st.wifiUp = true;
    TakNews n;
    n.server = TakNews::ONLINE;
    a.takNews({}, {}, n);
    person("A1", "VIPER", "Dark Blue", "Team Lead", .0040, .0022, 64);
    person("A2", "DOC", "White", "Medic", -.0035, .0045, 88);
    person("A3", "RAVEN 2-1", "Yellow", "Forward Observer", -.0010, -.0040, 41);
    person("A4", "HQ", "Dark Green", "HQ", .0075, -.0030, 100);
    a.tak.person(4)->until = 0;                         // not heard for a while
    person("A5", "HAWK", "Orange", "Team Member", .0020, .0052, 9);
    a.tak.hear({cot("A5-9-1-1", "b-a-o-tbl", lat + .0020, lon + .0052, "<link uid=\"A5\" relation=\"p-p\"/><emergency type=\"911 Alert\">HAWK</emergency>"), ""});
    says("A1", "VIPER", TAK_ALL, "m1", "Rally at the north gate at 6");
    says("A2", "DOC", a.tak.me.uid, "m2", "Do you still have the first aid kit?");
    a.tak.sendText("Yes, both of them. I can bring them over in ten minutes", 2);
    a.tak.sent(a.tak.msgs.back().id, true);
    a.tak.hear({cot("m2", "b-t-f-d", 0, 0, ""), ""});
    says("A2", "DOC", a.tak.me.uid, "m3", "Please do, we are behind the stone building");
  }
  // Searching, one place on the map, and saved places.
  void saved() {
    const double lat = a.fix.valid ? a.fix.lat : 38.9, lon = a.fix.valid ? a.fix.lon : -77.03;
    auto at = [&](double dy, double dx) { return Point{int32_t((lat + dy) * 1e6), int32_t((lon + dx) * 1e6)}; };
    auto search = [&](const char *text, const char *name) {
      a.screen = App::SEARCH;
      a.query = text;
      a.draw(g);
      while (a.finding()) {
        a.tick();
      }
      shot(name);
    };
    a.places.all.clear();
    search("", "search_first");
    a.screen = App::SEARCH;
    a.open(App::PLACES);
    shot("places_none");
    a.show(at(.0012, .0008), "Highland Avenue, Washington", "Street");
    shot("place");
    a.night = false;
    shot("place_day");
    a.night = true;
    a.savePlace(a.pin_.at, a.pin_.name);
    shot("place_save");
    a.back();
    a.places.put({SavedPlace::HOME, at(.0030, -.0030), "Near Highland Avenue"});
    a.places.put({SavedPlace::WORK, at(-.0020, .0036), "K Street Northwest, Foggy Bottom"});
    a.places.put({SavedPlace::OTHER, at(.0012, .0008), "Sam's workshop"});
    a.places.put({SavedPlace::OTHER, at(-.0036, -.0026), "Boat ramp with the long name that does not fit on one line"});
    a.places.put({SavedPlace::OTHER, at(.4, .3), "Cabin"});
    a.show(*a.places.find(at(.0012, .0008)));
    shot("place_saved");
    a.toast("Saved");
    shot("place_toast");
    a.toastOn_ = false;
    a.show(*a.places.find(SavedPlace::HOME));
    shot("place_home");
    a.pin_.on = false;
    a.follow = true;
    a.view.zoom = 14.4;
    shot("map_places");
    a.night = false;
    shot("map_places_day");
    a.night = true;
    a.view.zoom = 11;
    shot("map_places_far");
    a.namePlace(at(0, 0), "Near Highland Avenue");
    shot("place_name");
    a.back();
    a.changePlace(*a.places.find(at(.0012, .0008)));
    shot("place_change");
    a.back();
    a.changePlace(*a.places.find(SavedPlace::HOME));
    shot("place_delete");
    a.back();
    search("", "search_saved");
    search("wo", "search_saved_typed");
    search("1600 pennsylvania ave nw washington dc", "search_address");
    search("wisconsin ave dc", "search_street");
    search("38.8977, -77.0365", "search_coordinates");
    search("zzzz", "search_nothing");
    a.screen = App::SEARCH;
    a.query.clear();
    a.open(App::PLACES);
    all("places");
    for (int i = 0; i < 20; i++) {
      a.places.put({SavedPlace::OTHER, at(.01 * i, .5), "Camp " + std::to_string(i + 1)});
    }
    all("places_many");
    a.places.all.clear();
    a.pin_ = {};
    a.trail_.clear();
    a.follow = true;
    a.query.clear();
  }
  void atak() {
    Status keep = a.st;
    a.onTak = [] {};
    a.onTakSignIn = [this](const std::string &, const std::string &, const std::string &) {
      TakNews n;
      n.sign = TakNews::WORKING;
      a.takNews({}, {}, n);
    };
    a.onTakAnswer = [](bool) {};
    a.tak.me = {};
    a.tak.me.name = "NOMAD-5EED";
    a.takNews({}, {}, {});
    go(App::S_TAK);
    all("atak_off");
    a.st.wifiUp = true;
    a.takConnect();
    a.entry_.value = "tak.example.org";
    shot("atak_address");
    std::string address = "tak.example.org";
    a.back();
    TakNews n;
    a.takHost_ = address;
    n.sign = TakNews::WORKING;
    a.takNews({}, {}, n);
    shot("atak_signing_in");
    n.sign = TakNews::ASK;
    n.print = "6B1F0A93C2D84E7755AA19B0F3C6E2D14C8E90B7A1D25F3384BC67E0912DFA58";
    a.takNews({}, {}, n);
    all("atak_fingerprint");
    n.sign = TakNews::FAILED;
    n.problem = "No TAK Server answered at tak.example.org, port 8446. NOMAD needs a server with certificate enrollment.";
    a.takNews({}, {}, n);
    shot("atak_failed");
    a.tak.me = {};
    double lat = a.fix.valid ? a.fix.lat : 38.9, lon = a.fix.valid ? a.fix.lon : -77.03;
    takPeople(lat, lon);
    a.tak.me.host = address;
    a.tak.me.user = "jay";
    a.tak.me.cert = a.tak.me.key = a.tak.me.ca = "x";
    a.tak.me.wifi = true;
    all("atak_connected");
    a.screen = App::SETTINGS;
    shot("settings_atak");
    a.screen = App::MSGS;
    shot("atak_messages");
    a.openChat(true, 2);
    shot("atak_chat");
    a.openChat(true, BROADCAST);
    shot("atak_everyone");
    a.screen = App::PEOPLE;
    shot("atak_people");
    a.openChat(false, BROADCAST);
    a.st = keep;
  }
  void run() {
    RadioConfig r(a.mesh);
    radio = a.radio = &r;
    a.onSettings = [] {};
    std::vector<WifiSeen> air(5);
    const char *names[] = {"HomeNet", "CabinNet", "Coffee Shop Guest", "University-Secure", "A network with a very long name 32"};
    int rssi[] = {-48, -66, -71, -73, -84};
    WifiKind kinds[] = {WifiKind::PASSWORD, WifiKind::PASSWORD, WifiKind::OPEN, WifiKind::LOGIN, WifiKind::PASSWORD};
    for (int i = 0; i < 5; i++) {
      air[i].ssid = names[i];
      air[i].rssi = rssi[i];
      air[i].kind = kinds[i];
    }
    WifiState up;
    WifiHal h;
    h.startScan = [](bool) { return true; };
    h.scanned = [&](std::vector<WifiSeen> &v) {
      v = air;
      return 0;
    };
    h.begin = [&](const Net &n) {
      up.joined = up.address = n.psk != "wrong-password";
      up.ssid = n.ssid;
      up.trouble = up.address ? WifiEnd::OK : WifiEnd::WRONG_PASSWORD;
    };
    h.leave = [&] { up = {}; };
    h.state = [&] { return up; };
    h.save = [](const std::string &) {};
    WifiManager w(h);
    a.wifi = &w;
    auto settle = [&] {
      for (int i = 0; i < 4; i++) {
        w.poll(a.ms += 50);
        a.tick();
      }
      a.st.wifiUp = up.address;
      a.st.wifiName = up.ssid;
    };
    a.st.wifiChip = "2.12.11";
    a.st.millivolts = 3920;
    a.st.timeFrom = GPS_TIME;
    a.toastOn_ = false;

    a.screen = App::HOME;
    shot("home");
    int real = a.now;
    a.now = 0;
    shot("home_no_time");
    a.now = real;
    auto type = [&](const char *keys) {
      for (; *keys; keys++) {
        a.calcKey(*keys);
      }
    };
    go(App::CALC);
    shot("calc_empty");
    type("12.5*(3+4)-200/8");
    shot("calc");
    type("=");
    shot("calc_answer");
    type("C5/0=");
    shot("calc_zero");
    type("C123456789012*987654321098-55555.5555/(77777-33333)*-5+1");
    shot("calc_long");
    type("=C200+10%=/3=");
    shot("calc_third");
    a.open(App::CALC_PAST);
    shot("calc_history");
    a.calcKey('C');
    // The Scanner, with things to hear.
    int blue = 1;
    a.scan.hal.bluetooth = [](bool) {};
    a.scan.hal.bluetoothState = [&] { return blue; };
    a.scan.hal.lookUp = [] {};
    auto advert = [&](int id, int rssi, std::vector<uint8_t> d) {
      uint8_t at[6] = {uint8_t(id), 0x22, 0x33, 0x44, 0x55, 0xC6};
      a.scan.heardBluetooth(at, id % 2, rssi, d.data(), d.size(), a.ms);
    };
    go(App::SCAN);
    a.tick();
    shot("scanner_empty");
    ODID_UAS_Data u;
    odid_initUasData(&u);
    u.BasicID[0].UAType = ODID_UATYPE_HELICOPTER_OR_MULTIROTOR;
    u.BasicID[0].IDType = ODID_IDTYPE_SERIAL_NUMBER;
    strcpy(u.BasicID[0].UASID, "1581F4XYZ0123456789A");
    u.Location.Status = ODID_STATUS_AIRBORNE;
    u.Location.Latitude = a.fix.lat + .004;
    u.Location.Longitude = a.fix.lon;
    u.Location.Height = 61;
    u.Location.HeightType = ODID_HEIGHT_REF_OVER_GROUND;
    u.Location.SpeedHorizontal = 8;
    u.Location.Direction = 90;
    ODID_BasicID_encoded id;
    ODID_Location_encoded where;
    encodeBasicIDMessage(&id, &u.BasicID[0]);
    encodeLocationMessage(&where, &u.Location);
    auto rid = [](const void *m) {
      std::vector<uint8_t> v = {30, 0x16, 0xFA, 0xFF, 0x0D, 1};
      v[0] = 30;
      v.insert(v.end(), (const uint8_t *)m, (const uint8_t *)m + 25);
      return v;
    };
    for (int s = 0; s < 62; s++) {
      a.ms += 1000;
      int wave = int(8 * sin(s / 6.f));
      advert(1, -52 + wave, {2, 1, 6, 11, 9, 'K', 'i', 't', 'c', 'h', 'e', 'n', ' ', 'T', 'V', 5, 0xFF, 0x75, 0x00, 1, 2});
      advert(2, -61 - wave, {0x1E, 0xFF, 0x4C, 0x00, 0x12, 0x19, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 0, 0});
      advert(3, -70, {6, 0xFF, 0x4C, 0x00, 0x10, 2, 1});
      advert(4, -83, {3, 3, 0x0D, 0x18, 9, 9, 'H', 'R', ' ', 'S', 't', 'r', 'a', 'p'});
      advert(5, -91, {2, 1, 6});
      advert(6, -74 + wave / 2, rid(s % 2 ? (void *)&id : (void *)&where));
      if (s == 20) {
        a.scan.heardDevice("Office printer", "Printer", "192.168.1.30", a.ms);
      }
      a.tick();
      w.poll(a.ms);
      a.tick();
      w.poll(a.ms + 1);
    }
    all("scanner");
    a.filter_ = 4;
    shot("scanner_drones");
    a.filter_ = 0;
    for (const char *k : {"bC6:55:44:33:22:02", "bC6:55:44:33:22:06", "wHomeNet"}) {
      a.open(App::SCAN_ITEM);
      a.scan.focus = k;
      all(std::string("scanner_item_") + (k[0] == 'w' ? "wifi" : k[17] == '2' ? "tracker" : "drone"));
      a.back();
    }
    a.open(App::SCAN_ITEM);
    for (auto &f : a.scan.all) {
      if (f->kind == F_MESH && f->hops == 0) {
        a.scan.focus = f->key;
      }
    }
    shot("scanner_item_mesh");
    a.open(App::SCAN_HELP);
    all("scanner_help");
    blue = 2;
    a.st.wifiChip = "2.3.0";
    a.st.wifiChipNew = "2.12.11";
    go(App::SCAN);
    a.tick();
    shot("scanner_no_bluetooth");
    a.open(App::S_CHIP);
    shot("chip_no_wifi");
    a.st.wifiUp = true;
    shot("chip_update");
    a.st.chipUpdate = 37;
    shot("chip_updating");
    a.st.chipUpdate = -1;
    a.st.wifiUp = false;
    a.st.wifiChip = "2.12.11";
    blue = 1;
    a.screen = App::HOME;
    a.tick();
    Status keep = a.st;
    a.screen = App::HOME;
    a.st.batteryLeft = "About 4 h left";
    shot("home_battery");
    a.st.battery = 9;
    a.st.batteryLeft = "About 40 min left";
    shot("home_battery_low");
    a.st.battery = 64;
    a.st.charging = true;
    a.st.batteryLeft = "Charging";
    shot("home_charging");
    a.st.battery = -1;
    a.st.charging = false;
    a.st.batteryLeft = "No battery";
    shot("home_no_battery");
    go(App::S_BATTERY);
    shot("battery_none");
    a.st.batteryHigh = true;
    a.st.millivolts = 4630;
    all("battery_high");
    a.screen = App::HOME;
    a.toast("Battery voltage too high. Unplug USB");
    shot("home_battery_high");
    a.ms += 60000;
    a.tick();
    a.st = keep;
    go(App::SETTINGS);
    all("settings");
    a.openWifi();
    shot("wifi_looking");
    settle();
    all("wifi");
    a.joinNet({"HomeNet", "home-pass-1"});
    settle();
    all("wifi_connected");
    a.net_ = "HomeNet";
    a.open(App::S_NETWORK);
    shot("wifi_network");
    a.joinNet({"CabinNet", "wrong-password"});
    settle();
    shot("wifi_wrong_password");
    a.askPassword("CabinNet");
    a.entry_.value = "My cabin, pass-22 with a very long passphrase in it";
    shot("wifi_password_hidden");
    a.entry_.shown = true;
    a.entry_.error = "A Wi-Fi password has at least 8 characters.";
    shot("wifi_password");
    air.clear();
    w.forgetAll();
    go(App::SETTINGS);
    a.openWifi();
    settle();
    shot("wifi_none");
    go(App::S_ATLAS);
    shot("atlas_settings");
    a.forgetAtlas();
    shot("confirm");
    go(App::S_DISPLAY);
    shot("display");
    a.open(App::S_LOOK);
    for (int i = 0; i < LOOK_COUNT; i++) {
      a.set.look = i;
      a.set.accent = (i * 2 + i / 2) % ACCENT_COUNT;
      shot(("colors_" + std::to_string(i + 1)).c_str());
    }
    a.set.look = a.set.accent = 0;
    go(App::S_TIME);
    shot("time");
    go(App::S_BATTERY);
    shot("battery");
    updates();
    saved();
    atak();
    go(App::S_ABOUT);
    all("about");
    a.open(App::S_LICENSES);
    all("licenses");
    go(App::S_RESET);
    shot("reset");

    go(App::S_RADIO);
    shot("radio_off");
    readOut(27);
    all("radio_power_high");
    a.screen = App::HOME;
    shot("home_radio_power");
    readOut(22);
    go(App::S_RADIO);
    all("radio");
    int lora = radioSection("lora", RS_CONFIG);
    a.pickField(lora, *radioField(lora, "region"), "Region", "Pick the country you are in. The law sets the radio frequencies. Every radio on your mesh must match.");
    all("radio_region");
    go(App::S_RADIO);
    a.chan_ = 1;
    a.open(App::S_CHANNEL);
    all("channel");
    a.showKey_ = true;
    r.set(SLOT_CHANNEL + 1, CH_FIELDS[CH_NAME], RadioValue::text("Hunters"));
    shot("channel_key");
    a.open(App::S_QR);
    shot("channel_qr");
    r.cancel();
    go(App::S_ADVANCED);
    all("advanced");
    for (int i = 0; i < RADIO_SECTION_COUNT; i++) {
      a.section_ = i;
      go(App::S_SECTION);
      all(std::string("advanced_") + RADIO_SECTIONS[i].name);
    }
    a.rawNames_ = true;
    all("advanced_names");
    a.rawNames_ = false;
    go(App::S_FLAGS);
    all("position_extras");
    go(App::S_WORDS);
    all("words");
    {                                                   // the games
      go(App::GAMES);
      all("games");
      a.open(App::GAME_SETUP);
      all("games_setup");
      a.chess_.begin(A_FRIEND, 0);
      auto put = [&](int from, int to) {
        go(App::CHESS);
        a.touchBoard(a.chess_, from);
        a.touchBoard(a.chess_, to);
      };
      for (auto &m : {std::pair<int, int>{12, 28}, {52, 36}, {6, 21}, {57, 42}, {5, 26}, {61, 34}, {10, 18}, {62, 45}, {11, 27}, {36, 27}}) {
        put(m.first, m.second);
      }
      a.chess_.against = EASY;
      a.touchBoard(a.chess_, 21);
      all("chess");
      a.chess_.now.load("rnb1kbnr/pppp1ppp/8/4p3/6P1/5P2/PPPPP2P/RNBQKBNR b KQkq - 0 2");
      a.chess_.now.b[59] = 0;
      a.chess_.now.b[39] = -Chess::QUEEN;
      a.chess_.now.side = 0;
      a.chess_.against = HARD;
      a.chess_.end = Match<Chess>::WON;
      a.chess_.path.clear();
      a.chess_.last = {59, 39, 0};
      all("chess_over");
      a.checkers_.begin(MEDIUM, 0);
      a.checkers_.moved = false;
      for (int i = 0; i < 64; i++) {
        a.checkers_.now.b[i] = 0;
      }
      for (int i : {0, 2, 4, 9, 11, 18, 20}) {
        a.checkers_.now.b[i] = 1;
      }
      for (int i : {27, 45, 43, 54, 61, 63, 47}) {
        a.checkers_.now.b[i] = -1;
      }
      a.checkers_.now.b[38] = 2;
      a.checkers_.now.b[34] = -2;
      go(App::CHECKERS);
      all("checkers");
      a.snake_.begin(3);
      a.snake_.body.clear();
      for (int i = 0; i < 16; i++) {
        a.snake_.body.push_back({int8_t(i < 6 ? 12 - i : i < 11 ? 7 : i - 3), int8_t(i < 6 ? 8 : i < 11 ? 3 + i : 13)});
      }
      a.snake_.score = 13;
      a.snake_.started = true;
      a.set.snakeBest = 21;
      go(App::SNAKE);
      all("snake");
      a.snake_.alive = false;
      a.overAt_ = 1;
      all("snake_over");
      a.flappy_.begin(9);
      a.flappy_.started = true;
      for (uint32_t t = 1000; t < 6200 && a.flappy_.alive; t += 16) {
        a.flappy_.tick(t);
        int gap = 300;
        for (auto &w : a.flappy_.walls) {
          if (w.x > 40) {
            gap = w.gap;
            break;
          }
        }
        if (a.flappy_.y > gap + 20 && a.flappy_.speed > -50) {
          a.flappy_.flap();
        }
      }
      a.set.flappyBest = 17;
      go(App::FLAPPY);
      all("flappy");
      a.chess_ = {};
      a.checkers_ = {};
      a.snake_ = {};
      a.flappy_ = {};
      a.set.snakeBest = a.set.flappyBest = 0;
    }
    {                                                   // the passcode
      a.lock.rnd = [] { return 7u; };
      a.lock.onSave = [] { return true; };
      a.lock.hash = [](const std::string &c, const uint8_t *, uint8_t *o) {                                         // the real one is slow. test_lock uses it
        memset(o, 0, 32);
        memcpy(o, c.data(), std::min<size_t>(32, c.size()));
      };
      go(App::S_LOCK);
      all("passcode_off");
      a.newCode();
      a.code_ = "25";
      all("passcode_new");
      a.lock.set("2580");
      go(App::S_LOCK);
      all("passcode");
      a.lockNow();
      all("lock");
      a.code_ = "258";
      a.lock.save.wrong = 2;
      all("lock_wrong");
      a.lock.save.wrong = 4;
      a.code_ = "";
      a.lock.open("1", a.ms);
      a.ms += 4000;
      all("lock_wait");
      a.forgot_ = 1;
      all("lock_forgot");
      a.forgot_ = 2;
      all("lock_erase");
      a.forgot_ = 0;
      a.lock.save = {};
      a.lock.locked = false;
      go(App::S_WORDS);
    }
    {                                                   // sharing with friends, in every state
      const std::vector<MeshNode> were = a.mesh.nodes;
      std::vector<uint32_t> who;
      for (uint32_t i = 0; a.mesh.nodes.size() < 4; i++) {
        MeshNode x;
        x.num = 900 + i;
        x.longName = "Hiker";
        x.heard = a.now;
        a.mesh.nodes.push_back(x);
      }
      for (auto &x : a.mesh.nodes) {
        if (x.num != a.mesh.me) {
          who.push_back(x.num);
        }
      }
      for (size_t i = 0; i + 1 < who.size(); i++) {     // the last one has no key
        a.mesh.node(who[i])->key = std::string(32, char('a' + i));
      }
      go(App::S_SHARE);
      all("share_nobody");
      a.friends.start(who[0], FOR_EVER);
      a.friends.start(who[1], a.now + 2700);
      a.friends.list[0].arrived = a.friends.list[0].seen = a.now - 240;
      a.friends.list[1].error = 5;
      MeshNode &sam = *a.mesh.node(who[0]);
      sam.sharedUntil = FOR_EVER;
      sam.sharedAt = a.now - 300;
      go(App::S_SHARE);
      all("share");
      go(App::S_FRIEND);
      all("share_friend");
      a.pickUntil(who[1]);
      all("share_until");
      go(App::PEOPLE);
      shot("people_sharing");
      go(App::MAP);
      const double zoom = a.view.zoom;
      a.view.zoom = 14.4;
      shot("map_friend");
      a.view.zoom = zoom;
      a.friends.list.clear();
      a.mesh.nodes = were;
    }
    const int device = radioSection("device", RS_CONFIG), pos = radioSection("position", RS_CONFIG);
    go(App::S_RADIO);
    a.editField(device, *radioField(device, "role"));
    all("pick_job");
    go(App::S_RADIO);
    a.editField(pos, *radioField(pos, "broadcast_smart_minimum_interval_secs"));
    all("pick_time");
    go(App::GPS);
    a.set.gpsMove = 4;
    all("gps_settings");
    a.set.gpsMove = 0;
    go(App::S_RADIO);
    a.section_ = lora;
    a.editField(lora, *radioField(lora, "ignore_incoming"));
    shot("advanced_typing");

    // Saving, step by step.
    go(App::S_RADIO);
    r.set(SLOT_OWNER, OWNER_FIELDS[OWNER_SHORT], RadioValue::text("TEST"));
    a.startSave();
    auto step = [&](RadioConfig::Step s, const char *name) {
      r.step = s;
      shot(name);
    };
    step(RadioConfig::RESTARTING, "save_restarting");
    r.overdue = true;
    step(RadioConfig::RESTARTING, "save_not_back");
    r.overdue = false;
    step(RadioConfig::SAVED, "save_done");
    r.diffs = {{SLOT_OWNER, &OWNER_FIELDS[OWNER_SHORT], RadioValue::text("TEST"), RadioValue::text("NMD")}, {lora, radioField(lora, "modem_preset"), RadioValue::num(6), RadioValue::num(0)}};
    step(RadioConfig::DIFFERENT, "save_different");
    r.why = "The radio went off. Nothing was changed.";
    step(RadioConfig::FAILED, "save_failed");
    r.step = RadioConfig::IDLE;
    r.cancel();

    // ATLAS's page. The page itself needs ATLAS: see test_view.py.
    a.screen = App::VIEW;
    a.set.atlasTold = false;
    shot("view_told");
    a.set.atlasTold = true;
    shot("view_opening");
    a.question_ = "Delete this channel? Everyone who uses it can no longer read your messages there.";
    shot("view_question");
    a.question_.clear();
    a.viewNews_.field = 1;
    shot("view_keyboard");
    a.viewNews_.field = 0;
    a.screen = App::HOME;
    if (atEnd) {
      atEnd();
    }
    a.radio = nullptr;
    a.wifi = nullptr;
    a.mesh.onSettings = nullptr;
    a.mesh.onAdmin = nullptr;
    a.mesh.onRefused = nullptr;
  }
};
}  // namespace nomad
