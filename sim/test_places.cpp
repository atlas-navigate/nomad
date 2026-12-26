// Saved places: the list, what is kept of it, and the way through the screens. Runs the real App with no map card.
#include "../firmware/core/app.h"
#include "check.h"
namespace nomad {
bool gunzip(const uint8_t *, size_t, std::vector<uint8_t> &, size_t) { return false; }
// The simulator's back door into App (sim_pages.h has the big one).
struct Pages {
  App &a;
  bool card() const { return a.pin_.on; }
  std::string name() const { return a.pin_.name; }
  std::string about() const { return a.pin_.about; }
  std::string toast() const { return a.toastOn_ ? a.toast_ : ""; }
  std::string &typed() { return a.entry_.value; }
  std::string error() const { return a.entry_.error; }
  void pick(int v) {
    auto f = a.pick_.done;
    a.back();
    f(v);
  }
  size_t picks() const { return a.pick_.items.size(); }
  int cardTop() const { return a.cardTop(); }
  void back() { a.back(); }
};
}
using namespace nomad;

static std::vector<uint16_t> fb(480 * 800);
static Gfx g(fb.data(), 480, 800);
static SavedPlace place(SavedPlace::Kind k, int32_t lat, int32_t lon, const char *name) { return {k, {lat, lon}, name}; }

int main() {
  // ---- the list
  Places p;
  p.put(place(SavedPlace::HOME, 39286000, -76590500, "Near Highland Avenue"));
  p.put(place(SavedPlace::OTHER, -1, 5, "  Two \n lines and a very long name that goes on and on and on, well past sixty  "));
  p.put(place(SavedPlace::WORK, 90000000, 180000000, ""));
  Places q;
  q.load(p.dump());
  bool same = q.all.size() == 3;
  for (size_t i = 0; same && i < 3; i++) {
    same = q.all[i].kind == p.all[i].kind && q.all[i].at.lat == p.all[i].at.lat && q.all[i].at.lon == p.all[i].at.lon && q.all[i].name == p.all[i].name;
  }
  ok(same && q.all[1].name.size() <= Places::NAME_MOST && q.all[1].name.find('\n') == std::string::npos && q.all[1].name.rfind("Two", 0) == 0, "what is kept comes back the same, each name on one line");
  q.load("0 39000000 -77000000 Good\ngarbage\n0 99000000 0 North of the pole\n0 1 1\n7 1 1 No such kind\n0 2 2 \n\n0 38000000 -76000000 Cut off in the mid");
  ok(q.all.size() == 2 && q.all[0].name == "Good" && q.all[1].name == "Cut off in the mid", "broken lines are left out, the good ones stay");
  q.load("");
  ok(q.all.empty(), "nothing kept, nothing there");
  p.put(place(SavedPlace::HOME, 5, 5, "New home"));
  ok(p.all.size() == 3 && p.find(SavedPlace::HOME)->at.lat == 5, "there is one Home");
  p.put(place(SavedPlace::OTHER, 5, 5, "Not home"));
  ok(p.all.size() == 3 && !p.find(SavedPlace::HOME), "and one name for each spot");
  for (int i = 0; p.all.size() < Places::MOST; i++) {
    p.put(place(SavedPlace::OTHER, 1000 + i, 0, "Many"));
  }
  ok(!p.put(place(SavedPlace::OTHER, 7, 7, "One more")) && p.all.size() == Places::MOST, "the list has an end");
  ok(p.put(place(SavedPlace::OTHER, 5, 5, "Renamed")) && p.put(place(SavedPlace::WORK, 8, 8, "")) && p.all.size() == Places::MOST, "but a full one can still be changed");

  // ---- the screens
  Router r;
  TileMap m;
  MeshClient mesh;
  App a(r, m, mesh);
  Pages s{a};
  std::string kept;
  int saves = 0;
  bool works = true;
  a.onPlaces = [&] {
    saves++;
    kept = a.places.dump();
    return works;
  };
  a.ms = 5000;
  a.view.lat = 39;
  a.view.lon = -77;
  a.follow = false;
  auto tap = [&](int x, int y) {
    a.draw(g);
    a.tap(x, y);
    a.draw(g);
  };
  const int DIRECTIONS = 120, SAVE = 350, BUTTONS = 726 - 164 + 110;
  a.draw(g);
  a.longPress(240, 300);
  ok(a.screen == App::MAP && s.card() && s.name() == "Dropped pin" && !a.nav.active, "holding the map shows the spot, and does not start directions");
  a.draw(g);
  a.longPress(240, s.cardTop() + 20);
  a.longPress(240, 760);
  a.longPress(240, 60);
  ok(std::string(s.toast()).empty() && fabs(a.view.lat - 39) < .1, "holding the card, the tabs or the search bar does nothing");
  tap(DIRECTIONS, BUTTONS);
  ok(s.card() && s.toast() == "Waiting for GPS", "Directions without a position says so, and the card stays");
  const Point first{int32_t(a.view.lat * 1e6), int32_t(a.view.lon * 1e6)};
  tap(SAVE, BUTTONS);
  ok(a.screen == App::CHOOSE && s.picks() == 3, "Save asks what it is");
  s.pick(SavedPlace::HOME);
  ok(a.screen == App::MAP && a.places.all.size() == 1 && s.name() == "Home" && s.about() == "Dropped pin" && saves == 1 && kept.size(), "saved as Home, and kept");
  a.longPress(240, 300);
  tap(SAVE, BUTTONS);
  s.pick(SavedPlace::OTHER);
  ok(a.screen == App::ENTRY && s.typed() == "Dropped pin", "a name of your own starts with what is known");
  s.typed() = "   ";
  tap(420, 770);
  ok(a.screen == App::ENTRY && !s.error().empty() && a.places.all.size() == 1, "an empty name is not taken");
  s.typed() = "Trail head";
  tap(420, 770);
  ok(a.screen == App::MAP && a.places.all.size() == 2 && s.name() == "Trail head", "saved with that name");
  tap(SAVE, BUTTONS);
  ok(s.picks() == 2, "a saved place can be changed");
  s.pick(0);
  s.typed() = "Lake";
  tap(420, 770);
  ok(a.places.all.size() == 2 && a.places.matching("LAKE", 9).size() == 1 && a.places.matching("trail", 9).empty(), "renamed");

  // The search has them on top.
  a.screen = App::SEARCH;
  a.query = "hom";
  a.draw(g);
  a.tap(200, 140);
  ok(a.screen == App::MAP && s.name() == "Home" && fabs(a.view.lat * 1e6 - first.lat) < 2, "typing \"hom\" finds Home, and a tap shows it");
  a.screen = App::SEARCH;
  a.query.clear();
  tap(200, 140 + 60);
  ok(a.screen == App::PLACES, "Saved places opens from an empty search, below Home");
  s.back();
  ok(a.screen == App::SEARCH, "and goes back there");
  a.query = "38.5, -76.5";
  a.draw(g);
  a.tap(200, 140);
  ok(a.screen == App::MAP && s.card() && fabs(a.view.lat - 38.5) < 1e-5 && fabs(a.view.lon + 76.5) < 1e-5, "typed coordinates are shown");
  a.screen = App::SEARCH;
  a.query = "lake";
  Fix f;
  f.valid = true;
  f.lat = 39;
  f.lon = -77;
  a.onFix(f);
  tap(420, 770);
  ok(s.toast() == "No road route to there", "Go starts directions to the saved place at once (no roads in this test)");
  a.action();
  ok(a.screen == App::MAP, "the side button shows the map");
  a.action();
  ok(!s.card(), "and once more closes the card");

  // Deleting asks first, and a failure to keep it is said.
  a.show(*a.places.find(SavedPlace::HOME));
  tap(SAVE, BUTTONS);
  ok(a.screen == App::CONFIRM && a.places.all.size() == 2, "deleting Home asks first");
  s.back();
  ok(a.places.all.size() == 2 && a.screen == App::MAP, "Cancel keeps it");
  works = false;
  tap(SAVE, BUTTONS);
  for (int y = 130; y < 400 && a.screen == App::CONFIRM && a.places.all.size() == 2; y += 20) {
    tap(240, y);
  }
  ok(a.places.all.size() == 1 && s.card() && s.toast() == "NOMAD could not save your places", "deleted; and when it can't be kept, NOMAD says so");
  works = true;
  a.screen = App::PLACES;
  a.draw(g);
  tap(240, 130);
  ok(a.screen == App::CHOOSE, "Save where I am now");
  s.pick(SavedPlace::WORK);
  ok(a.screen == App::PLACES && a.places.find(SavedPlace::WORK) && a.places.find(SavedPlace::WORK)->at.lat == 39000000, "saves the GPS position");
  a.nav.active = true;
  a.screen = App::MAP;
  a.draw(g);
  a.longPress(240, 300);
  ok(s.cardTop() == 726, "no card during directions");
  return bad != 0;
}
