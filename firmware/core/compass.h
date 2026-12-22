// Compass for a phone held at any angle: calibration, tilt compensation, disturbance checks, and the choice between compass and GPS direction.
// Phone axes, seen from the front: x = right, y = toward the top edge, z = out of the screen.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include "guide.h"
#include "magnetic.h"
namespace nomad {
struct V3 { float x = 0, y = 0, z = 0; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float norm(V3 a) { return sqrtf(dot(a, a)); }
inline V3 unit(V3 a) { float n = norm(a); return n > 0 ? a * (1 / n) : a; }
inline double wrap360(double d) { d = fmod(d, 360); return d < 0 ? d + 360 : d; }

class Compass {
 public:
  // Everything learned in setup. Saved to flash as it is.
  struct Cal { uint32_t magic = 0; V3 right, top, out; V3 hard; V3 soft{1, 1, 1}; int8_t sx = 1, sy = 1, sz = 1, pad = 0; float field = 0; } cal;
  static constexpr uint32_t MAGIC = 0x434D5031; enum Step : uint8_t { OFF, STAND, FLAT, TURN } step = OFF; bool failed = false;
  bool ready() const { return cal.magic == MAGIC; }
  bool load(const void *p, size_t n) { if (n != sizeof cal) return false; Cal c; memcpy(&c, p, n); if (c.magic != MAGIC) return false; cal = c; return true; }
  // ---- setup: stand the phone up, lay it on its back, then turn it every way. The first two steps mean it doesn't matter which way round the board was glued.
  void begin() { step = STAND; failed = false; still_ = 0; have_ = false; }
  void cancel() { step = OFF; }
  int progress() const { return step == TURN ? std::min(99, seen() * 100 / NEED) : 0; }
  // Feed raw chip readings (any units, any mounting) 20 times a second. Returns true when setup has just finished.
  bool feed(V3 a, V3 m) {
    float slow = have_ && walking() ? .05f : .2f; accel_ = have_ ? accel_ * (1 - slow) + a * slow : a; mag_ = have_ ? mag_ * .8f + m * .2f : m; float g = norm(a); jolt_ = have_ ? jolt_ * .95f + (g - gAvg_) * (g - gAvg_) * .05f : 0; gAvg_ = have_ ? gAvg_ * .97f + g * .03f : g; float move = norm(a - last_); last_ = a; have_ = true;
    if (step == STAND || step == FLAT) {
      still_ = move < .06f * gAvg_ ? still_ + 1 : 0; if (still_ < 30) return false; V3 up = unit(accel_);
      if (step == STAND) { stand_ = up; step = FLAT; still_ = 0; return false; } if (fabsf(dot(up, stand_)) > .5f) return false;                        // still upright: wait for it to be laid down
      cal.out = up; cal.right = unit(cross(stand_, up)); cal.top = cross(up, cal.right); memset(seen_, 0, sizeof seen_); memset(N_, 0, sizeof N_); memset(R_, 0, sizeof R_); n_ = 0; kept_ = 0; ref_ = m; step = TURN; return false;
    }
    if (step == TURN) { sample(a, m); if (seen() >= NEED && n_ >= 200) { if (solve()) { step = OFF; return true; } failed = true; step = OFF; } }
    return false;
  }
  // Direction the user faces, true north = 0, or -1 when it can't be trusted. Works flat, upright and anything between.
  float heading(double lat, double lon) {
    why = nullptr; if (!ready()) { why = "Not set up"; return -1; } if (!have_) { why = "Not found"; return -1; } V3 up = unit(toPhone(accel_)), m = fixed(mag_); float f = norm(m); if (f < .75f || f > 1.3f) { why = "Metal or magnet nearby"; return -1; }
    float dip = asinf(std::clamp(-dot(unit(m), up), -1.f, 1.f)) * 57.29578f; if (fabsf(dip - dipAngle(lat, lon)) > 18) { why = "Metal or magnet nearby"; return -1; }
    V3 east = cross(m, up), north = cross(up, east), fwd = cross(up, {1, 0, 0}); if (norm(fwd) < .3f) { why = "Hold it upright"; return -1; }                        // turned on its side
    return float(wrap360(atan2f(dot(fwd, unit(east)), dot(fwd, unit(north))) * 57.29578f + declination(lat, lon)));
  }
  bool walking() const { return have_ && sqrtf(jolt_) > .07f * gAvg_; }                                                                                          // steps shake the phone far more than a car does
  const char *why = nullptr;

 private:
  static constexpr int NEED = 26, CAP = 400; V3 accel_, mag_, last_, stand_, ref_; bool have_ = false; int still_ = 0; float jolt_ = 0, gAvg_ = 0; uint8_t seen_[32]; double N_[6][6], R_[6]; int n_ = 0; V3 ka_[CAP], km_[CAP]; int kept_ = 0;
  int seen() const { int k = 0; for (uint8_t s : seen_) k += s > 2; return k; }
  V3 toPhone(V3 v) const { return {dot(v, cal.right), dot(v, cal.top), dot(v, cal.out)}; }
  V3 chipMag(V3 m) const { V3 d = m - cal.hard; return {d.x * cal.soft.x * cal.sx, d.y * cal.soft.y * cal.sy, d.z * cal.soft.z * cal.sz}; }
  V3 fixed(V3 m) const { return toPhone(chipMag(m)); }                                                                                                          // 1.0 = the field strength seen in setup
  static int bin(V3 u) { static V3 d[32]; static bool made = false; if (!made) { for (int i = 0; i < 32; i++) { float z = 1 - (2 * i + 1) / 32.f, r = sqrtf(1 - z * z), t = i * 2.3999632f; d[i] = {r * cosf(t), r * sinf(t), z}; } made = true; } int b = 0; float best = -2; for (int i = 0; i < 32; i++) { float c = dot(u, d[i]); if (c > best) best = c, b = i; } return b; }
  void sample(V3 a, V3 m) {
    // Coverage is counted on gravity, which is known before the magnetic offset is. Fit x^2 + b*y^2 + c*z^2 + d*x + e*y + f*z = g.
    if (n_ < 60000) seen_[bin(unit(a))] = std::min(250, seen_[bin(unit(a))] + 1); float k = 1 / std::max(1e-6f, norm(ref_)); double x = m.x * k, y = m.y * k, z = m.z * k, v[6] = {y * y, z * z, x, y, z, 1}, t = -x * x; for (int i = 0; i < 6; i++) { R_[i] += v[i] * t; for (int j = 0; j < 6; j++) N_[i][j] += v[i] * v[j]; } n_++;
    if (kept_ < CAP) { ka_[kept_] = a; km_[kept_] = m; kept_++; } else { int i = (n_ * 7919) % CAP; ka_[i] = a; km_[i] = m; }
  }
  bool solve() {
    double A[6][7]; for (int i = 0; i < 6; i++) { for (int j = 0; j < 6; j++) A[i][j] = N_[i][j]; A[i][6] = R_[i]; }
    for (int i = 0; i < 6; i++) { int p = i; for (int r = i + 1; r < 6; r++) if (fabs(A[r][i]) > fabs(A[p][i])) p = r; if (fabs(A[p][i]) < 1e-9) return false; for (int j = 0; j < 7; j++) std::swap(A[i][j], A[p][j]); for (int r = 0; r < 6; r++) if (r != i) { double q = A[r][i] / A[i][i]; for (int j = i; j < 7; j++) A[r][j] -= q * A[i][j]; } }
    double b = A[0][6] / A[0][0], c = A[1][6] / A[1][1], d = A[2][6] / A[2][2], e = A[3][6] / A[3][3], f = A[4][6] / A[4][4], h = A[5][6] / A[5][5]; if (b < .4 || b > 2.5 || c < .4 || c > 2.5) return false; double cx = -d / 2, cy = -e / (2 * b), cz = -f / (2 * c), r2 = cx * cx + b * cy * cy + c * cz * cz - h; if (r2 <= 0) return false;
    float k = norm(ref_); double r = sqrt(r2); cal.hard = {float(cx * k), float(cy * k), float(cz * k)}; cal.soft = {float(1 / (r * k)), float(sqrt(b) / (r * k)), float(sqrt(c) / (r * k))}; cal.field = float(r * k);
    // The magnetic chip's axes may point the other way from the motion chip's. The right signs keep the angle between field and gravity constant, and put the field below level (true everywhere in the US).
    float best = 1e9; int bs = 0; for (int s = 0; s < 8; s++) { cal.sx = s & 1 ? -1 : 1; cal.sy = s & 2 ? -1 : 1; cal.sz = s & 4 ? -1 : 1; double q = 0, q2 = 0; for (int i = 0; i < kept_; i++) { double t = dot(unit(chipMag(km_[i])), unit(ka_[i])); q += t; q2 += t * t; } q /= kept_; q2 = q2 / kept_ - q * q; if (q < 0 && q2 < best) best = float(q2), bs = s; }
    cal.sx = bs & 1 ? -1 : 1; cal.sy = bs & 2 ? -1 : 1; cal.sz = bs & 4 ? -1 : 1; double err = 0; for (int i = 0; i < kept_; i++) { double t = norm(chipMag(km_[i])) - 1; err += t * t; } if (sqrt(err / kept_) > .08 || sqrtf(best) > .22f) return false; cal.magic = MAGIC; return true;
  }
};

// Which way to point the arrow. Driving: GPS direction, because a car's steel bends the compass. On foot: the compass, because GPS direction is meaningless when standing.
class Facing {
 public:
  bool driving = false; float deg = -1;
  float update(uint32_t ms, const Fix &f, Compass &c) {
    if (f.valid && f.kmh > 15) driving = true, stopped_ = ms; if (driving && f.kmh > 3) stopped_ = ms;
    if (driving && f.kmh < 9 && c.walking()) { if (!walk_) walk_ = ms | 1; if (ms - walk_ > 5000) driving = false; } else walk_ = 0; if (driving && ms - stopped_ > 300000) driving = false;
    if (driving) { if (f.valid && f.course >= 0) deg = float(f.course); return deg; }
    float h = c.heading(f.lat, f.lon); if (h >= 0) deg = h; else deg = f.valid && f.course >= 0 ? float(f.course) : -1; return deg;
  }
 private: uint32_t stopped_ = 0, walk_ = 0;
};
}  // namespace nomad
