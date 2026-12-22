// Turns an unpacked route into spoken-style steps, follows it with GPS, and asks for a reroute.
#pragma once
#include <functional>
#include "router.h"
namespace nomad {
enum Turn : uint8_t { T_DEPART, T_STRAIGHT, T_SLIGHT_L, T_LEFT, T_SHARP_L, T_SLIGHT_R, T_RIGHT, T_SHARP_R, T_UTURN, T_RAMP_L, T_RAMP_R, T_MERGE, T_ROUNDABOUT, T_ARRIVE };
struct Step { Turn turn; uint8_t exitNo; double atM; Point at; char road[80]; };                      // atM = metres from the start
struct Fix { bool valid = false; double lat = 0, lon = 0, kmh = 0, course = -1, hdop = 99; int sats = 0; uint32_t utc = 0; float accM = -1; };      // accM: 95% of fixes are this close, in metres; -1 = the GPS doesn't say

class Navigator {
 public:
  Router &R; std::vector<Point> line; std::vector<double> cum; std::vector<uint32_t> etaMs; std::vector<Step> steps; bool active = false, complete = false, arrived = false; uint32_t totalMs = 0, reroutes = 0; double totalM = 0, doneM = 0; size_t seg = 0, nextStep = 0; Point dest{}; char destName[96] = ""; float offM = 0;
  explicit Navigator(Router &r) : R(r) {}
  void stop() { active = false; line.clear(); steps.clear(); }
  bool start(Point from, double course, Point to, const char *name) {
    Snap a, b; bool moving = course >= 0; if (!R.snap(from, course, a) || !R.snap(to, -1, b, 5000)) return false; uint32_t ms = R.route(a, b, moving && a.dist < 30 && fabs(turnAngle(course, a.heading)) < 60); if (ms == NONE) ms = R.route(a, b, false); if (ms == NONE) return false;
    dest = to; if (name != destName) snprintf(destName, sizeof destName, "%s", name); totalMs = ms; line.clear(); cum.clear(); etaMs.clear(); steps.clear(); seg = nextStep = 0; doneM = totalM = 0; msSoFar_ = 0; have_ = false; round_ = -1; roundExits_ = 0; arrived = complete = false; active = true; bad_ = 0; loadMore(60); return true;
  }
  // Unpacking is lazy: the first call returns within a few dozen card reads, the rest is filled in while driving.
  bool loadMore(int roads) {
    Router::Leg l; while (!complete && roads-- > 0) { if (!R.next(l)) { finish(); break; } add(l); } return complete;
  }
  // Feed every GPS fix. Returns true when a new route is needed.
  bool update(const Fix &f) {
    if (!active || !f.valid || line.size() < 2) return false; Point p{int32_t(lround(f.lat * 1e6)), int32_t(lround(f.lon * 1e6))}; double best = 1e9, bestDone = doneM; size_t bs = seg; double cl = cos(p.lat * 1e-6 * M_PI / 180);
    for (size_t i = seg > 3 ? seg - 3 : 0; i + 1 < line.size() && cum[i] < doneM + 600; i++) { double ax = (line[i].lon - p.lon) * cl, ay = line[i].lat - p.lat, bx = (line[i + 1].lon - p.lon) * cl, by = line[i + 1].lat - p.lat, dx = bx - ax, dy = by - ay, L = dx * dx + dy * dy, t = L > 0 ? std::clamp(-(ax * dx + ay * dy) / L, 0.0, 1.0) : 0, d = hypot(ax + t * dx, ay + t * dy) * .1113195; double penal = 0; if (f.kmh > 8 && f.course >= 0 && L > 0) penal = std::max(0.0, fabs(turnAngle(f.course, bearing(line[i], line[i + 1]))) - 60) * .4; if (d + penal < best - .01) best = d + penal, bs = i, bestDone = cum[i] + t * (cum[i + 1] - cum[i]), offM = d; }
    // A precise GPS notices a wrong street sooner. 25 m still allows for wide roads and map error.
    double tol = f.accM > 0 ? std::clamp(22 + 2.0 * f.accM, 25.0, 60.0) : std::max(35.0, 12 * std::min(f.hdop, 5.0)); if (best > tol) { if (++bad_ >= 4) { bad_ = 0; reroutes++; return true; } return false; } bad_ = 0; seg = bs; doneM = std::max(doneM - 30, bestDone);
    while (nextStep < steps.size() && steps[nextStep].atM < doneM + 5 && nextStep + 1 < steps.size()) nextStep++; if (complete && totalM - doneM < 25) arrived = true; return false;
  }
  double toNextM() const { return nextStep < steps.size() ? std::max(0.0, steps[nextStep].atM - doneM) : 0; }
  uint32_t remainingMs() const { return etaMs.empty() || seg >= etaMs.size() ? totalMs : totalMs - std::min(totalMs, etaMs[seg]); }
  Point here() const { if (line.size() < 2 || seg + 1 >= line.size()) return line.empty() ? Point{} : line.back(); double L = cum[seg + 1] - cum[seg], t = L > 0 ? std::clamp((doneM - cum[seg]) / L, 0.0, 1.0) : 0; return {int32_t(line[seg].lat + t * (line[seg + 1].lat - line[seg].lat)), int32_t(line[seg].lon + t * (line[seg + 1].lon - line[seg].lon))}; }
  double headingHere() const { return seg + 1 < line.size() ? bearing(line[seg], line[seg + 1]) : 0; }
 private:
  Road prev_{}; double prevEnd_ = 0; bool have_ = false; char prevName_[80] = ""; int round_ = -1, roundExits_ = 0, bad_ = 0; double msSoFar_ = 0; std::vector<Point> g_;
  static double tailBearing(const std::vector<Point> &g, bool end) { double want = 25, d = 0; if (end) { size_t i = g.size() - 1; while (i > 0 && d < want) d += distM(g[i - 1], g[i]), i--; return bearing(g[i], g.back()); } size_t i = 0; while (i + 1 < g.size() && d < want) d += distM(g[i], g[i + 1]), i++; return bearing(g[0], g[i]); }
  void add(const Router::Leg &l) {
    Road r = R.road(l.road); R.geometry(r, g_); char nm[80]; R.name(r.name, nm, sizeof nm); double inB = tailBearing(g_, false), outB = tailBearing(g_, true);
    if (!have_) { Step s{T_DEPART, 0, 0, g_[0], ""}; snprintf(s.road, 80, "%s", nm); steps.push_back(s); }
    else {
      double a = turnAngle(prevEnd_, inB), m = fabs(a); bool same = !strcmp(nm, prevName_) && nm[0], ramp = (r.flags & F_LINK) && !(prev_.flags & F_LINK), offRamp = !(r.flags & F_LINK) && (prev_.flags & F_LINK), choice = prev_.exits > 1 + ((prev_.flags & F_ONEWAY) ? 0 : 1);
      if ((r.flags & F_ROUND) && !(prev_.flags & F_ROUND)) { round_ = steps.size(); roundExits_ = 0; push(T_ROUNDABOUT, nm); }
      if (round_ >= 0 && (r.flags & F_ROUND) && (prev_.flags & F_ROUND) && (prev_.flags & F_EXIT)) roundExits_++;
      if (round_ >= 0 && !(r.flags & F_ROUND)) { steps[round_].exitNo = roundExits_ + 1; snprintf(steps[round_].road, 80, "%s", nm); round_ = -1; }
      else if (!(r.flags & F_ROUND)) {
        Turn t = m > 165 ? T_UTURN : m > 125 ? (a < 0 ? T_SHARP_L : T_SHARP_R) : m > 50 ? (a < 0 ? T_LEFT : T_RIGHT) : m > 22 ? (a < 0 ? T_SLIGHT_L : T_SLIGHT_R) : T_STRAIGHT;
        if (ramp && (prev_.cls <= TRUNK || r.cls <= TRUNK) && m < 60) push(a < 0 ? T_RAMP_L : T_RAMP_R, nm); else if (offRamp && r.cls <= TRUNK && m < 50) push(T_MERGE, nm);
        else if ((r.flags & F_LINK) && (prev_.flags & F_LINK) && choice && nm[0] && !same) push(a < 0 ? T_SLIGHT_L : T_SLIGHT_R, nm); else if (t == T_STRAIGHT) { if (!same && nm[0] && choice && prevName_[0]) push(T_STRAIGHT, nm); } else if (choice && !(same && m < 50)) push(t, nm);
      }
    }
    // Append the driven part of the geometry.
    double tot = 0; for (size_t i = 1; i < g_.size(); i++) tot += distM(g_[i - 1], g_[i]); double a = l.from * tot, b = l.to * tot, d = 0; double ms0 = msSoFar_, msRoad = (l.to - l.from) * r.ms, start = totalM; auto put = [&](Point p) { if (!line.empty()) { double s = distM(line.back(), p); if (s < .3 && line.size() > 1) return; totalM += s; } line.push_back(p); cum.push_back(totalM); etaMs.push_back(uint32_t(ms0 + (b > a ? std::min(1.0, (totalM - start) / (b - a)) : 0) * msRoad)); };
    for (size_t i = 1; i < g_.size(); i++) { double L = distM(g_[i - 1], g_[i]); if (d + L >= a && d <= b) { auto at = [&](double x) { double t = L > 0 ? std::clamp((x - d) / L, 0.0, 1.0) : 0; return Point{int32_t(g_[i - 1].lat + t * (g_[i].lat - g_[i - 1].lat)), int32_t(g_[i - 1].lon + t * (g_[i].lon - g_[i - 1].lon))}; }; if (a > d || line.empty()) put(at(std::max(a, d))); put(at(std::min(b, d + L))); } d += L; }
    msSoFar_ += msRoad; prev_ = r; prevEnd_ = outB; have_ = true; snprintf(prevName_, 80, "%s", nm);
  }
  void push(Turn t, const char *nm) { Step s{t, 0, totalM, line.empty() ? Point{} : line.back(), ""}; snprintf(s.road, 80, "%s", nm); steps.push_back(s); }
  void finish() { complete = true; Step s{T_ARRIVE, 0, totalM, line.empty() ? dest : line.back(), ""}; snprintf(s.road, 80, "%s", destName); steps.push_back(s); if (steps.size() > 1 && nextStep == 0) nextStep = 1; }
};

inline void stepText(const Step &s, char *o, size_t n) {
  static const char *T[] = {"Head out on", "Continue on", "Keep left on", "Turn left on", "Sharp left on", "Keep right on", "Turn right on", "Sharp right on", "Make a U-turn on", "Take the ramp left", "Take the ramp right", "Merge onto", "Roundabout", "Arrive at"};
  if (s.turn == T_ROUNDABOUT) snprintf(o, n, "Roundabout: exit %d%s%s", s.exitNo, s.road[0] ? " to " : "", s.road);
  else if (s.turn == T_RAMP_L || s.turn == T_RAMP_R) snprintf(o, n, "%s%s%s", T[s.turn], s.road[0] ? ": " : "", s.road);
  else if (!s.road[0]) { snprintf(o, n, "%s", T[s.turn]); size_t k = strlen(o); if (k > 3 && !strcmp(o + k - 3, " on")) o[k - 3] = 0; } else snprintf(o, n, "%s %s", T[s.turn], s.road);
}
inline void distText(double m, char *o, size_t n) { double ft = m * 3.28084, mi = m / 1609.344; if (ft < 950) snprintf(o, n, "%d ft", std::max(0, int(ft / 50 + .5) * 50)); else if (mi < 10) snprintf(o, n, "%.1f mi", mi); else snprintf(o, n, "%d mi", int(mi + .5)); }

// NMEA 0183 (RMC + GGA, and GST for accuracy) from any GPS module. Checksums are required.
class Nmea {
 public:
  Fix fix; uint32_t sentences = 0, badSum = 0, gst = 0;
  bool feed(char c) { if (c == '$') { n_ = 0; } if (n_ < sizeof b_ - 1) b_[n_++] = c; if (c != '\n') return false; b_[n_] = 0; bool r = parse(); n_ = 0; return r; }
 private:
  char b_[100]; size_t n_ = 0;
  static double deg(const char *s, const char *h) { double v = atof(s); int d = int(v / 100); v = d + (v - d * 100) / 60; return *h == 'S' || *h == 'W' ? -v : v; }
  bool parse() {
    char *star = strchr(b_, '*'); if (b_[0] != '$' || !star) return false; uint8_t x = 0; for (char *p = b_ + 1; p < star; p++) x ^= *p; if (x != strtoul(star + 1, nullptr, 16)) { badSum++; return false; } *star = 0; sentences++; const char *f[24]; int k = 0; for (char *p = b_; k < 24;) { f[k++] = p; p = strchr(p, ','); if (!p) break; *p++ = 0; } if (strlen(f[0]) < 6) return false; const char *t = f[0] + 3;
    if (!strcmp(t, "GGA") && k > 8) { fix.sats = atoi(f[7]); fix.hdop = *f[8] ? atof(f[8]) : 99; return false; }
    if (!strcmp(t, "GST") && k > 7) { gst++; double a = atof(f[6]), b = atof(f[7]); fix.accM = *f[6] && *f[7] && (a > 0 || b > 0) ? float(2 * sqrt(a * a + b * b)) : -1; return false; }        // twice the RMS distance covers about 95%
    if (!strcmp(t, "RMC") && k > 9) { fix.valid = *f[2] == 'A'; if (fix.valid) { fix.lat = deg(f[3], f[4]); fix.lon = deg(f[5], f[6]); fix.kmh = atof(f[7]) * 1.852; fix.course = *f[8] && fix.kmh > 4 ? atof(f[8]) : -1; int h, m, s, D, M, Y; if (sscanf(f[1], "%2d%2d%2d", &h, &m, &s) == 3 && sscanf(f[9], "%2d%2d%2d", &D, &M, &Y) == 3) { Y += 2000; int a = (14 - M) / 12, y = Y + 4800 - a, mm = M + 12 * a - 3; long jd = D + (153 * mm + 2) / 5 + 365L * y + y / 4 - y / 100 + y / 400 - 32045; fix.utc = uint32_t((jd - 2440588) * 86400 + h * 3600 + m * 60 + s); } } return true; } return false;
  }
};
}  // namespace nomad
