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

  // Which source is believed.
  const uint32_t t = 1797880000;
  Clock c;
  c.set(GPS_TIME, 1000000, 0);
  ok(c.now(5000) == 0 && c.from() == NO_TIME, "no time yet, and a nonsense time is ignored");
  c.set(INTERNET_TIME, t, 1000);
  ok(c.now(61000) == t + 60, "internet time runs on");
  c.set(ATLAS_TIME, t + 100, 61000);
  c.set(INTERNET_TIME, t, 62000);
  ok(c.now(62000) == t + 101 && c.from() == ATLAS_TIME, "ATLAS beats the internet");
  c.set(GPS_TIME, t + 200, 62000);
  c.set(ATLAS_TIME, t, 63000);
  ok(c.now(63000) == t + 201 && c.from() == GPS_TIME, "the GPS beats ATLAS");
  c.set(ATLAS_TIME, t + 4000, 62000 + 3600000);
  ok(c.from() == ATLAS_TIME && c.now(62000 + 3600000) == t + 4000, "ATLAS steps in after an hour without the GPS");
  Clock w;
  w.set(GPS_TIME, t, 0xFFFFF000u);
  ok(w.now(0xFFFFFFFFu) == t + 4 && w.now(5904) == t + 10, "right when the running milliseconds start again at 0");
  ok(httpDate("Tue, 22 Dec 2026 13:17:16 GMT") == 1797945436 && httpDate("Mon, 29 Feb 2028 00:00:00 GMT") == 1835395200, "web server dates");
  ok(!httpDate("Tue, 22 Foo 2026 13:17:16 GMT") && !httpDate("") && !httpDate("Tue, 22 anF 2026 13:17:16 GMT"), "broken web server dates");
  return bad != 0;
}
