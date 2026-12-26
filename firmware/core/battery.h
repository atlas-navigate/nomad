// How full the battery is and how long it lasts, from its voltage alone: NOMAD can't measure current or see the charger.
// The charge is counted down from the use, and only gently corrected by the voltage, which hardly changes in the middle of the battery.
// The use is learned from how far the voltage falls: 25 rates are compared, and the ones that would give that fall count most.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
namespace nomad {
// Estimates, to be corrected on the board (docs/BRINGUP.md). The filter learns the real use from here.
constexpr float USE_OFF_MA = 130;                       // screen off
constexpr float USE_ON_MA = 230;                        // screen on, without its light
constexpr float USE_LIGHT_MA = 150;                     // the screen's light at 100%
constexpr float USE_ATLAS_MA = 90;                      // more while ATLAS is open
constexpr float BATTERY_OHM = .15f;                     // battery, its protection and the plug: how far the voltage dips under load
constexpr int BATTERY_EMPTY_MV = 3350;
constexpr int BATTERY_MAX_MV = 4400;                    // no ordinary LiPo cell is ever above 4.2 V. The rest is for an inexact reading

struct Load {
  bool screen = true, atlas = false;
  int brightness = 80;
  int kind() const { return !screen ? 0 : atlas ? 2 : 1; }
  float mA() const { return !screen ? USE_OFF_MA : USE_ON_MA + USE_LIGHT_MA * brightness / 100 + (atlas ? USE_ATLAS_MA : 0); }
};
struct BatterySave {                                    // kept over a restart
  uint32_t version = 1;
  float fit[3][25] = {};                                // how well each rate of use fits, for screen off, on, and ATLAS open
  float seconds = 0;                                    // seconds measured so far
  int32_t percent = -1;
};

class Battery {
 public:
  BatterySave save;
  int capacity = 4000;
  bool present = false, charging = false, empty = false;
  int percent = 0;                                      // what is shown

  // Resting voltage of an ordinary LiPo cell at this charge, 0 to 1. A smooth line through CURVE.
  static float volts(float charge) {
    float x = std::clamp(charge, 0.f, 1.f) * 20;
    int i = std::min(int(x), 19);
    float t = x - i, a = CURVE[i], b = CURVE[i + 1], sa = tilt(i), sb = tilt(i + 1);
    return a + t * (sa + t * (3 * (b - a) - 2 * sa - sb + t * (sa + sb - 2 * (b - a))));
  }
  static float charge(float mv) {
    float lo = 0, hi = 1;
    for (int i = 0; i < 14; i++) {
      float mid = (lo + hi) / 2;
      (volts(mid) < mv ? lo : hi) = mid;
    }
    return (lo + hi) / 2;
  }
  void setCapacity(int mAh) {                           // what was learned is really a share of the battery per hour
    if (mAh == capacity) {
      return;
    }
    int move = int(std::lround(std::log(float(mAh) / capacity) / STEP));
    for (auto &fit : save.fit) {
      float old[N];
      std::copy(fit, fit + N, old);
      for (int i = 0; i < N; i++) {
        fit[i] = old[std::clamp(i - move, 0, N - 1)];
      }
    }
    capacity = mAh;
  }
  // One reading, about every 5 seconds.
  void sample(int mv, const Load &load, uint32_t ms) {
    float dt = last_ ? std::min((ms - last_) / 1000.f, 60.f) : 0;
    last_ = ms ? ms : 1;
    if (mv < 2500 || mv > BATTERY_MAX_MV || std::abs(mv - before_) > 400) {                       // nothing there, or a loose or empty socket
      before_ = mv;
      steady_ = 0;
      if (++nonsense_ >= 2) {
        present = charging = empty = false;
        started_ = 0;
      }
      return;
    }
    before_ = mv;
    if (++steady_ < 3) {
      return;
    }
    nonsense_ = 0;
    const int k = load.kind();
    const float mA = load.mA();
    float rest = mv + mA * BATTERY_OHM;           // as if nothing were switched on. Not the learned use: this must not move by itself
    if (k != kind_ || std::fabs(mA - mA_) > 20) {
      if (kind_ >= 0) {
        keep(kind_);
      }
      kind_ = k;
      look_ = looks_ = 0;
      settle_ = 60;                                     // a battery needs a moment after a change
      skew_ = 0;
      marks_ = 0;
    }
    mA_ = mA;
    if (started_ < 4) {                                 // the first few readings: just the average
      first_ = started_ ? first_ + rest : rest;
      if (++started_ == 4) {
        begin(first_ / 4);
      }
      return;
    }
    settle_ = std::max(0.f, settle_ - dt);
    for (int i = 0; i < 3; i++) {
      share_[i] += ((i == k) - share_[i]) * std::min(1.f, dt / 600);
    }
    usual_[k] = mA;
    trend(rest, dt);
    if (charging) {
      chargeUp(rest, dt);
    } else {
      use(mv, k, mA, dt);
    }
    show(dt);
    low_ = mv < BATTERY_EMPTY_MV && !charging ? low_ + dt : 0;
    empty = low_ >= 30 || (!charging && percent <= 0);
  }
  bool known() const { return present && !charging && (save.seconds >= 600 || (save.seconds > 0 && ran_ >= 60 && restored_)); }
  float hoursLeft() const { 
    float mA = 1;
    for (int i = 0; i < 3; i++) {
      mA += share_[i] * usual_[i] * learned(i);
    }
    return at_ * capacity / mA;
  }
  // For the screen. Never a time while charging.
  std::string left() const {
    if (!present) {
      return "No battery";
    }
    if (charging) {
      return "Charging";
    }
    if (!known()) {
      return "Working it out";
    }
    int min = int(hoursLeft() * 60);
    int step = min >= 240 ? 60 : min >= 120 ? 30 : min >= 60 ? 15 : 5;
    min = std::max(5, (min + step / 2) / step * step);
    char b[32];
    if (min < 60) {
      snprintf(b, 32, "About %d min left", min);
    } else if (min % 60) {
      snprintf(b, 32, "About %d h %d min left", min / 60, min % 60);
    } else {
      snprintf(b, 32, "About %d h left", min / 60);
    }
    return b;
  }
  void restore(const BatterySave &s) {
    bool good = s.version == 1 && s.seconds >= 0 && s.percent >= -1 && s.percent <= 100;
    for (int i = 0; i < 3; i++) {
      for (float f : s.fit[i]) {
        good = good && f <= 0 && f > -1e6f;
      }
    }
    if (good) {
      save = s;
      restored_ = true;
    }
  }

 private:
  static float tilt(int i) {                            // the slope at a point of the curve, never so steep that the line would turn back
    if (i == 0 || i == 20) {
      return i ? CURVE[20] - CURVE[19] : CURVE[1] - CURVE[0];
    }
    float a = CURVE[i] - CURVE[i - 1], b = CURVE[i + 1] - CURVE[i];
    return 2 * a * b / (a + b);
  }
  static constexpr float CURVE[21] = {3270, 3610, 3690, 3710, 3730, 3750, 3770, 3790, 3800, 3820, 3840, 3850, 3870, 3910, 3950, 3980, 4020, 4080, 4110, 4150, 4200};     // every 5%
  static constexpr int N = 25;
  static constexpr float STEP = .0764f;                 // from 0.4 to 2.5 times the estimate
  static float rate(int i) { return std::exp((i - N / 2) * STEP); }
  float at_ = 0, doubt_ = 0;                            // the charge, and how unsure it is (squared)
  float used_ = 0, from_ = 0, reads_ = 0, sq_ = 0, sv_ = 0, sqq_ = 0, sqv_ = 0, look_ = 0;               // the fall being measured now
  float share_[3] = {}, usual_[3] = {USE_OFF_MA, USE_ON_MA + USE_LIGHT_MA * .8f, USE_ON_MA + USE_LIGHT_MA * .8f + USE_ATLAS_MA};
  float first_ = 0, mA_ = 0, settle_ = 0, skew_ = 0, low_ = 0, step_ = 0, ran_ = 0, level_ = 0;
  float mark_[11] = {}, markSum_ = 0, markFor_ = 0;
  int looks_ = 0, kind_ = -1, started_ = 0, nonsense_ = 0, steady_ = 0, marks_ = 0, before_ = 0;
  uint32_t last_ = 0;
  bool restored_ = false;

  static constexpr float SPREAD = .25f;                  // how far off the estimates above may be
  float weight(int k, int i) const {
    float away = (i - N / 2) * STEP / SPREAD, fit = save.fit[k][i];
    if (k == kind_ && reads_ >= 120) {                  // ten minutes: the fall so far counts too
      fit += falls(i);
    }
    return std::exp(fit - away * away / 2);
  }
  float learned(int k) const {
    float sum = 0, all = 0;
    for (int i = 0; i < N; i++) {
      float w = weight(k, i);
      sum += w * (i - N / 2) * STEP;
      all += w;
    }
    return all > 1e-20f ? std::exp(sum / all) : 1;
  }
  // How well this rate explains the fall measured now. 0 is perfect.
  float falls(int i) const {
    float mean = sq_ / reads_, spread = sqq_ - mean * sq_;
    float fell = -(sqv_ - mean * sv_) / std::max(spread, 1e-12f) * used_;               // a straight line through all readings
    float should = volts(from_) - volts(from_ - rate(i) * used_);
    float sigma2 = 2 * 2 + .15f * .15f * should * should;                               // noise, and what the curve gets wrong
    return -2 * std::log(1 + (fell - should) * (fell - should) / sigma2 / 3) - std::log(sigma2) / 2;          // gently, so one odd fall never decides
  }
  void keep(int k) {                                    // this fall is finished: remember what it said
    if (reads_ >= 120) {
      float best = -1e9f;
      for (int i = 0; i < N; i++) {
        save.fit[k][i] = save.fit[k][i] * .98f + falls(i);                              // slowly forgets, as use changes over the weeks
        best = std::max(best, save.fit[k][i]);
      }
      for (float &f : save.fit[k]) {
        f -= best;
      }
    }
    reads_ = sq_ = sv_ = sqq_ = sqv_ = used_ = 0;
  }
  void begin(float rest) {
    present = true;
    at_ = charge(rest);
    doubt_ = .0016f;
    level_ = rest;
    share_[kind_] = 1;
    percent = int(at_ * 100 + .5f);
    if (save.percent >= 0 && std::abs(save.percent - percent) <= 12) {                  // a restart doesn't move the number
      percent = save.percent;
      at_ = percent / 100.f;
    }
  }
  void use(float mv, int k, float mA, float dt) {
    const float a = mA * dt / 3600 / capacity, u = learned(k), slope = std::max(100.f, (volts(at_ + .02f) - volts(at_ - .02f)) / .04f);
    at_ = std::max(0.f, at_ - u * a);
    ran_ += dt;
    if (settle_ > 0) {
      return;
    }
    save.seconds += dt;
    if (!reads_) {
      from_ = at_;
    }
    used_ += a;
    reads_++;
    sq_ += used_;
    sv_ += mv - 3700;
    sqq_ += used_ * used_;
    sqv_ += used_ * (mv - 3700);
    look_ += mv + u * mA * BATTERY_OHM - volts(at_);
    if (++looks_ == 120) {                              // every ten minutes, a small step towards what the voltage says
      float gain = slope * doubt_ / (slope * slope * doubt_ + 20 * 20);
      at_ = std::clamp(at_ + gain * look_ / looks_, 0.f, 1.f);
      doubt_ = doubt_ * (1 - gain * slope) + (.2f * 120 * a) * (.2f * 120 * a);
      look_ = looks_ = 0;
    }
    if (used_ * u > .06f) {
      keep(k);
    }
  }

  // Plugged in or not: a clear step in the voltage, or a slow rise over ten minutes.
  void trend(float rest, float dt) {
    if (settle_ > 0) {
      level_ = rest;
      return;
    }
    float step = rest - level_;
    bool off = charging ? step < -35 : step > 45;
    skew_ = off ? skew_ + dt : 0;
    if (skew_ >= 14) {
      plug(!charging, rest);
      return;
    }
    if (!off) {
      level_ += (rest - level_) * std::min(1.f, dt / 60);
    }
    markSum_ += rest * dt;
    markFor_ += dt;
    if (markFor_ < 60) {
      return;
    }
    std::copy_backward(mark_, mark_ + 10, mark_ + 11);
    mark_[0] = markSum_ / markFor_;
    markSum_ = markFor_ = 0;
    if (++marks_ < 11) {
      return;
    }
    marks_ = 11;
    float rise = (mark_[0] + mark_[1] - mark_[9] - mark_[10]) / 2;
    if (!charging && rise > 16) {
      plug(true, rest);
    } else if (charging && rise < -12) {
      plug(false, rest);
    }
  }
  void plug(bool on, float rest) {
    keep(kind_);
    look_ = looks_ = 0;
    charging = on;
    skew_ = 0;
    marks_ = 0;
    markSum_ = markFor_ = 0;
    level_ = rest;
    if (!on) {
      at_ = charge(rest);
      doubt_ = .0016f;
      settle_ = 60;
    }
  }
  void chargeUp(float rest, float dt) {                 // while charging, the voltage reads high
    float c = charge(rest - 60);
    at_ += (c - at_) * std::min(1.f, dt / 120);
    if (rest > 4180) {
      at_ = std::min(1.f, at_ + dt / 3600);
    }
  }
  // One percent at a time, and never up unless it charges.
  void show(float dt) {
    step_ += dt;
    int want = int(at_ * 100 + .5f);
    if (step_ < 20 || want == percent || (want > percent && !charging) || (want < percent && charging)) {
      return;
    }
    percent += want > percent ? 1 : -1;
    step_ = 0;
    save.percent = percent;
  }
};
constexpr float Battery::CURVE[21];
}  // namespace nomad
