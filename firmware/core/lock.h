// The passcode. It keeps out people who pick NOMAD up. It can't stop somebody who reads the memory chip with a computer: that would need flash encryption, which NOMAD doesn't use.
// Only a slow, salted hash is kept, never the passcode.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
namespace nomad {
struct LockSave {
  uint8_t on = 0, after = 0;                            // after: minutes with a dark screen until it locks
  uint16_t wrong = 0;                                   // wrong tries since it was last opened
  uint8_t salt[16] = {}, hash[32] = {};
};

class Lock {
 public:
  static constexpr int SHORTEST = 4, LONGEST = 8, FREE_TRIES = 5;
  LockSave save;
  bool locked = false;
  std::function<void(const std::string &code, const uint8_t *salt, uint8_t *out)> hash;                             // PBKDF2 with SHA-256, 32 bytes
  std::function<uint32_t()> rnd;
  std::function<bool()> onSave;                         // keep save

  void load(const LockSave &s) {                        // at start
    save = s;
    locked = save.on;
    waiting_ = save.wrong >= FREE_TRIES;                // the wait begins again, so switching off and on doesn't help
    since_ = 0;
  }
  // Seconds until the next try.
  int wait(uint32_t ms) {
    if (!waiting_) {
      return 0;
    }
    static const int SECS[] = {30, 60, 300, 900};
    const uint32_t all = SECS[std::min(3, std::max(0, save.wrong - FREE_TRIES))] * 1000u, gone = ms - since_;
    if (gone >= all) {
      waiting_ = false;
      return 0;
    }
    return (all - gone + 999) / 1000;
  }
  int left() const { return std::max(0, FREE_TRIES - save.wrong); }                                                  // tries without a wait
  bool open(const std::string &code, uint32_t ms) {
    if (!save.on) {
      return true;
    }
    if (wait(ms)) {
      return false;
    }
    if (save.wrong < 65535) {
      save.wrong++;                                     // counted before it is checked, so pulling the battery gives no free try
    }
    if (onSave) {
      onSave();                                         // when that fails, the owner must still get in. It counts in memory
    }
    uint8_t h[32];
    hash(code, save.salt, h);
    uint8_t differ = 0;
    for (int i = 0; i < 32; i++) {
      differ |= h[i] ^ save.hash[i];
    }
    if (differ) {
      waiting_ = save.wrong >= FREE_TRIES;
      since_ = ms;
      return false;
    }
    save.wrong = 0;
    if (onSave) {
      onSave();
    }
    locked = false;
    return true;
  }
  static const char *weak(const std::string &code) {
    if (code.size() < size_t(SHORTEST)) {
      return "At least 4 digits";
    }
    bool same = true, up = true, down = true;
    for (size_t i = 1; i < code.size(); i++) {
      same &= code[i] == code[0];
      up &= code[i] == code[i - 1] + 1;
      down &= code[i] == code[i - 1] - 1;
    }
    return same || up || down ? "Too easy to guess" : nullptr;
  }
  bool set(const std::string &code) {                   // false: it could not be saved, and nothing changed
    const LockSave old = save;
    for (int i = 0; i < 16; i += 4) {
      const uint32_t r = rnd();
      memcpy(save.salt + i, &r, 4);
    }
    hash(code, save.salt, save.hash);
    save.on = 1;
    save.wrong = 0;
    return keep(old);
  }
  bool off() {
    const LockSave old = save;
    save = {};
    return keep(old);
  }
  bool setAfter(int minutes) {
    const LockSave old = save;
    save.after = minutes;
    return keep(old);
  }

 private:
  bool waiting_ = false;
  uint32_t since_ = 0;
  bool keep(const LockSave &old) {
    if (onSave && onSave()) {
      return true;
    }
    save = old;
    return false;
  }
};
}  // namespace nomad
