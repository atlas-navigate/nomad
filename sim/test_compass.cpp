// Compass and GPS-setup checks on a PC. A virtual phone with a badly mounted, badly offset, noisy sensor goes through setup, then is held at many angles around the US.
#include <cstdio>
#include <random>
#include "../firmware/core/compass.h"
#include "../firmware/core/ublox.h"
using namespace nomad;
struct M3 { V3 r[3]; V3 operator*(V3 v) const { return {dot(r[0], v), dot(r[1], v), dot(r[2], v)}; } };
static M3 T(const M3 &m) { return {{{m.r[0].x, m.r[1].x, m.r[2].x}, {m.r[0].y, m.r[1].y, m.r[2].y}, {m.r[0].z, m.r[1].z, m.r[2].z}}}; }
static M3 mul(const M3 &a, const M3 &b) { M3 t = T(b); return {{{dot(a.r[0], t.r[0]), dot(a.r[0], t.r[1]), dot(a.r[0], t.r[2])}, {dot(a.r[1], t.r[0]), dot(a.r[1], t.r[1]), dot(a.r[1], t.r[2])}, {dot(a.r[2], t.r[0]), dot(a.r[2], t.r[1]), dot(a.r[2], t.r[2])}}}; }
static M3 rot(int ax, double d) { float c = cos(d * M_PI / 180), s = sin(d * M_PI / 180); if (ax == 0) return {{{1, 0, 0}, {0, c, -s}, {0, s, c}}}; if (ax == 1) return {{{c, 0, s}, {0, 1, 0}, {-s, 0, c}}}; return {{{c, -s, 0}, {s, c, 0}, {0, 0, 1}}}; }
static std::mt19937 rng(11); static std::normal_distribution<float> N01(0, 1);
struct Chip { M3 mount; V3 hard, soft; int sx, sy, sz; };
// World: x east, y north, z up. Phone attitude: heading, pitch (0 flat, 90 upright), roll. Returns world -> phone.
static M3 attitude(double head, double pitch, double roll) { return T(mul(rot(2, -head), mul(rot(0, pitch), rot(1, roll)))); }
static void read(const Chip &c, const M3 &w2p, double lat, double lon, float shake, V3 &a, V3 &m, V3 extra = {}) {
  double D = declination(lat, lon) * M_PI / 180, I = dipAngle(lat, lon) * M_PI / 180; V3 B{float(50 * cos(I) * sin(D)), float(50 * cos(I) * cos(D)), float(-50 * sin(I))}, g{shake * N01(rng), shake * N01(rng), 1 + shake * N01(rng)};
  V3 pa = w2p * g, pm = w2p * B + extra, ca = c.mount * pa, cm = c.mount * pm; a = V3{ca.x + .004f * N01(rng), ca.y + .004f * N01(rng), ca.z + .004f * N01(rng)}; m = {cm.x * c.soft.x * c.sx + c.hard.x + .4f * N01(rng), cm.y * c.soft.y * c.sy + c.hard.y + .4f * N01(rng), cm.z * c.soft.z * c.sz + c.hard.z + .4f * N01(rng)};
}
int main() {
  int bad = 0; auto check = [&](bool ok, const char *t) { printf("%s  %s\n", ok ? "ok  " : "FAIL", t); bad += !ok; };
  // u-blox's own published string for this setting
  const uint8_t want[] = {0xB5, 0x62, 0x06, 0x8A, 0x09, 0, 0, 1, 0, 0, 1, 0, 0x32, 0x10, 1, 0xDE, 0xED}, off[] = {0xB5, 0x62, 0x06, 0x8A, 0x09, 0, 0, 1, 0, 0, 1, 0, 0x32, 0x10, 0, 0xDD, 0xEC}; auto f = gpsUseL5(true), f0 = gpsUseL5(false); check(f.size() == 17 && !memcmp(f.data(), want, 17), "L5-on message equals u-blox's published bytes"); check(f0.size() == 17 && !memcmp(f0.data(), off, 17), "L5-off message equals u-blox's published bytes"); check(gpsMessages().size() == 8 + 4 + 8 * 5, "message list has the right length");
  { // the GPS antenna's gain setting: written once when the receiver is at its factory setting, and never otherwise
    const uint8_t low[] = {0xB5, 0x62, 0x06, 0x8A, 0x09, 0, 1, 4, 0, 0, 0x57, 0, 0xA3, 0x20, 1, 0xB9, 0x2F}; auto l = gpsLowGain(); check(l.size() == 17 && !memcmp(l.data(), low, 17), "low-gain message equals u-blox's published bytes");
    check(gpsReadGain().size() == 16 && gpsRestart().size() == 12, "gain question and restart have the right length");
    auto answer = [](uint8_t mode) { return ubxFrame(0x06, 0x8B, {1, 0, 0, 0, 0x57, 0x00, 0xA3, 0x20, mode}); };
    auto feed = [](GainSetup &g, const std::vector<uint8_t> &v) { int k = 0; for (uint8_t b : v) k += g.feed(b); return k; };
    std::vector<uint8_t> noise; for (char c : std::string("$GNRMC,1*00\r\n")) noise.push_back(c); noise.push_back(0xB5);
    GainSetup g; feed(g, noise); check(feed(g, answer(0)) == 1 && g.mode == 0, "factory setting: change it"); check(feed(g, answer(0)) == 0, "still factory after that: do not reset again"); check(feed(g, answer(1)) == 0 && g.mode == 1, "low gain read back");
    GainSetup h; check(feed(h, answer(1)) == 0 && feed(h, answer(2)) == 0 && h.mode == 2, "already changed: nothing is written"); GainSetup k; auto bad1 = answer(0); bad1[16] ^= 1; check(feed(k, bad1) == 0 && k.mode == -1, "damaged answer is ignored"); }
  {                                                     // satellite systems and movement, byte by byte against the interface description
    auto has = [](const std::vector<uint8_t> &f, uint32_t key, uint8_t v) {
      for (size_t i = 10; i + 5 <= f.size() - 2; i += 5) {
        if ((f[i] | f[i + 1] << 8 | f[i + 2] << 16 | uint32_t(f[i + 3]) << 24) == key) {
          return f[i + 4] == v;
        }
      }
      return false;
    };
    bool good = true;
    for (int on = 0; on < 32; on++) {
      auto f = gpsSystems(on);
      good &= f.size() == 10 + 6 * 5 + 2 && has(f, 0x1031001f, 1) && has(f, 0x10310021, on & 1) && has(f, 0x10310022, on >> 1 & 1) && has(f, 0x10310024, on >> 2 & 1) && has(f, 0x10310026, on >> 3 & 1) && has(f, 0x10310020, on >> 4 & 1);
    }
    check(good, "every mix of satellite systems keeps GPS on");
    check(has(gpsMessages(4), 0x20110021, 4) && has(gpsMessages(), 0x20110021, 0), "how you move is sent, and is \"any way\" by itself");
    GpsSystemsSetup u;
    bool quiet = !u.due(GPS_USUAL, 5000), once = u.due(3, 6000) && !u.due(3, 6100), wait = !u.due(1, 6500) && u.due(1, 7100);
    u.restarted(9000);
    bool noLoop = !u.due(1, 20000);
    u.restarted(700000);
    check(quiet && once && wait && noLoop && u.due(1, 700100), "sent once, never twice within a second, and again only when the receiver really restarted");
  }
  { Nmea n; const char *s = "$GNGST,120000.00,20,,,,0.31,0.42,0.9*"; uint8_t x = 0; for (const char *p = s + 1; *p != '*'; p++) x ^= *p; char b[80]; snprintf(b, 80, "%s%02X\r\n", s, x); for (char *p = b; *p; p++) n.feed(*p); check(fabs(n.fix.accM - 2 * hypot(.31, .42)) < .001, "accuracy read from GST"); }
  int done = 0, runs = 0; double worst = 0, sum = 0, sq = 0; int k = 0, refused = 0; std::uniform_real_distribution<float> U(-1, 1);
  for (int t = 0; t < 200; t++) {
    Chip c{mul(rot(2, 90 * (t % 4)), mul(rot(0, 180 * ((t / 4) % 2)), rot(1, 90 * ((t / 8) % 4)))), {60 * U(rng), 60 * U(rng), 60 * U(rng)}, {1 + .12f * U(rng), 1 + .12f * U(rng), 1 + .12f * U(rng)}, t & 1 ? -1 : 1, t & 2 ? -1 : 1, t & 4 ? -1 : 1}; double la = 25 + 24 * (t % 13) / 12., lo = -124 + 56 * (t % 17) / 16.; Compass q; q.begin(); V3 a, m; runs++;
    auto hold = [&](double p, int n) { for (int i = 0; i < n; i++) { read(c, attitude(40 + 3 * U(rng) * .2, p, 0), la, lo, .004f, a, m); q.feed(a, m); } }; hold(84, 60); hold(3, 80); bool ok = false; double h = 0, p = 0, r = 0; for (int i = 0; i < 3000 && !ok && q.step; i++) { h += 5 + 2 * U(rng); p += 7 + 3 * U(rng); r += 3.1 + 3 * U(rng); read(c, attitude(h, p, r), la, lo, .03f, a, m); ok = q.feed(a, m); } if (!ok) continue; done++;
    for (int i = 0; i < 40; i++) { double H = 180 + 180 * U(rng), P = 10 + 75 * (i % 9) / 8., Q = 12 * U(rng); Compass z = q; for (int j = 0; j < 25; j++) read(c, attitude(H, P, Q), la, lo, .01f, a, m), z.feed(a, m); float g = z.heading(la, lo); if (g < 0) { refused++; continue; } V3 X = T(attitude(H, P, Q)) * V3{1, 0, 0}, F = cross({0, 0, 1}, X); double e = fabs(turnAngle(g, atan2(F.x, F.y) * 180 / M_PI)); worst = std::max(worst, e); sum += e; sq += e * e; k++; }
    if (t < 20) { for (int j = 0; j < 40; j++) read(c, attitude(90, 40, 0), la, lo, .01f, a, m, {0, 0, 60}), q.feed(a, m); if (q.heading(la, lo) >= 0) { printf("magnet not noticed in run %d\n", t); bad++; } }
  }
  char b[160]; snprintf(b, 160, "setup finished in %d of %d random mountings", done, runs); check(done == runs, b); snprintf(b, 160, "%d headings: average error %.1f deg, worst %.1f deg, %d refused", k, sum / k, worst, refused); check(sum / k < 2 && worst < 9 && refused < k / 50, b);
  // choosing between compass and GPS direction
  { Chip c{rot(2, 0), {10, -20, 5}, {1, 1, 1}, 1, 1, 1}; Compass q; q.begin(); V3 a, m; for (int i = 0; i < 60; i++) read(c, attitude(0, 85, 0), 39, -77, .003f, a, m), q.feed(a, m); for (int i = 0; i < 80; i++) read(c, attitude(0, 2, 0), 39, -77, .003f, a, m), q.feed(a, m); double h = 0, p = 0, r = 0; for (int i = 0; i < 3000 && q.step; i++) { h += 5; p += 7.3; r += 3.7; read(c, attitude(h, p, r), 39, -77, .02f, a, m); q.feed(a, m); }
    Facing F; Fix x; x.valid = true; x.lat = 39; x.lon = -77; uint32_t ms = 0; auto run = [&](double head, double kmh, double course, float shake, int s) { for (int i = 0; i < s * 20; i++, ms += 50) { read(c, attitude(head, 40, 0), 39, -77, shake, a, m); q.feed(a, m); x.kmh = kmh; x.course = course; F.update(ms, x, q); } return F.deg; };
    check(fabs(turnAngle(run(70, 0, -1, .01f, 3), 70)) < 5, "standing: compass"); check(fabs(turnAngle(run(200, 50, 120, .02f, 5), 120)) < .1, "driving: GPS direction, whatever way the phone points"); check(fabs(turnAngle(run(200, 0, -1, .01f, 60), 120)) < .1, "stopped at a light: keeps the driving direction"); double w = 0; run(310, 5, 300, .2f, 9); for (int i = 0; i < 200; i++) w = std::max(w, fabs(turnAngle(run(310, 5, 300, .2f, 1), 310))); printf("      walking for 200 s: worst error %.0f deg\n", w); check(w < 15 && !F.driving, "got out and walked: back to the compass"); }
  printf(bad ? "%d FAILED\n" : "all passed\n", bad); return bad != 0;
}
