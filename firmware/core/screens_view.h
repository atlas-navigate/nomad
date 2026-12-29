// The screen that shows ATLAS's own page. The picture itself is already in the screen buffer when this draws around it. Part of App (app.h).
#pragma once
namespace nomad {
constexpr int VIEW_TOP = 32, KEYS_TALL = 240;
inline bool App::busy() const {                         // ATLAS never comes up in the middle of these
  return lock.locked || nav.active || (screen != HOME && screen != MAP && screen != MSGS && screen != PEOPLE && screen != ATLAS && screen != VIEW) || ms - touchedMs_ < 3000;
}
inline bool App::viewKeys() const { return viewNews_.field && question_.empty() && set.atlasTold; }
inline void App::viewTick() {
  if (!view_) {
    return;
  }
  const bool online = st.atlas == AtlasLink::ONLINE;
  if (online && !wasOnline_ && set.openAtlas) {
    viewAsk_ = std::max<uint32_t>(ms, 1);
  }
  wasOnline_ = online;
  if (viewAsk_ && (!online || screen == VIEW || ms - viewAsk_ > 120000)) {
    viewAsk_ = 0;
  }
  view_->show(lit && !lock.locked && (screen == VIEW || (viewAsk_ && !busy())));

  const AtlasView::News n = view_->news();
  if (n.ready != viewNews_.ready || n.field != viewNews_.field) {
    dirty = true;
    typed_ = "\x01";
    shift_ = n.field == 1;
    keys_ = 0;
  }
  viewNews_ = n;
  if (!n.question.empty()) {
    question_ = n.question;
    dirty = true;
  }
  if (!n.ready) {
    question_.clear();
    viewTall_ = AtlasView::H;
  }
  if (!n.note.empty()) {
    toast(n.note.c_str());
  }
  if (!n.ended.empty() && screen == VIEW) {
    screen = HOME;
    trail_.clear();
    toast(n.ended.c_str());
    viewAsk_ = online && n.refused != 404 ? std::max<uint32_t>(ms, 1) : 0;                                 // comes back by itself, if the person is still here
  }
  if (view_->waiting()) {
    if (viewAsk_ && screen != VIEW && !busy()) {
      screen = VIEW;
      trail_.clear();
      viewAsk_ = 0;
    }
    dirty |= screen == VIEW;
  }
  if (screen != VIEW) {
    return;
  }
  if (typed_.empty()) {                                 // the mark in front was deleted
    view_->say("KBackspace");
  } else if (typed_.size() > 1) {
    view_->say("k" + typed_.substr(1));
  }
  typed_ = "\x01";
  const int tall = viewKeys() ? AtlasView::H - KEYS_TALL : AtlasView::H;                // both divide by 16
  if (n.ready && tall != viewTall_) {
    viewTall_ = tall;
    view_->say("h" + std::to_string(tall));
  }
}
// Raw touches. Returns true when they belong to ATLAS's page.
inline bool App::finger(int x, int y, bool down) {
  if (lock.locked) {
    return false;
  }
  if (down) {
    touchedMs_ = ms;
  }
  if (!down) {
    bool was = finger_ != 0;
    if (finger_ == 1) {
      if (x || y) {
        view_->say("m " + std::to_string(fingerX_) + " " + std::to_string(fingerY_));
      }
      view_->say("u");
    }
    finger_ = 0;
    pressed_ = false;
    return was;
  }
  if (finger_ == 1 && screen != VIEW) {
    view_->say("c");
    finger_ = 2;                                        // the rest of this touch means nothing
  }
  if (finger_ == 2) {
    return true;
  }
  const int v = y - VIEW_TOP;
  if (!finger_) {
    if (pressed_) {
      return false;                                     // it began somewhere else
    }
    pressed_ = true;
    if (screen == FLAPPY && flappy_.alive && y >= Flappy::TOP && y < bar_) {                 // at once, not when the finger leaves
      flappy_.flap();
      finger_ = 2;
      dirty = true;
      return true;
    }
    if (screen != VIEW || !view_ || !viewNews_.ready || !set.atlasTold || !question_.empty() || v < 0 || v >= viewTall_) {
      return false;
    }
    finger_ = 1;
    fingerMs_ = ms;
    fingerX_ = x;
    fingerY_ = v;
    view_->say("d " + std::to_string(x) + " " + std::to_string(v));
    return true;
  }
  if (abs(x - fingerX_) + abs(v - fingerY_) >= 3 && ms - fingerMs_ >= 25) {
    fingerMs_ = ms;
    fingerX_ = std::clamp(x, 0, AtlasView::W - 1);
    fingerY_ = std::clamp(v, 0, AtlasView::H - 1);
    view_->say("m " + std::to_string(fingerX_) + " " + std::to_string(fingerY_));
  }
  return true;
}
inline void App::viewCard(Gfx &g, const std::string &text, const char *yes, const char *no, std::function<void(bool)> done) {
  auto lines = wrap(text, F16, g.W - 88);
  const int h = int(lines.size()) * F16.line + 104;
  const int top = std::max(VIEW_TOP + 8, (g.H - h) / 2);
  g.round(12, top - 4, g.W - 24, h + 8, 24, ACCENT);
  g.round(16, top, g.W - 32, h, 20, BG);
  int y = top + 20;
  for (auto &l : lines) {
    g.text(44, y, l.c_str(), F16, TXT);
    y += F16.line;
  }
  y += 12;
  const int w = no ? (g.W - 100) / 2 : g.W - 88;
  g.round(44, y, w, 52, 26, ACCENT);
  g.textC(44 + w / 2, y + 14, yes, F16, INK);
  hit({44, y, w, 52}, [done] { done(true); });
  if (no) {
    g.round(g.W - 44 - w, y, w, 52, 26, LINE);
    g.textC(g.W - 44 - w / 2, y + 14, no, F16, TXT);
    hit({g.W - 44 - w, y, w, 52}, [done] { done(false); });
  }
}
inline void App::drawView(Gfx &g) {
  const bool have = viewPainted > 0;
  g.rect(0, 0, g.W, VIEW_TOP, BG);
  if (have) {
    g.rect(0, VIEW_TOP + viewPainted, g.W, g.H - VIEW_TOP - viewPainted, BG);
  } else {
    g.rect(0, VIEW_TOP, g.W, g.H - VIEW_TOP, BG);
    g.textC(g.W / 2, 330, "Opening ATLAS", F28, TXT);
    g.textC(g.W / 2, 378, "The side button goes back to NOMAD", F16, DIM);
  }
  if (!set.atlasTold) {
    viewCard(g, "This is ATLAS's own screen. Messages you send here come from ATLAS's radio, not from NOMAD's. To write as NOMAD, use Messages in NOMAD. The side button always brings you back.", "OK", nullptr, [this](bool) {
      set.atlasTold = true;
      if (onSettings) {
        onSettings();
      }
    });
  } else if (!question_.empty()) {
    viewCard(g, question_, "Yes", "No", [this](bool yes) {
      question_.clear();
      view_->say(yes ? "y" : "n");
    });
  } else if (viewKeys()) {
    keyboard(g, g.H - KEYS_TALL, typed_, "Enter", [this] { view_->say("KEnter"); });
  }
}
}  // namespace nomad
