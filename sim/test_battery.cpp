// The battery estimate against pretend batteries that differ from its own curve, with noise, load changes and charging.
#include <algorithm>
#include <cmath>
#include <functional>
#include <random>
#include <vector>
#include "../firmware/core/battery.h"
#include "check.h"
using namespace nomad;
static std::mt19937 rnd(3);
static float gauss(float s) { return std::normal_distribution<float>(0, s)(rnd); }

constexpr float NOISE = 15 / 4.47f;                     // each reading is the average of 20, and one alone is about 15 mV off
// A cell with its own size, resistance, curve error and use. The gauge knows none of these.
struct Cell {
  float at = .8f, mAh = 4000, ohm = .15f, use = 1, bend = 0, shift = 0, charger = 0, slow = 0;
  float mA(const Load &l) const { return l.mA() * use; }
  int read(const Load &l, float dt) {
    float amps = mA(l) + (rnd() % 12 == 0 ? 60 : 0) - charger;                          // now and then the radio sends for a second or two
    at = std::clamp(at - amps * dt / 3600 / mAh, 0.f, 1.f);
    slow += (amps * ohm * .3f - slow) * std::min(1.f, dt / 40);                         // part of the dip comes and goes slowly
    float v = Battery::volts(at) + shift + bend * std::sin(at * 9) - amps * ohm * .7f - slow + gauss(NOISE);
    return int(std::min(v, 4210.f));
  }
  float hours(const Load &l) const { return at * mAh / (mA(l) + 10); }
};

int main() {
  // Time left after 30 minutes of steady use. Each run first uses the battery from full in a changing way, down to a
  // starting point, as in real life. How far NOMAD's real use is from the estimates in battery.h matters most, because
  // 30 minutes move the voltage by only 10 to 15 mV:
  //   near:    the estimates were measured on the board (docs/BRINGUP.md), and are within 15%
  //   learned: they are up to 50% wrong, but NOMAD has been through one full discharge
  //   blind:   up to 50% wrong, a new NOMAD, switched on at that charge. Reported only: the voltage alone can't tell.
  int falseCharge = 0;
  enum Case { NEAR, LEARNED, BLIND };
  auto drain = [&](Battery &b, Cell &c, float to, uint32_t &ms) {
    Load l;
    while (!b.empty && c.at > to) {
      if (rnd() % 240 == 0) {                           // a change every 20 minutes or so
        l.screen = rnd() % 2;
        l.atlas = rnd() % 2;
      }
      b.sample(c.read(l, 5), l, ms += 5000);
    }
  };
  auto steady = [&](Case what, std::vector<float> uses, int kind) {
    float worst = 0, total = 0;
    int runs = 0, over = 0;
    for (float use : uses) {
      for (int seed = 0; seed < 24; seed++) {
        Cell c;
        c.use = use;
        c.ohm = .12f + .02f * (seed % 4);
        c.mAh = 3800 + 20 * seed;
        c.bend = seed % 2 ? 3 : -3;
        c.shift = seed % 3 * 6 - 6;
        BatterySave known;
        if (what == LEARNED) {
          Battery b;
          uint32_t ms = 0;
          c.at = 1;
          drain(b, c, 0, ms);
          known = b.save;
          known.percent = -1;
        }
        for (float start : {.92f, .65f, .4f}) {
          Battery b;
          b.restore(known);
          uint32_t ms = 1000;
          c.at = what == BLIND ? start : 1;
          c.slow = 0;
          drain(b, c, start, ms);
          Load l;
          l.screen = kind > 0;
          l.atlas = kind == 2;
          for (int i = 0; i < 30 * 12; i++) {
            b.sample(c.read(l, 5), l, ms += 5000);
          }
          float off = std::fabs(b.hoursLeft() / c.hours(l) - 1);
          falseCharge += b.charging;
          bool miss = !(b.known() && !b.charging && off <= .2f);
          if (miss && what != BLIND && over < 3) {
            printf("      start %.0f%% use %.2f battery %d: said %.1f h, really %.1f h, %d%% vs %.0f%%%s\n", start * 100, use, seed, b.hoursLeft(), c.hours(l), b.percent, c.at * 100, b.charging ? " CHARGING" : "");
          }
          over += miss;
          worst = std::max(worst, off);
          total += off;
          runs++;
        }
      }
    }
    static const char *KIND[] = {"screen off", "screen on", "ATLAS open"}, *CASE[] = {"near", "learned", "blind"};
    printf("      %s, %s: %d runs, average error %.1f%%, worst %.1f%%, %d over 20%%\n", CASE[what], KIND[kind], runs, total / runs * 100, worst * 100, over);
    return over;
  };
  int near = 0, learned = 0;
  for (int kind = 0; kind < 3; kind++) {
    near += steady(NEAR, {.85f, 1.f, 1.15f}, kind);
    learned += steady(LEARNED, {.65f, .8f, 1.25f, 1.5f}, kind);
    steady(BLIND, {.65f, .8f, 1.25f, 1.5f}, kind);
  }
  // Not every run: a voltage this flat sometimes misleads. 95 of 100 is what the test asks for.
  printf("      near: %d of 648 over 20%%, learned: %d of 864 over 20%%\n", near, learned);
  ok(near <= 32, "time left is within 20% after 30 minutes in 95 of 100 runs, with estimates measured on the board");
  ok(learned <= 43, "and with estimates up to 50% wrong, after one full discharge");

  ok(!falseCharge, "none of these runs is taken for charging");

  // From full to empty with the screen going on and off: only ever down, one percent at a time.
  int rises = 0, jumps = 0, wrongCharge = 0, far = 0, early = 0;
  for (int seed = 0; seed < 12; seed++) {
    Cell c;
    c.at = 1;
    c.use = .7f + seed * .06f;
    c.ohm = .1f + .02f * (seed % 5);
    c.bend = seed % 2 ? 4 : -4;
    Battery b;
    Load l;
    uint32_t ms = 0;
    int last = -1;
    while (!b.empty && c.at > 0 && ms < 200 * 3600000u) {
      if (rnd() % 60 == 0) {
        l.screen = rnd() % 2;
        l.atlas = rnd() % 3 == 0;
        l.brightness = 8 + rnd() % 93;
      }
      b.sample(c.read(l, 5), l, ms += 5000);
      if (!b.present) {
        continue;
      }
      if (last >= 0) {
        rises += b.percent > last;
        jumps += b.percent < last - 1;
      }
      last = b.percent;
      wrongCharge += b.charging;
      far = std::max(far, int(std::fabs(b.percent - c.at * 100)));
    }
    early += c.at > .05f;
  }
  printf("      12 full discharges with changing use: furthest from the truth %d points\n", far);
  ok(!rises && !jumps, "the percentage never rises and never jumps while it discharges");
  ok(!wrongCharge, "a load change is never taken for charging");
  ok(far <= 10, "the percentage stays within 10 points");
  ok(!early, "empty is only said when it is nearly empty");

  // Plugged in, and unplugged again.
  int missed = 0, late = 0, falls = 0, stuck = 0;
  for (int seed = 0; seed < 20; seed++) {
    Cell c;
    c.at = .2f + seed * .03f;
    Battery b;
    Load l;
    uint32_t ms = 0;
    auto run = [&](int minutes, std::function<bool()> stop) {
      for (int i = 0; i < minutes * 12; i++) {
        b.sample(c.read(l, 5), l, ms += 5000);
        if (stop()) {
          return i / 12.f;
        }
      }
      return 1e9f;
    };
    run(20, [] { return false; });
    c.charger = seed % 2 ? 1000 : 600;
    float a = run(15, [&] { return b.charging; });
    missed += a > 15;
    late += a > 2;
    int before = b.percent;
    run(40, [&] {
      falls += b.percent < before;
      before = b.percent;
      return !b.charging;
    });
    missed += !b.charging || b.left() != "Charging";
    c.charger = 0;
    stuck += run(15, [&] { return !b.charging; }) > 15;
  }
  printf("      %d of 20 took more than 2 minutes to notice the charger\n", late);
  ok(!missed, "charging is noticed, and shows no time");
  ok(!falls, "the percentage never falls while charging");
  ok(!stuck, "unplugging is noticed");

  // No battery, and a restart.
  {
    Battery b;
    Load l;
    uint32_t ms = 0;
    for (int i = 0; i < 20; i++) {
      b.sample(120, l, ms += 5000);
    }
    ok(!b.present && b.left() == "No battery", "no voltage means no battery");
    for (int i = 0; i < 40; i++) {
      b.sample(i % 2 ? 4200 : 3100, l, ms += 5000);
    }
    ok(!b.present, "a voltage that jumps about means no battery");
    Cell c;
    for (int i = 0; i < 60 * 12; i++) {
      b.sample(c.read(l, 5), l, ms += 5000);
    }
    Battery again;
    again.restore(b.save);
    for (int i = 0; i < 20; i++) {
      again.sample(c.read(l, 5), l, ms += 5000);
    }
    ok(again.known() && std::abs(again.percent - b.percent) <= 1, "after a restart the percentage and the time come back within two minutes");
    printf("      %s, %d%%\n", again.left().c_str(), again.percent);
  }
  {
    Battery b;
    Load l;
    Cell c;
    uint32_t ms = 0;
    for (int i = 0; i < 24; i++) {
      b.sample(c.read(l, 5), l, ms += 5000);
    }
    ok(b.left() == "Working it out", "a new battery says Working it out at first");
  }
  return bad != 0;
}
