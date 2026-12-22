// Local time for the United States. The rules are the C library's own time zone rules, so daylight saving time is right on both change days.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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

// The best time NOMAD has: from the GPS, else from ATLAS, else from the internet. There is no clock battery, so it starts with none.
enum TimeFrom : uint8_t { NO_TIME, INTERNET_TIME, ATLAS_TIME, GPS_TIME };
class Clock {
 public:
  void set(TimeFrom from, uint32_t utc, uint32_t ms) {
    if (utc < 1767225600u || utc > 4102444800u) {
      return;                                           // before 2026 or after 2099: nonsense
    }
    // A worse source may only step in when the better one has been quiet for an hour.
    if (from < from_ && ms - setMs_ < 3600000u) {
      return;
    }
    from_ = from;
    base_ = utc;
    baseMs_ = ms;
    setMs_ = ms;
  }
  uint32_t now(uint32_t ms) {
    if (from_ == NO_TIME) {
      return 0;
    }
    uint32_t passed = (ms - baseMs_) / 1000;
    base_ += passed;                                    // moved along each time, so the running milliseconds may start again at 0
    baseMs_ += passed * 1000;
    return base_;
  }
  TimeFrom from() const { return from_; }

 private:
  TimeFrom from_ = NO_TIME;
  uint32_t base_ = 0, baseMs_ = 0, setMs_ = 0;
};

// "Tue, 22 Dec 2026 13:17:16 GMT", as every web server sends it. 0 if it isn't one.
inline uint32_t httpDate(const char *s) {
  static const char MONTHS[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  int d, y, hh, mm, ss;
  char mon[4] = "";
  if (sscanf(s, "%*3s, %d %3s %d %d:%d:%d GMT", &d, mon, &y, &hh, &mm, &ss) != 6 || strlen(mon) != 3) {
    return 0;
  }
  const char *at = strstr(MONTHS, mon);
  if (!at || (at - MONTHS) % 3 || y < 2026 || y > 2099 || d < 1 || d > 31 || hh > 23 || mm > 59 || ss > 60) {
    return 0;
  }
  int m = (at - MONTHS) / 3 + 1;
  int yy = m <= 2 ? y - 1 : y;                          // days since 1970, counting years from March
  int era = yy / 400, yoe = yy - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int64_t days = era * 146097LL + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
  return uint32_t(days * 86400 + hh * 3600 + mm * 60 + ss);
}
}  // namespace nomad
