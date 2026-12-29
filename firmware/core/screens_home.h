// The home screen, and the drawn icons. Part of App (app.h).
#pragma once
namespace nomad {
inline void App::bigIcon(Gfx &g, int k, float x, float y, Color c) {
  constexpr float W = 2.6f;
  auto arc = [&](float cx, float cy, float r, float from, float to, float w) {           // angles in radians, clockwise from the right
    V2 a{};
    for (int i = 0; i <= 10; i++) {
      const float t = from + (to - from) * i / 10;
      const V2 b{cx + cosf(t) * r, cy + sinf(t) * r};
      if (i) {
        g.line(a, b, w, c);
      }
      a = b;
    }
  };
  switch (k) {
    case 12:                                            // calculator
      g.round(x - 14, y - 18, 28, 36, 5, c);
      g.round(x - 10, y - 14, 20, 8, 2, CARD);
      for (int i = 0; i < 9; i++) {
        g.circle(x - 7.5f + i % 3 * 7.5f, y - 1 + i / 3 * 6.5f, 2.2f, CARD);
      }
      break;
    case 13:                                            // scanner: waves from one point
      g.circle(x, y + 10, 4, c);
      for (int r = 1; r <= 3; r++) {
        arc(x, y + 10, r * 9, -2.45f, -.69f, 3);
      }
      break;
    case 14:                                            // settings: three sliders
      for (int i = -1; i <= 1; i++) {
        g.line({x - 15, y + i * 11}, {x + 15, y + i * 11}, 3, c);
        g.circle(x + (i == 0 ? 7 : -6), y + i * 11, 5.5f, c);
        g.circle(x + (i == 0 ? 7 : -6), y + i * 11, 2.5f, CARD);
      }
      break;
    case 15:                                            // Wi-Fi
      g.circle(x, y + 7, 2.6f, c);
      arc(x, y + 7, 8, -2.3f, -.84f, W);
      arc(x, y + 7, 14, -2.3f, -.84f, W);
      break;
    case 16:                                            // display: a sun
      g.circle(x, y, 4.8f, c);
      for (int i = 0; i < 8; i++) {
        const float a = i * float(M_PI) / 4;
        g.line({x + cosf(a) * 8, y + sinf(a) * 8}, {x + cosf(a) * 11, y + sinf(a) * 11}, W, c);
      }
      break;
    case 17:                                            // clock
      g.ring(x, y, 10, W, c);
      g.line({x, y - 6}, {x, y}, W, c);
      g.line({x, y}, {x + 5, y + 2}, W, c);
      break;
    case 18:                                            // battery
      g.round(x - 11, y - 6, 20, 13, 4, c);
      g.round(x - 4, y - 4, 11, 9, 2, SOFT);
      g.round(x + 10, y - 2, 3, 5, 1, c);
      break;
    case 19:                                            // chip
      g.round(x - 7, y - 7, 14, 14, 3, c);
      g.round(x - 3, y - 3, 6, 6, 1, SOFT);
      for (int i = -1; i <= 1; i++) {
        g.line({x + i * 5, y - 11}, {x + i * 5, y - 8}, 2, c);
        g.line({x + i * 5, y + 8}, {x + i * 5, y + 11}, 2, c);
        g.line({x - 11, y + i * 5}, {x - 8, y + i * 5}, 2, c);
        g.line({x + 8, y + i * 5}, {x + 11, y + i * 5}, 2, c);
      }
      break;
    case 20:                                            // new version: an arrow into a tray
      g.line({x, y - 10}, {x, y + 3}, W, c);
      g.line({x - 5, y - 2}, {x, y + 3}, W, c);
      g.line({x + 5, y - 2}, {x, y + 3}, W, c);
      g.line({x - 9, y + 9}, {x + 9, y + 9}, W, c);
      break;
    case 21:                                            // about
      g.ring(x, y, 10, W, c);
      g.circle(x, y - 4.5f, 1.7f, c);
      g.line({x, y}, {x, y + 5}, W, c);
      break;
    case 22:                                            // reset: a bin
      g.round(x - 7, y - 5, 14, 15, 3, c);
      g.line({x - 10, y - 8}, {x + 10, y - 8}, W, c);
      g.line({x - 3, y - 11}, {x + 3, y - 11}, W, c);
      break;
    case 23:                                            // passcode: a lock
      g.ring(x, y - 3, 6, W, c);
      g.round(x - 9, y - 2, 18, 13, 4, c);
      g.circle(x, y + 4, 2, SOFT);
      break;
    case 24:                                            // where I am: a pin
      g.circle(x, y - 4, 10.5f, c);
      g.polygon({{x - 9.5f, y + .5f}, {x + 9.5f, y + .5f}, {x, y + 15}}, {3}, c);
      g.circle(x, y - 4, 4, SOFT);
      break;
    case 25:                                            // games: a controller
      g.round(x - 17, y - 9, 34, 20, 10, c);
      g.line({x - 12, y + 1}, {x - 4, y + 1}, 2.4f, CARD);
      g.line({x - 8, y - 3}, {x - 8, y + 5}, 2.4f, CARD);
      g.circle(x + 6, y + 3, 2.2f, CARD);
      g.circle(x + 11, y - 2, 2.2f, CARD);
      break;
    case 26:                                            // words
      g.textC(int(x), int(y) - F16.line / 2, "Aa", F16, c);
      break;
    case 27:                                            // colors
      g.circle(x - 5, y + 4, 6.5f, c);
      g.circle(x + 5, y + 4, 6.5f, c, 20);
      g.circle(x, y - 5, 6.5f, c, 26);
      break;
    default:                                            // 28, satellites
      g.line({x - 3, y + 2}, {x + 2, y - 3}, 9, c);
      g.polygon({{x - 14, y - 4}, {x - 8, y - 10}, {x - 4, y - 6}, {x - 10, y}}, {4}, c);
      g.polygon({{x + 4, y + 8}, {x + 10, y + 2}, {x + 14, y + 6}, {x + 8, y + 12}}, {4}, c);
      arc(x - 5, y + 4, 9, 1.3f, 3.4f, 2.4f);
  }
}
inline void App::bigClock(Gfx &g) {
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
  int w = Gfx::width(F96, t), all = w + (*half ? 10 + Gfx::width(F20, half) : 0);
  int x = (g.W - all) / 2;
  g.text(x, 30, t, F96, TXT);
  g.text(x + w + 10, 104, half, F20, TXT);
  if (now) {
    static const char *DAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char *MONTHS[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    struct tm m = localTime(now);
    char d[48];
    snprintf(d, 48, "%s, %s %d", DAYS[m.tm_wday % 7], MONTHS[m.tm_mon % 12], m.tm_mday);
    g.textC(g.W / 2, 148, d, F20, TXT);
  } else {
    g.textC(g.W / 2, 150, "The time comes from GPS, ATLAS or Wi-Fi", F16, TXT);
  }
}
inline void App::drawHome(Gfx &g) {
  g.picture(back_.wall.data());
  bigClock(g);
  int y = 196;
  if (nav.active && nav.nextStep < nav.steps.size()) {
    char far[20], what[160];
    const nomad::Step &s = nav.steps[nav.nextStep];
    distText(nav.toNextM(), far, 20);
    stepText(s, what, 160);
    g.round(12, y, g.W - 24, 76, 20, NAV);
    arrow(g, s.turn, 28, y + 12, 52, TXT, 0);
    g.text(98, y + 8, far, F28, TXT);
    g.textFit(98, y + 46, g.W - 130, s.road[0] ? s.road : what, F16, SOFTTXT);
    hit({12, y, g.W - 24, 76}, [this] { action(); });
    y += 84;
  }
  auto half2 = [&](int x, const char *what, const std::string &value, const std::string &more, Color c, std::function<void()> f) {
    card(g, x, y, 224, 100, 22);
    g.text(x + 18, y + 14, what, F13, DIM);
    g.textFit(x + 18, y + 34, 190, value.c_str(), Gfx::width(F28, value.c_str()) <= 190 ? F28 : F20, c);
    g.textFit(x + 18, y + 74, 190, more.c_str(), F13, DIM);
    hit({x, y, 224, 100}, std::move(f));
  };
  const bool low = st.batteryHigh || (st.battery >= 0 && st.battery <= 15 && !st.charging);
  half2(12, "Battery", batteryText(), st.battery >= 0 ? st.batteryLeft : "", low ? RED : TXT, [this] { open(S_BATTERY); });
  const int un = mesh.unread() + tak.unread();
  half2(244, "Messages", un ? std::to_string(un) + " new" : "None new", st.radioOk ? "" : "Mesh radio is off", un ? ACCENT : TXT, [this] {
    screen = MSGS;
    scroll_ = 0;
  });
  y += 108;
  auto wide = [&](const char *a, const char *b, std::function<void()> f) {
    card(g, 12, y, g.W - 24, 58, 20);
    g.text(30, y + 18, a, F16, TXT);
    g.text(g.W - 32 - Gfx::width(F16, b), y + 18, b, F16, ORANGE);
    hit({12, y, g.W - 24, 58}, std::move(f));
    y += 66;
  };
  if (radio && radio->powerBad()) {
    wide("Mesh radio", "Power needs fixing", [this] { open(S_RADIO); });
  }
  if (!nav.active && ((!up.version.empty() && up.version != upUndone) || up.running())) {
    wide("Software", up.running() ? "Updating" : "Update available", [this] { open(S_UPDATE); });
  }
  struct Tile { const char *name; int icon; Screen to; };
  static const Tile TILES[] = {{"Calculator", 12, CALC}, {"Scanner", 13, SCAN}, {"GPS", 28, GPS}, {"Games", 25, GAMES}, {"Share location", 24, S_SHARE}, {"Settings", 14, SETTINGS}};
  constexpr int COUNT = sizeof(TILES) / sizeof(TILES[0]), ACROSS = 3, WIDE = (456 - 8 * (ACROSS - 1)) / ACROSS;
  const int rows = (COUNT + ACROSS - 1) / ACROSS;
  const int h = std::min(124, (bar_ - 6 - y - 8 * (rows - 1)) / rows), top = bar_ - 8 - rows * h - 8 * (rows - 1);
  for (int i = 0; i < COUNT; i++) {
    const int tx = 12 + i % ACROSS * (WIDE + 8), ty = top + i / ACROSS * (h + 8);
    card(g, tx, ty, WIDE, h, 22);
    icon(g, TILES[i].icon, tx + WIDE / 2, ty + h / 2 - 14, ACCENT);
    g.textC(tx + WIDE / 2, ty + h / 2 + 16, TILES[i].name, F16, TXT);
    hit({tx, ty, WIDE, h}, [this, i] { open(TILES[i].to); });
  }
}
}  // namespace nomad
