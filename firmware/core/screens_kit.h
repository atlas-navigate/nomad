// The parts every settings page is made of: rows in a list that scrolls, typing, choosing one of several, and asking twice.
// Part of App (app.h).
#pragma once
namespace nomad {
inline void App::back() {
  dirty = true;
  if (trail_.empty()) {
    screen = screen == CHAT ? MSGS : screen == GPS ? MAP : HOME;
    scroll_ = 0;
    return;
  }
  screen = trail_.back().s;
  scroll_ = trail_.back().scroll;
  trail_.pop_back();
}
inline void App::ask(Entry e) {
  entry_ = std::move(e);
  shift_ = entry_.value.empty() && !entry_.secret;
  keys_ = entry_.numbers ? 1 : 0;
  open(ENTRY);
}
inline void App::choose(Pick p) {
  pick_ = std::move(p);
  open(CHOOSE);
}
inline void App::confirm(Sure s) {
  sure_ = std::move(s);
  open(CONFIRM);
}

// ---------------------------------------------------------------- lists
inline void App::page(Gfx &g, const char *title) {
  header(g, title, true);
  pageEnd_ = bar_;
  y_ = 100 - scroll_;
  g.setClip({0, 96, g.W, pageEnd_ - 96});
}
inline void App::endPage(Gfx &g) {
  int most = std::max(0, y_ + scroll_ + 12 - pageEnd_);
  if (scroll_ > most) {
    scroll_ = most;
    dirty = true;
  }
  if (most > 0) {                                       // how far down the page this is
    int room = pageEnd_ - 100, len = std::max(40, room * room / (room + most));
    g.round(g.W - 6, 98 + (room - len) * scroll_ / most, 3, len, 1.5f, DIM, 20);
  }
  g.noClip();
}
inline void App::pageHit(Rect r, std::function<void()> f) {
  int top = std::max(r.y, 96), end = std::min(r.y + r.h, pageEnd_);
  if (end > top && f) {
    hit({r.x, top, r.w, end - top}, std::move(f));
  }
}
inline void App::row(Gfx &g, const std::string &label, const std::string &value, std::function<void()> f, RowStyle s) {
  int inside = g.W - 24 - 36 - (f || s.locked ? 22 : 0);
  bool two = !value.empty() && Gfx::width(F16, label.c_str()) + 18 + Gfx::width(F16, value.c_str()) > inside;   // the value goes under the label when they don't fit side by side
  auto names = wrap(label, F16, inside);
  std::vector<std::string> subs;
  for (size_t at = 0; at < s.sub.size();) {
    size_t end = std::min(s.sub.find('\n', at), s.sub.size());
    for (auto &l : wrap(s.sub.substr(at, end - at), F13, inside)) {
      subs.push_back(l);
    }
    at = end + 1;
  }
  int h = 38 + int(names.size()) * F16.line + (two ? F16.line + 4 : 0) + int(subs.size()) * F13.line + (subs.empty() ? 0 : 4);
  if (y_ + h > 90 && y_ < pageEnd_) {
    g.round(12, y_, g.W - 24, h, 16, CARD);
    int y = y_ + 19;
    int first = y;
    for (auto &n : names) {
      g.text(30, y, n.c_str(), F16, s.locked ? DIM : TXT);
      y += F16.line;
    }
    if (two) {
      g.textFit(30, y + 4, inside, value.c_str(), F16, s.color == TXT ? BLUE : s.color);
      y += F16.line + 4;
    } else {
      g.text(30 + inside - Gfx::width(F16, value.c_str()), first, value.c_str(), F16, s.locked ? DIM : s.color == TXT && f ? BLUE : s.color);
    }
    y += subs.empty() ? 0 : 4;
    for (auto &t : subs) {
      g.text(30, y, t.c_str(), F13, s.subColor);
      y += F13.line;
    }
    float cx = g.W - 32, cy = first + 11;
    if (s.locked) {
      g.ring(cx, cy - 4, 4.5f, 2, DIM);
      g.round(cx - 7, cy - 2, 14, 11, 3, DIM);
    } else if (f) {
      g.line({cx - 2, cy - 5}, {cx + 3, cy}, 2, DIM);
      g.line({cx + 3, cy}, {cx - 2, cy + 5}, 2, DIM);
    }
    pageHit({12, y_, g.W - 24, h}, std::move(f));
  }
  y_ += h + 8;
}
inline void App::toggle(Gfx &g, const std::string &label, bool on, std::function<void()> f, const std::string &sub, bool locked) {
  row(g, label, on ? "On" : "Off", std::move(f), {on ? GREEN : DIM, sub, locked, DIM});
}
inline void App::note(Gfx &g, const std::string &text, Color c, const Font &f) {
  y_ += 4;
  for (auto &l : wrap(text, f, g.W - 48)) {
    g.text(24, y_, l.c_str(), f, c);
    y_ += f.line;
  }
  y_ += 10;
}
inline void App::warning(Gfx &g, const std::string &text) {
  auto lines = wrap(text, F16, g.W - 60);
  int h = 28 + int(lines.size()) * F16.line;
  g.round(12, y_, g.W - 24, h, 16, 0x4A2A10);
  int y = y_ + 14;
  for (auto &l : lines) {
    g.text(30, y, l.c_str(), F16, 0xFFC08A);
    y += F16.line;
  }
  y_ += h + 8;
}
inline void App::heading(Gfx &g, const char *text) {
  y_ += 14;
  g.text(24, y_, text, F16, DIM);
  y_ += F16.line + 8;
}
inline void App::bigButton(Gfx &g, const char *text, Color bg, Color c, std::function<void()> f) {
  g.round(12, y_, g.W - 24, 58, 29, bg);
  g.textC(g.W / 2, y_ + 15, text, F20, c);
  pageHit({12, y_, g.W - 24, 58}, std::move(f));
  y_ += 68;
}

// ---------------------------------------------------------------- typing
inline void App::drawEntry(Gfx &g) {
  header(g, entry_.title.c_str(), true);
  int kb = g.H - 240, y = 104;
  for (auto &l : wrap(entry_.hint, F16, g.W - 48)) {
    g.text(24, y, l.c_str(), F16, DIM);
    y += F16.line;
  }
  y += 14;
  bool hide = entry_.secret && !entry_.shown;
  std::string t = hide ? std::string(entry_.value.size(), '*') : entry_.value;
  auto lines = wrap(t, F20, g.W - 72);
  if (lines.size() > 5) {
    lines.erase(lines.begin(), lines.end() - 5);        // what is being typed stays in view
  }
  int h = int(lines.size()) * F20.line + 28;
  g.round(12, y, g.W - 24, h, 18, CARD);
  int end = 32;
  for (size_t i = 0; i < lines.size(); i++) {
    end = g.text(32, y + 14 + int(i) * F20.line, lines[i].c_str(), F20, TXT);
  }
  g.rect(end + 2, y + 14 + int(lines.size() - 1) * F20.line, 2, 26, ORANGE);
  y += h + 10;
  if (entry_.secret) {
    g.round(12, y, 110, 48, 24, CARD);
    g.textC(67, y + 12, entry_.shown ? "Hide" : "Show", F16, BLUE);
    hit({12, y, 110, 48}, [this] { entry_.shown = !entry_.shown; });
    y += 58;
  }
  for (auto &l : wrap(entry_.error, F16, g.W - 48)) {
    g.text(24, y, l.c_str(), F16, RED);
    y += F16.line;
  }
  keyboard(g, kb, entry_.value, entry_.ok.empty() ? "OK" : entry_.ok.c_str(), [this] {
    Entry e = entry_;
    if (e.value.size() > e.max) {
      entry_.error = "That is too long. " + std::to_string(e.max) + " characters at most.";
      return;
    }
    back();
    std::string wrong = e.done(e.value);
    std::fill(entry_.value.begin(), entry_.value.end(), 0);                             // it may be a password
    if (!wrong.empty()) {
      e.error = wrong;
      bool shown = e.shown;
      int keys = keys_;
      ask(e);
      entry_.shown = shown;
      keys_ = keys;
    }
  });
}

// ---------------------------------------------------------------- choosing
inline void App::drawChoose(Gfx &g) {
  page(g, pick_.title.c_str());
  if (!pick_.note.empty()) {
    note(g, pick_.note);
  }
  for (auto &it : pick_.items) {
    int v = it.second;
    if (y_ + 56 > 90 && y_ < pageEnd_) {
      g.round(12, y_, g.W - 24, 52, 16, CARD);
      g.ring(42, y_ + 26, 9, 2, v == pick_.now ? ORANGE : DIM);
      if (v == pick_.now) {
        g.circle(42, y_ + 26, 5, ORANGE);
      }
      g.textFit(66, y_ + 14, g.W - 100, it.first.c_str(), F16, TXT);
      pageHit({12, y_, g.W - 24, 56}, [this, v] {
        auto f = pick_.done;
        back();
        f(v);
      });
    }
    y_ += 58;
  }
  endPage(g);
}
inline void App::drawConfirm(Gfx &g) {
  page(g, sure_.title.c_str());
  note(g, sure_.text, TXT);
  y_ += 12;
  bigButton(g, sure_.yes.c_str(), sure_.danger ? RED : ORANGE, 0x10171F, [this] {
    auto f = sure_.done;
    back();
    f();
  });
  bigButton(g, "Cancel", LINE, TXT, [this] { back(); });
  endPage(g);
}

inline void App::drawMore(Gfx &g) {
  switch (screen) {
    case SETTINGS: drawSettings(g); break;
    case S_WIFI: drawWifi(g); break;
    case S_NETWORK: drawNetwork(g); break;
    case S_ATLAS: drawAtlasSettings(g); break;
    case S_RADIO: drawRadio(g); break;
    case S_CHANNEL: drawChannel(g); break;
    case S_QR: drawQr(g); break;
    case S_ADVANCED: drawAdvanced(g); break;
    case S_SECTION: drawSection(g); break;
    case S_SAVE: drawSave(g); break;
    case S_DISPLAY: drawDisplay(g); break;
    case S_TIME: drawTime(g); break;
    case S_BATTERY: drawBattery(g); break;
    case S_ABOUT: drawAbout(g); break;
    case S_LICENSES: drawLicenses(g); break;
    case S_RESET: drawReset(g); break;
    case CALC: drawCalc(g); break;
    case CALC_PAST: drawCalcPast(g); break;
    case SCAN: drawScan(g); break;
    case SCAN_ITEM: drawScanItem(g); break;
    case SCAN_HELP: drawScanHelp(g); break;
    case S_CHIP: drawChip(g); break;
    case S_UPDATE: drawUpdate(g); break;
    case S_TAK: drawTak(g); break;
    case PLACES: drawPlaces(g); break;
    case ENTRY: drawEntry(g); break;
    case CHOOSE: drawChoose(g); break;
    case CONFIRM: drawConfirm(g); break;
    default: drawHome(g);
  }
}
}  // namespace nomad
