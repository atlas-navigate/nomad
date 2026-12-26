// The home screen. Part of App (app.h).
#pragma once
namespace nomad {
inline void App::bigIcon(Gfx &g, int k, float x, float y, Color c) {
  if (k == 12) {                                        // calculator
    g.round(x - 14, y - 18, 28, 36, 5, c);
    g.round(x - 10, y - 14, 20, 8, 2, CARD);
    for (int i = 0; i < 9; i++) {
      g.circle(x - 7.5f + i % 3 * 7.5f, y - 1 + i / 3 * 6.5f, 2.2f, CARD);
    }
  } else if (k == 13) {                                 // scanner: waves from one point
    g.circle(x, y + 10, 4, c);
    for (int r = 1; r <= 3; r++) {
      V2 a{};
      for (int i = 0; i <= 10; i++) {
        float t = -2.45f + i * .176f;
        V2 b{x + cosf(t) * r * 9, y + 10 + sinf(t) * r * 9};
        if (i) {
          g.line(a, b, 3, c);
        }
        a = b;
      }
    }
  } else {                                              // settings: three sliders
    for (int i = -1; i <= 1; i++) {
      g.line({x - 15, y + i * 11}, {x + 15, y + i * 11}, 3, c);
      g.circle(x + (i == 0 ? 7 : -6), y + i * 11, 5.5f, c);
      g.circle(x + (i == 0 ? 7 : -6), y + i * 11, 2.5f, CARD);
    }
  }
}
inline void App::drawHome(Gfx &g) {
  g.rect(0, 0, g.W, g.H, BG);
  char t[24], half[4] = "";
  if (now) {
    clock(now, t, 24);
    if (char *sp = strchr(t, ' ')) {                    // AM or PM is drawn small
      snprintf(half, 4, "%s", sp + 1);
      *sp = 0;
    }
  } else {
    snprintf(t, 24, "--:--");
  }
  int w = Gfx::widthBig(F44, t, 2), all = w + (*half ? 12 + Gfx::width(F28, half) : 0);
  int x = (g.W - all) / 2;
  g.textBig(x, 34, t, F44, 2, TXT);
  g.text(x + w + 12, 96, half, F28, DIM);
  if (now) {
    static const char *DAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char *MONTHS[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    struct tm m = localTime(now);
    char d[48];
    snprintf(d, 48, "%s, %s %d", DAYS[m.tm_wday % 7], MONTHS[m.tm_mon % 12], m.tm_mday);
    g.textC(g.W / 2, 152, d, F20, DIM);
  } else {
    g.textC(g.W / 2, 154, "The time comes from GPS, ATLAS or Wi-Fi", F16, DIM);
  }
  int y = 196;
  if (nav.active && nav.nextStep < nav.steps.size()) {
    char far[20], what[160];
    const nomad::Step &s = nav.steps[nav.nextStep];
    distText(nav.toNextM(), far, 20);
    stepText(s, what, 160);
    g.round(12, y, g.W - 24, 76, 18, 0x0C3A57);
    arrow(g, s.turn, 28, y + 12, 52, TXT, 0);
    g.text(98, y + 8, far, F28, TXT);
    g.textFit(98, y + 46, g.W - 130, s.road[0] ? s.road : what, F16, 0xBFE6FB);
    hit({12, y, g.W - 24, 76}, [this] { action(); });
    y += 84;
  }
  auto card = [&](const std::string &a, const std::string &b, Color c, std::function<void()> f) {
    g.round(12, y, g.W - 24, 64, 18, CARD);
    g.text(30, y + 20, a.c_str(), F16, DIM);
    g.text(g.W - 32 - Gfx::width(F20, b.c_str()), y + 17, b.c_str(), F20, c);
    hit({12, y, g.W - 24, 64}, std::move(f));
    y += 72;
  };
  std::string charge = batteryText();
  if (st.battery >= 0 && !st.batteryLeft.empty()) {
    charge += "   " + st.batteryLeft;
  }
  card("Battery", charge, st.batteryHigh || (st.battery >= 0 && st.battery <= 15 && !st.charging) ? RED : TXT, [this] { open(S_BATTERY); });
  int un = mesh.unread();
  card("Messages", un ? std::to_string(un) + " unread" : "None unread", un ? ORANGE : TXT, [this] {
    screen = MSGS;
    scroll_ = 0;
  });
  if (radio && radio->powerBad()) {
    card("Mesh radio", "Power needs fixing", ORANGE, [this] { open(S_RADIO); });
  }
  if (!nav.active && ((!up.version.empty() && up.version != upUndone) || up.running())) {
    card("Software", up.running() ? "Updating" : "Update available", ORANGE, [this] { open(S_UPDATE); });
  }
  struct Tile { const char *name; int icon; };
  static const Tile TILES[] = {{"Calculator", 12}, {"Scanner", 13}, {"GPS and compass", 6}, {"Settings", 14}};
  int top = std::max(y + 4, bar_ - 2 * 128 - 8), h = (bar_ - 8 - top - 8) / 2;
  for (int i = 0; i < 4; i++) {
    int tx = 12 + (i % 2) * 232, ty = top + (i / 2) * (h + 8);
    g.round(tx, ty, 224, h, 20, CARD);
    icon(g, TILES[i].icon, tx + 112, ty + h / 2 - 16, ORANGE);
    g.textC(tx + 112, ty + h / 2 + 16, TILES[i].name, F16, TXT);
    hit({tx, ty, 224, h}, [this, i] {
      if (i == 2) {
        open(GPS);
      } else if (i == 3) {
        open(SETTINGS);
      } else if (i == 0) {
        open(CALC);
      } else {
        open(SCAN);
      }
    });
  }
}
}  // namespace nomad
