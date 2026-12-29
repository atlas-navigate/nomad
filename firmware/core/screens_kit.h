// The parts every settings page is made of: rows in a list that scrolls, typing, choosing one of several, and asking twice.
// Part of App (app.h).
#pragma once
namespace nomad {
inline void App::wear(Gfx &g) {
  const int n = set.look < LOOK_COUNT ? set.look : 0;
  const Look &l = LOOKS[n];
  BG = l.bg;
  CARD = l.card;
  LINE = l.line;
  TXT = l.txt;
  DIM = l.dim;
  NAV = l.nav;
  ACCENT = ACCENTS[set.accent < ACCENT_COUNT ? set.accent : 0].c;
  SOFT = mix(ACCENT, CARD, .78f);                       // behind an icon
  SOFTTXT = mix(ACCENT, 0xFFFFFF, .6f);
  MINE = mix(ACCENT, BG, .68f);                         // what the person wrote
  OFF = mix(DIM, BG, .35f);
  DEEP = mix(BG, 0, .35f);
  back_.make(n);
  g.pane = back_.glass.data();
}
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
  joined_ = -1;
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
// The glass behind one row. Rows that follow each other directly become one card with thin lines in between.
inline void App::joinCard(Gfx &g, int h) {
  constexpr int R = 18;
  const bool more = y_ == joined_;
  if (more) {                                           // the row above is not the last one after all: its round corners go
    const Rect was = g.clip;
    for (Rect r : {Rect{12, y_ - R, 11, R}, Rect{g.W - 23, y_ - R, 11, R}, Rect{12, y_ - 2, g.W - 24, 2}}) {
      const int top = std::max(r.y, was.y), end = std::min(r.y + r.h, was.y + was.h);
      if (end > top) {
        g.setClip({r.x, top, r.w, end - top});
        g.glass(12, y_ - R, g.W - 24, R, 0, CARD, 0);
      }
    }
    g.clip = was;
  }
  g.glass(12, y_, g.W - 24, h, R, CARD, more ? 2 : 3);
  if (more) {
    g.rect(30, y_, g.W - 60, 1, 0xFFFFFF, 3);
  }
  joined_ = y_ + h;
}
inline void App::row(Gfx &g, const std::string &label, const std::string &value, std::function<void()> f, RowStyle s) {
  const int x = s.icon < 0 ? 30 : 76;
  const bool flip = s.on >= 0 && !s.locked;
  int inside = g.W - 42 - x + (f || s.locked ? -10 : 12) - (flip ? 44 : 0);
  bool two = !flip && !value.empty() && Gfx::width(F16, label.c_str()) + 18 + Gfx::width(F16, value.c_str()) > inside;   // the value goes under the label when they don't fit side by side
  auto names = wrap(label, F16, inside);
  std::vector<std::string> subs;
  for (size_t at = 0; at < s.sub.size();) {
    size_t end = std::min(s.sub.find('\n', at), s.sub.size());
    for (auto &l : wrap(s.sub.substr(at, end - at), F13, inside)) {
      subs.push_back(l);
    }
    at = end + 1;
  }
  int h = 34 + int(names.size()) * F16.line + (two ? F16.line + 4 : 0) + int(subs.size()) * F13.line + (subs.empty() ? 0 : 4);
  if (y_ + h > 60 && y_ < pageEnd_) {
    joinCard(g, h);
    int y = y_ + 17;
    int first = y;
    if (s.icon >= 0) {
      g.round(24, y_ + h / 2 - 20, 40, 40, 13, SOFT);
      icon(g, s.icon, 44, y_ + h / 2, ACCENT);
    }
    for (auto &n : names) {
      g.text(x, y, n.c_str(), F16, s.locked ? DIM : TXT);
      y += F16.line;
    }
    const Color c = s.locked ? DIM : s.color == TXT && f ? ACCENT : s.color;
    if (flip) {
      const int sx = g.W - 82, sy = y_ + h / 2 - 14;
      g.round(sx, sy, 52, 28, 14, s.on ? ACCENT : LINE);
      g.circle(s.on ? sx + 38 : sx + 14, sy + 14, 10.5f, s.on ? INK : TXT);
    } else if (two) {
      g.textFit(x, y + 4, inside, value.c_str(), F16, c);
      y += F16.line + 4;
    } else {
      g.text(x + inside - Gfx::width(F16, value.c_str()), first, value.c_str(), F16, c);
    }
    y += subs.empty() ? 0 : 4;
    for (auto &t : subs) {
      g.text(x, y, t.c_str(), F13, s.subColor);
      y += F13.line;
    }
    float cx = g.W - 32, cy = first + 11;
    if (s.locked) {
      g.ring(cx, cy - 4, 4.5f, 2, DIM);
      g.round(cx - 7, cy - 2, 14, 11, 3, DIM);
    } else if (f && !flip) {
      g.line({cx - 2, cy - 5}, {cx + 3, cy}, 2, DIM);
      g.line({cx + 3, cy}, {cx - 2, cy + 5}, 2, DIM);
    }
    pageHit({12, y_, g.W - 24, h}, std::move(f));
  }
  y_ += h;
  joined_ = y_;
}
inline void App::toggle(Gfx &g, const std::string &label, bool on, std::function<void()> f, const std::string &sub, bool locked) {
  row(g, label, on ? "On" : "Off", std::move(f), {on ? GREEN : DIM, sub, locked, DIM, -1, on});
}
inline void App::note(Gfx &g, const std::string &text, Color c, const Font &f) {
  afterRows();
  y_ += 4;
  for (size_t at = 0; at < text.size();) {
    const size_t end = std::min(text.find('\n', at), text.size());
    for (auto &l : wrap(text.substr(at, end - at), f, g.W - 48)) {
      g.text(24, y_, l.c_str(), f, c);
      y_ += f.line;
    }
    at = end + 1;
  }
  y_ += 10;
}
inline void App::warning(Gfx &g, const std::string &text) {
  afterRows();
  auto lines = wrap(text, F16, g.W - 60);
  int h = 28 + int(lines.size()) * F16.line;
  g.round(12, y_, g.W - 24, h, 18, WARM);
  int y = y_ + 14;
  for (auto &l : lines) {
    g.text(30, y, l.c_str(), F16, WARMTXT);
    y += F16.line;
  }
  y_ += h + 12;
}
inline void App::heading(Gfx &g, const char *text) {
  afterRows();
  y_ += 8;
  g.text(26, y_, text, F16, DIM);
  y_ += F16.line + 8;
}
inline void App::bigButton(Gfx &g, const char *text, Color bg, Color c, std::function<void()> f) {
  afterRows();
  if (bg == LINE) {                                     // the quiet kind
    card(g, 12, y_, g.W - 24, 58, 29);
  } else {
    g.round(12, y_, g.W - 24, 58, 29, bg);
  }
  g.textC(g.W / 2, y_ + 15, text, F20, c);
  pageHit({12, y_, g.W - 24, 58}, std::move(f));
  y_ += 70;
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
  card(g, 12, y, g.W - 24, h);
  int end = 32;
  for (size_t i = 0; i < lines.size(); i++) {
    end = g.text(32, y + 14 + int(i) * F20.line, lines[i].c_str(), F20, TXT);
  }
  g.rect(end + 2, y + 14 + int(lines.size() - 1) * F20.line, 2, 26, ACCENT);
  y += h + 10;
  if (entry_.secret) {
    card(g, 12, y, 110, 48, 24);
    g.textC(67, y + 12, entry_.shown ? "Hide" : "Show", F16, ACCENT);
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
// One of several choices, with a mark in front of the chosen one.
inline void App::option(Gfx &g, const std::string &name, const std::string &text, bool chosen, std::function<void()> f) {
  const std::vector<std::string> about = text.empty() ? std::vector<std::string>() : wrap(text, F13, g.W - 100);
  const int h = 56 + int(about.size()) * F13.line;
  if (y_ + h > 60 && y_ < pageEnd_) {
    joinCard(g, h);
    g.ring(42, y_ + 28, 9, 2, chosen ? ACCENT : DIM);
    if (chosen) {
      g.circle(42, y_ + 28, 5, ACCENT);
    }
    g.textFit(66, y_ + 16, g.W - 100, name.c_str(), F16, TXT);
    for (size_t l = 0; l < about.size(); l++) {
      g.text(66, y_ + 42 + int(l) * F13.line, about[l].c_str(), F13, DIM);
    }
    pageHit({12, y_, g.W - 24, h}, std::move(f));
  }
  y_ += h;
  joined_ = y_;
}
inline void App::drawChoose(Gfx &g) {
  page(g, pick_.title.c_str());
  if (!pick_.note.empty()) {
    note(g, pick_.note);
  }
  for (size_t i = 0; i < pick_.items.size(); i++) {
    const int v = pick_.items[i].second;
    option(g, pick_.items[i].first, i < pick_.about.size() ? pick_.about[i] : "", v == pick_.now, [this, v] {
      auto f = pick_.done;
      back();
      f(v);
    });
  }
  endPage(g);
}
inline void App::drawConfirm(Gfx &g) {
  page(g, sure_.title.c_str());
  note(g, sure_.text, TXT);
  y_ += 12;
  bigButton(g, sure_.yes.c_str(), sure_.danger ? RED : ACCENT, INK, [this] {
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
    case S_LOOK: drawLook(g); break;
    case S_FLAGS: drawFlags(g); break;
    case S_WORDS: drawWords(g); break;
    case S_SHARE: drawShare(g); break;
    case GAMES: drawGames(g); break;
    case GAME_SETUP: drawSetup(g); break;
    case CHESS: drawMatch(g, chess_); break;
    case CHECKERS: drawMatch(g, checkers_); break;
    case SNAKE: drawSnake(g); break;
    case FLAPPY: drawFlappy(g); break;
    case S_LOCK: drawPasscode(g); break;
    case S_CODE: drawCode(g); break;
    case S_FRIEND: drawFriend(g); break;
    case PLACES: drawPlaces(g); break;
    case ENTRY: drawEntry(g); break;
    case CHOOSE: drawChoose(g); break;
    case CONFIRM: drawConfirm(g); break;
    default: drawHome(g);
  }
}
}  // namespace nomad
