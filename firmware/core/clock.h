// Local time for the United States. The rules are the C library's own time zone rules, so daylight saving time is right on both change days.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
namespace nomad {
struct Zone {
  const char *name;
  const char *rule;
};
constexpr Zone ZONES[] = {
    {"Eastern", "EST5EDT,M3.2.0,M11.1.0"},
    {"Central", "CST6CDT,M3.2.0,M11.1.0"},
    {"Mountain", "MST7MDT,M3.2.0,M11.1.0"},
    {"Arizona", "MST7"},
    {"Pacific", "PST8PDT,M3.2.0,M11.1.0"},
    {"Alaska", "AKST9AKDT,M3.2.0,M11.1.0"},
    {"Hawaii", "HST10"},
};
constexpr int ZONE_COUNT = sizeof(ZONES) / sizeof(ZONES[0]);

inline void setZone(int i) {
  if (i < 0 || i >= ZONE_COUNT) {
    i = 0;
  }
  setenv("TZ", ZONES[i].rule, 1);
  tzset();
}
inline struct tm localTime(uint32_t utc) {
  time_t t = utc;
  struct tm m;
  localtime_r(&t, &m);
  return m;
}
inline void clockText(uint32_t utc, bool hour24, char *out, size_t n) {
  struct tm m = localTime(utc);
  if (hour24) {
    snprintf(out, n, "%02d:%02d", m.tm_hour, m.tm_min);
    return;
  }
  int h = m.tm_hour % 12;
  snprintf(out, n, "%d:%02d %s", h ? h : 12, m.tm_min, m.tm_hour < 12 ? "AM" : "PM");
}
}  // namespace nomad
