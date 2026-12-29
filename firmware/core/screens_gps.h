// GPS and compass: how good the position is, what the receiver uses, and setting up the compass. Part of App (app.h).
#pragma once
namespace nomad {
inline void App::drawGps(Gfx &g) {
  page(g, "GPS and compass");
  char b[80], q[16];
  if (compass.step) {
    static const char *DO[] = {"", "Hold the phone upright, screen facing you. Keep still.", "Now lay it flat on its back. Keep still.", "Turn it slowly every way, like rolling a ball. Stay off metal."};
    const auto lines = wrap(DO[compass.step], F20, g.W - 72);
    const int h = 90 + int(lines.size()) * F20.line;
    g.round(12, y_, g.W - 24, h, 22, NAV);
    snprintf(b, 80, "Step %d of 3", compass.step);
    g.text(30, y_ + 16, b, F13, SOFTTXT);
    for (size_t i = 0; i < lines.size(); i++) {
      g.text(30, y_ + 42 + int(i) * F20.line, lines[i].c_str(), F20, TXT);
    }
    const int w = (g.W - 60) * (compass.step == Compass::TURN ? 10 + compass.progress() * 9 / 10 : 5) / 100;
    g.round(30, y_ + h - 30, g.W - 60, 12, 6, BG);
    g.round(30, y_ + h - 30, std::max(12, w), 12, 6, ACCENT);
    y_ += h + 12;
    bigButton(g, "Cancel", LINE, TXT, [this] { compass.cancel(); });
    endPage(g);
    return;
  }
  if (!fix.valid) {
    row(g, "Position", "Searching. Go outside.", nullptr, {ORANGE, "", false, DIM});
  } else if (fix.accM > 0) {
    feet(fix.accM, q, 16);
    snprintf(b, 80, "within %s", q);
    row(g, "Position", b, nullptr, {GREEN, "True 95% of the time.", false, DIM});
  } else {
    row(g, "Position", "Found", nullptr, {GREEN, "", false, DIM});
  }
  row(g, "Satellites in use", std::to_string(fix.sats));
  const float d = compass.heading(fix.lat, fix.lon);
  static const char *N[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  if (d >= 0) {
    snprintf(b, 80, "%d %s", int(d + .5f) % 360, N[int((d + 22.5f) / 45) & 7]);
  } else {
    snprintf(b, 80, "%s", compass.why ? compass.why : "");
  }
  row(g, "Compass", b, nullptr, {d >= 0 ? GREEN : ORANGE, "", false, DIM});
  if (compass.failed) {
    note(g, "That didn't work. Try again away from metal.", ORANGE);
  }
  row(g, compass.ready() ? "Set up the compass again" : "Set up the compass", "", [this] {
    scroll_ = 0;
    compass.begin();
  }, "Takes a minute. Do it again when the arrow on the map points the wrong way.");

  heading(g, "How you move");
  int at = 0;
  for (int i = 0; i < int(sizeof(GPS_MOVES) / sizeof(GPS_MOVES[0])); i++) {
    at = GPS_MOVES[i].value == set.gpsMove ? i : at;
  }
  row(g, GPS_MOVES[at].name, "", [this] {
    Pick p{"How you move", "The GPS uses this to tell a real movement from noise.", {}, set.gpsMove, [this](int v) {
      set.gpsMove = v;
      gpsChanged();
    }};
    for (auto &m : GPS_MOVES) {
      p.items.push_back({m.name, m.value});
      p.about.push_back(m.about);
    }
    choose(p);
  }, GPS_MOVES[at].about);

  heading(g, "Satellites to use");
  toggle(g, "Second GPS signal (L5)", useL5, [this] {
    useL5 = !useL5;
    if (onL5) {
      onL5(useL5);
    }
  }, "Better between buildings and trees.");
  row(g, "United States (GPS)", "Always on", nullptr, {TXT, "NOMAD needs at least this one.", true, DIM});
  for (int i = 0; i < int(sizeof(GPS_SYSTEMS) / sizeof(GPS_SYSTEMS[0])); i++) {
    toggle(g, GPS_SYSTEMS[i].name, set.gpsSystems >> i & 1, [this, i] {
      set.gpsSystems ^= 1 << i;
      gpsChanged();
    }, GPS_SYSTEMS[i].about);
  }
  note(g, "More satellites make the position better. After a change the position is gone for a few seconds.");
  if (set.gpsSystems != GPS_USUAL || set.gpsMove || !useL5) {
    bigButton(g, "Back to the usual settings", LINE, TXT, [this] {
      set.gpsSystems = GPS_USUAL;
      set.gpsMove = 0;
      if (!useL5 && onL5) {
        onL5(true);
      }
      useL5 = true;
      gpsChanged();
    });
  }
  endPage(g);
}
}  // namespace nomad
