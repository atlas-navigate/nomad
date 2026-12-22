// Behaviour of NOMAD's screens that a picture can't show. Runs the real App with no map card.
#include <set>
#include "../firmware/core/app.h"
#include "check.h"
namespace nomad {
bool gunzip(const uint8_t *, size_t, std::vector<uint8_t> &, size_t) { return false; }
}
using namespace nomad;

static std::vector<uint16_t> fb(480 * 800);
static Gfx g(fb.data(), 480, 800);

static bool shows(App &a, const char *) {               // a pop-up is a light bar above the tabs
  a.draw(g);
  return fb[(726 - 150 + 6) * 480 + 240] == Gfx::c565(0xF2F5F8);
}

int main() {
  Router r;
  TileMap m;
  MeshClient mesh;
  App a(r, m, mesh);

  // Pop-ups go away by themselves, also before the GPS has a time.
  a.now = 0;
  a.ms = 5000;
  a.screen = App::MSGS;
  a.toast("Hello");
  a.ms += 3900;
  a.tick();
  ok(shows(a, "Hello"), "a pop-up is still there after 3.9 seconds");
  a.ms += 200;
  a.tick();
  ok(!shows(a, "Hello"), "and gone after 4.1 seconds, with no time from the GPS");
  a.ms = 0xFFFFFF00u;
  a.toast("Hello");
  a.ms += 1000;
  a.tick();
  bool early = !shows(a, "Hello");
  a.ms += 3200;
  a.tick();
  ok(!early && !shows(a, "Hello"), "also when the running time starts again at 0");

  // Every printable character can be typed, by pressing where the keys are.
  a.screen = App::CHAT;
  std::set<char> typed;
  int kb = 800 - 240;
  auto press = [&](int x, int y) {
    a.draw(g);
    a.tap(x, y);
  };
  auto sweep = [&] {
    for (int row = 0; row < 3; row++) {
      for (int x = 4; x < 480; x += 12) {
        if (row == 2 && (x < 70 || x > 410)) {
          continue;                                     // shift and backspace
        }
        a.draft.clear();
        press(x, kb + 30 + row * 58);
        if (a.draft.size()) {
          typed.insert(a.draft[0]);
        }
      }
    }
  };
  a.draft.clear();
  sweep();                                              // shift goes off after the first letter
  for (int row = 0; row < 3; row++) {
    for (int x = 4; x < 480; x += 12) {
      if (row == 2 && (x < 70 || x > 410)) {
        continue;
      }
      press(37, kb + 150);
      a.draft.clear();
      press(x, kb + 30 + row * 58);
      if (a.draft.size()) {
        typed.insert(a.draft[0]);
      } else {
        press(37, kb + 150);
      }
    }
  }
  press(48, kb + 210);
  sweep();
  press(37, kb + 150);
  sweep();
  a.draft.clear();
  press(228, kb + 210);
  typed.insert(a.draft.empty() ? 0 : a.draft[0]);
  std::string missing;
  for (char c = 32; c < 127; c++) {
    if (!typed.count(c)) {
      missing += c;
    }
  }
  if (missing.size()) {
    printf("      missing: %s\n", missing.c_str());
  }
  ok(missing.empty(), "the keyboard can type every printable character");
  return bad != 0;
}
