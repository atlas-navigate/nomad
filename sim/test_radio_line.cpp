// The mesh radio's power is read from its data line. Checks switching on and off, busy traffic, slow polling and a clock that wraps.
#include "../firmware/core/radio_line.h"
#include <cstdio>
#include <cstdlib>
using nomad::RadioLine;
static int bad = 0; static void ok(bool c, const char *s) { printf("%s %s\n", c ? "ok   " : "FAIL ", s); bad += !c; }
int main() {
  srand(5); int wrong = 0, late = 0;
  for (int run = 0; run < 2000; run++) {
    RadioLine L; uint32_t t = run % 2 ? 0xFFFFF000u : 1000; bool power = false; uint32_t changed = t; int poll = 1 + rand() % 60;
    for (int k = 0; k < 3000; k++) {
      t += 1 + rand() % poll; if (rand() % 300 == 0) { power = !power; changed = t; }
      bool data = power && rand() % 3 == 0;                                   // a message is coming in
      bool level = power && (!data || rand() % 2);                            // during data, half the looks catch a low bit
      int r = L.update(level || data, t);
      if (r && L.on != power) wrong++; if (L.on != power && t - changed > 400) late++;
    }
  }
  ok(wrong == 0, "2000 random runs: never reports the wrong state"); ok(late == 0, "every change is noticed within 0.4 s"); return bad != 0;
}
