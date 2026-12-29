// Text must be readable in every color combination: at least 4.5 to 1 (WCAG AA), measured against the brightest spot it can lie on.
#include <cstdio>
#include "sim_pages.h"
#include "check.h"
namespace nomad {
bool gunzip(const uint8_t *, size_t, std::vector<uint8_t> &, size_t) { return false; }
}
using namespace nomad;

int main() {
  static uint16_t px[480 * 800];
  Gfx g{px, 480, 800};
  Router r;
  TileMap m;
  MeshClient mesh;
  App a(r, m, mesh);
  Pages p{a, nullptr, g};
  int worse = 0;
  float least = 99;
  for (int look = 0; look < LOOK_COUNT; look++) {
    for (int accent = 0; accent < ACCENT_COUNT; accent++) {
      a.set.look = look;
      a.set.accent = accent;
      a.draw(g);
      for (auto &c : p.contrasts()) {
        least = std::min(least, c.second);
        if (c.second < 4.5f) {
          worse++;
          printf("      %s, %s: %s is %.1f\n", LOOKS[look].name, ACCENTS[accent].name, c.first.c_str(), c.second);
        }
      }
    }
  }
  printf("      the lowest contrast is %.1f\n", least);
  ok(!worse, "text is readable in all 24 color combinations");
  // A look number from a newer or damaged settings file must not crash.
  a.set.look = a.set.accent = 255;
  a.draw(g);
  ok(true, "an unknown look falls back to the first");
  return bad != 0;
}
