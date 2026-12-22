// Tells from the wire alone whether the mesh radio has power.
// A radio that is on holds its data line high between messages. One that is off lets it fall, because NOMAD pulls it down weakly.
// While the radio is off, NOMAD lets go of its own data line, so it doesn't feed current into a radio without power.
#pragma once
#include <cstdint>
namespace nomad {
struct RadioLine {
  static constexpr uint32_t STEADY = 150;                                     // ms without a break before believing a change
  bool on = false;
  // high: the line is high now, or data came in since the last call. Returns 1 when the radio came on, -1 when it went off, else 0.
  int update(bool high, uint32_t ms) {
    if (!begun_) { begun_ = true; since_ = ms; }
    if (high == on) { since_ = ms; return 0; }
    if (ms - since_ < STEADY) return 0;
    on = high; since_ = ms; return on ? 1 : -1;
  }
private:
  bool begun_ = false; uint32_t since_ = 0;
};
}
