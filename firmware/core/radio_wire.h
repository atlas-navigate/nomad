// Decides when NOMAD may drive the data wire that goes into the mesh radio.
// There is no resistor on that wire, so NOMAD must not push current into a radio that has no power.
// The wire starts let go. It is attached only while RadioLine says the radio is on.
#pragma once
#include <cstdint>
#include <functional>
#include "radio_line.h"
namespace nomad {
class RadioWire {
 public:
  // The one function that changes the pin. true: drive it. false: make it an input, with nothing pulling on it.
  // When asked to drive, it returns false if old bytes are still waiting to go out. Then it's asked again at the next poll.
  std::function<bool(bool drive)> setPin;

  // Call every 10 ms from a task that nothing can hold up.
  // high: the radio's line was seen high at least once during the last look.
  // Returns 1 when the radio came on and the wire is attached, -1 when it went off, else 0.
  int poll(bool high, uint32_t ms) {
    int change = line_.update(high, ms);
    if (change < 0) {
      release();
      return announced_ ? (announced_ = false, -1) : 0;
    }
    if (!line_.on || held_ || live_) {
      return 0;
    }
    if (!setPin(true)) {
      return 0;
    }
    live_ = true;
    announced_ = true;
    return 1;
  }

  // Before a restart, sleep or update. The wire stays let go until resume().
  void hold() {
    held_ = true;
    release();
  }
  void resume() { held_ = false; }

  // Bytes may be sent only while this is true. Otherwise they are dropped, not kept for later.
  bool live() const { return live_; }
  bool radioOn() const { return line_.on; }

 private:
  void release() {
    live_ = false;                                      // first, so no new bytes are started
    setPin(false);
  }
  RadioLine line_;
  volatile bool live_ = false;
  volatile bool held_ = false;
  bool announced_ = false;
};
}  // namespace nomad
