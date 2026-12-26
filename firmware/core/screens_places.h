// One place on the map with its card, saving it, and the list of saved places. Part of App (app.h).
#pragma once
namespace nomad {

// ---------------------------------------------------------------- one place, shown on the map
inline void App::show(Point at, const std::string &name, const std::string &about, float zoom) {
  pin_ = {true, at, name, about};
  view.lat = at.lat * 1e-6;
  view.lon = at.lon * 1e-6;
  view.zoom = zoom;
  follow = false;
  screen = MAP;
  trail_.clear();
  dirty = true;
}
inline void App::show(const SavedPlace &s) { show(s.at, s.title(), s.kind == SavedPlace::OTHER ? "" : s.name); }
// What to call a spot that has no name: the nearest street.
inline std::string App::spotName(Point at) {
  Snap s;
  char street[80] = "";
  if (R.snap(at, -1, s, 200)) {
    R.name(R.road(s.road).name, street, sizeof street);
  }
  return *street ? std::string("Near ") + street : "Dropped pin";
}
inline int App::cardTop() const { return !nav.active && pin_.on ? bar_ - 164 : bar_; }
inline void App::drawPin(Gfx &g, const View &v) {
  const V2 p = TileMap::project(v, pin_.at.lat * 1e-6, pin_.at.lon * 1e-6);
  g.circle(p.x, p.y - 30, 17, 0xFFFFFF);
  g.polygon({{p.x - 13, p.y - 20}, {p.x + 13, p.y - 20}, {p.x, p.y + 2}}, {3}, 0xFFFFFF);
  g.circle(p.x, p.y - 30, 14, RED);
  g.polygon({{p.x - 10, p.y - 21}, {p.x + 10, p.y - 21}, {p.x, p.y - 3}}, {3}, RED);
  g.circle(p.x, p.y - 30, 5, 0xFFFFFF);
}
inline void App::drawPinCard(Gfx &g) {
  const int top = cardTop();
  const SavedPlace *saved = places.find(pin_.at);
  g.round(12, top, g.W - 24, 152, 20, BG);
  hit({12, top, g.W - 24, 152}, [] {});                 // a tap beside the buttons must not reach the map under the card
  int x = 30;
  if (saved) {
    placeMark(g, saved->kind, 44, top + 34);
    x = 72;
  }
  g.textFit(x, top + 14, g.W - 72 - x, pin_.name.c_str(), F20, TXT);
  char d[20];
  std::string about = pin_.about;
  if (fix.valid) {
    distText(distM(pt(fix), pin_.at), d, 20);
    about = std::string(d) + " away" + (about.empty() ? "" : "  /  " + about);
  }
  g.textFit(x, top + 44, g.W - 72 - x, about.c_str(), F16, DIM);
  icon(g, 5, g.W - 42, top + 32, DIM);
  hit({g.W - 72, top, 60, 60}, [this] { pin_.on = false; });
  const int w = (g.W - 24 - 36) / 2, y = top + 86;
  g.round(24, y, w, 52, 26, ORANGE);
  g.textC(24 + w / 2, y + 14, "Directions", F20, 0x10171F);
  hit({24, y, w, 52}, [this] {
    const Pin p = pin_;
    go(p.at, p.name.c_str());
  });
  g.round(36 + w, y, w, 52, 26, LINE);
  g.textC(36 + w + w / 2, y + 14, saved ? "Change" : "Save", F20, TXT);
  hit({36 + w, y, w, 52}, [this] {
    if (const SavedPlace *s = places.find(pin_.at)) {
      changePlace(*s);
    } else {
      savePlace(pin_.at, pin_.name);
    }
  });
}

// ---------------------------------------------------------------- saving, renaming, deleting
inline void App::keepPlaces(const char *done) {
  toast(!onPlaces || onPlaces() ? done : "NOMAD could not save your places");
  if (const SavedPlace *s = places.find(pin_.at)) {     // the card shows the new name
    pin_.name = s->title();
    pin_.about = s->kind == SavedPlace::OTHER ? "" : s->name;
  }
}
inline void App::keepPlace(const SavedPlace &s) {
  if (!places.put(s)) {
    toast("200 places are saved. Delete one first");
    return;
  }
  keepPlaces("Saved");
}
inline void App::namePlace(Point at, const std::string &name) {
  Entry e;
  e.title = "Name of this place";
  e.value = Places::clean(name);
  e.ok = "Save";
  e.max = Places::NAME_MOST;
  e.done = [this, at](const std::string &typed) -> std::string {
    if (Places::clean(typed).empty()) {
      return "Type a name.";
    }
    keepPlace({SavedPlace::OTHER, at, typed});
    return "";
  };
  ask(e);
}
inline void App::savePlace(Point at, const std::string &name) {
  Pick p;
  p.title = "Save this place";
  p.note = name;
  p.now = -1;
  p.items = {{places.find(SavedPlace::HOME) ? "Home, instead of the one you have" : "Home", SavedPlace::HOME}, {places.find(SavedPlace::WORK) ? "Work, instead of the one you have" : "Work", SavedPlace::WORK}, {"A name of your own", SavedPlace::OTHER}};
  p.done = [this, at, name](int kind) {
    if (kind == SavedPlace::OTHER) {
      namePlace(at, name);
    } else {
      keepPlace({SavedPlace::Kind(kind), at, name});
    }
  };
  choose(p);
}
inline void App::changePlace(const SavedPlace &s) {
  auto remove = [this, s] {
    confirm({"Delete this place?", s.title() + " will no longer be on your map or in your list.", "Delete", true, [this, s] {
      places.remove(s.at);
      if (pin_.at.lat == s.at.lat && pin_.at.lon == s.at.lon) {
        pin_.name = s.name;                             // it stays on the map, and can be saved again
        pin_.about.clear();
      }
      keepPlaces("Deleted");
    }});
  };
  if (s.kind != SavedPlace::OTHER) {
    remove();                                           // Home and Work have no other name
    return;
  }
  Pick p;
  p.title = s.name;
  p.now = -1;
  p.items = {{"Change the name", 0}, {"Delete", 1}};
  p.done = [this, s, remove](int what) {
    if (what) {
      remove();
    } else {
      namePlace(s.at, s.name);
    }
  };
  choose(p);
}

// ---------------------------------------------------------------- saved places on the map and in lists
inline void App::placeMark(Gfx &g, SavedPlace::Kind kind, float x, float y) {
  g.circle(x, y, 18, BG);                               // a dark edge, for the day colors
  g.circle(x, y, 16, GOLD);
  if (kind == SavedPlace::HOME) {
    g.polygon({{x, y - 10}, {x + 10, y}, {x + 7, y}, {x + 7, y + 8}, {x - 7, y + 8}, {x - 7, y}, {x - 10, y}}, {7}, BG);
  } else if (kind == SavedPlace::WORK) {
    g.round(x - 9, y - 4, 18, 12, 2, BG);
    g.ring(x, y - 5, 3.5f, 2, BG);
  } else {
    std::vector<V2> star;
    for (int i = 0; i < 10; i++) {
      const float a = -M_PI / 2 + i * M_PI / 5, r = i % 2 ? 4.4f : 11;
      star.push_back({x + cosf(a) * r, y + sinf(a) * r});
    }
    g.polygon(star, {10}, BG);
  }
}
inline void App::drawPlacesOnMap(Gfx &g, const View &v) {
  for (auto &s : places.all) {
    const V2 p = TileMap::project(v, s.at.lat * 1e-6, s.at.lon * 1e-6);
    if (p.x < -20 || p.y < 30 || p.x > g.W + 20 || p.y > bar_) {
      continue;
    }
    placeMark(g, s.kind, p.x, p.y);
    if (v.zoom >= 13) {
      const std::string t = s.title().size() > 24 ? s.title().substr(0, 23) + "." : s.title();
      g.textOutline(int(p.x) - Gfx::width(F13, t.c_str()) / 2, int(p.y) + 19, t.c_str(), F13, night ? NIGHT.label : DAY.label, night ? NIGHT.halo : DAY.halo);
    }
    if (!nav.active) {
      const Point at = s.at;
      hit({int(p.x) - 28, int(p.y) - 28, 56, 56}, [this, at] {
        if (const SavedPlace *s = places.find(at)) {
          show(SavedPlace(*s));
        }
      });
    }
  }
}
inline void App::drawPlaces(Gfx &g) {
  page(g, "Saved places");
  const Point me = fix.valid ? pt(fix) : Point{int32_t(view.lat * 1e6), int32_t(view.lon * 1e6)};
  bigButton(g, "Save where I am now", ORANGE, 0x10171F, [this] {
    if (fix.valid) {
      savePlace(pt(fix), spotName(pt(fix)));
    } else {
      toast("Waiting for GPS");
    }
  });
  if (places.all.empty()) {
    note(g, "Nothing saved yet. Search for a place or hold your finger on the map, then tap Save.");
  }
  std::vector<SavedPlace> all = places.all;
  auto rank = [&](const SavedPlace &s) { return s.kind == SavedPlace::HOME ? -2 : s.kind == SavedPlace::WORK ? -1 : distM(me, s.at); };
  std::stable_sort(all.begin(), all.end(), [&](const SavedPlace &a, const SavedPlace &b) { return rank(a) < rank(b); });
  for (auto &s : all) {
    char d[20] = "";
    distText(distM(me, s.at), d, 20);
    row(g, s.title(), d, [this, s] { show(s); }, s.kind == SavedPlace::OTHER ? "" : s.name);
  }
  endPage(g);
}
}  // namespace nomad
