// United States time zones, on both days the clocks change in 2026 and 2027.
#include <cstring>
#include "../firmware/core/clock.h"
#include "check.h"
using namespace nomad;

static bool is(int zone, uint32_t utc, const char *want, bool hour24 = false) {
  char b[16];
  setZone(zone);
  clockText(utc, hour24, b, sizeof b);
  if (strcmp(b, want)) {
    printf("      %s at %u: got %s, want %s\n", ZONES[zone].name, utc, b, want);
    return false;
  }
  return true;
}

int main() {
  enum { EASTERN, CENTRAL, MOUNTAIN, ARIZONA, PACIFIC, ALASKA, HAWAII };
  // 8 March 2026: 2 AM becomes 3 AM. 07:00 UTC in the east.
  const uint32_t spring = 1772953200;
  ok(is(EASTERN, spring - 1, "1:59 AM") && is(EASTERN, spring, "3:00 AM"), "spring change, Eastern");
  ok(is(CENTRAL, spring + 3600 - 1, "1:59 AM") && is(CENTRAL, spring + 3600, "3:00 AM"), "spring change, Central is one hour later");
  ok(is(PACIFIC, spring + 3 * 3600 - 1, "1:59 AM") && is(PACIFIC, spring + 3 * 3600, "3:00 AM"), "spring change, Pacific");
  ok(is(ALASKA, spring + 4 * 3600 - 1, "1:59 AM") && is(ALASKA, spring + 4 * 3600, "3:00 AM"), "spring change, Alaska");
  // 1 November 2026: 2 AM becomes 1 AM. 06:00 UTC in the east.
  const uint32_t fall = 1793512800;
  ok(is(EASTERN, fall - 1, "1:59 AM") && is(EASTERN, fall, "1:00 AM"), "autumn change, Eastern");
  ok(is(MOUNTAIN, fall + 2 * 3600 - 1, "1:59 AM") && is(MOUNTAIN, fall + 2 * 3600, "1:00 AM"), "autumn change, Mountain");
  // Arizona and Hawaii never change.
  ok(is(ARIZONA, spring + 2 * 3600 - 1, "1:59 AM") && is(ARIZONA, spring + 2 * 3600, "2:00 AM"), "Arizona does not change in spring");
  ok(is(ARIZONA, fall + 2 * 3600 - 1, "12:59 AM") && is(ARIZONA, fall + 2 * 3600, "1:00 AM"), "Arizona does not change in autumn");
  ok(is(HAWAII, spring, "9:00 PM") && is(HAWAII, fall, "8:00 PM"), "Hawaii does not change");
  ok(is(EASTERN, 1805007599, "1:59 AM") && is(EASTERN, 1805007600, "3:00 AM"), "14 March 2027");
  ok(is(EASTERN, spring, "03:00", true) && is(EASTERN, 1782921600, "12:00 PM") && is(EASTERN, 1782878400, "00:00", true), "24 hour clock, noon and midnight");
  setZone(99);
  ok(is(EASTERN, spring, "3:00 AM"), "a bad saved zone falls back to Eastern");
  return bad != 0;
}
