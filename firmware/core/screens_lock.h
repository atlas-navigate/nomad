// The lock screen, and setting a passcode. Part of App (app.h).
#pragma once
namespace nomad {
// Ten digits, a way back and OK. The rows start at y.
inline void App::keypad(Gfx &g, int y, bool on, std::function<void()> done) {
  static const char *KEYS[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "", "0", "OK"};
  for (int i = 0; i < Lock::LONGEST && i < std::max<int>(Lock::SHORTEST, code_.size()); i++) {
    const int n = std::max<int>(Lock::SHORTEST, code_.size()), x = g.W / 2 + (2 * i - n + 1) * 14;
    if (i < int(code_.size())) {
      g.circle(x, y - 34, 8, ACCENT);
    } else {
      g.ring(x, y - 34, 7, 2, DIM);
    }
  }
  for (int i = 0; i < 12; i++) {
    const int x = 100 + i % 3 * 140, cy = y + 42 + i / 3 * 94;
    const bool go = i == 11;
    if (go && on) {
      g.circle(x, cy, 42, ACCENT);
    } else {
      card(g, x - 42, cy - 42, 84, 84, 42);
    }
    if (i == 9) {
      icon(g, 9, x, cy, on ? TXT : DIM);
    } else {
      g.textC(x, cy - (go ? F20 : F28).line / 2, KEYS[i], go ? F20 : F28, !on ? DIM : go ? INK : TXT);
    }
    if (!on) {
      continue;
    }
    hit({x - 60, cy - 46, 120, 92}, [this, i, done] {
      if (i == 11) {
        done();
      } else if (i == 9) {
        if (!code_.empty()) {
          code_.pop_back();
        }
      } else if (code_.size() < size_t(Lock::LONGEST)) {
        code_ += KEYS[i];
      }
    });
  }
}
inline void App::lockTick() {
  if (!lock.save.on || lit) {
    darkAt_ = 0;
  } else {
    darkAt_ = darkAt_ ? darkAt_ : std::max<uint32_t>(ms, 1);
    if (!lock.locked && ms - darkAt_ >= lock.save.after * 60000u) {
      lockNow();
    }
    code_.clear();
    forgot_ = 0;
  }
  if (lock.locked && lit && ms - lockDrawn_ > 500 && lock.wait(ms)) {
    lockDrawn_ = ms;                                    // the seconds count down
    dirty = true;
  }
}
inline void App::lockNow() {
  lock.locked = lock.save.on;
  code_.clear();
  codeSays_.clear();
  forgot_ = 0;
  hits_.clear();                                        // what was on the screen can't be touched any more
  dirty = true;
}
inline std::string App::codeWrong() {
  const int s = lock.wait(ms), left = lock.left();
  if (s) {
    return "Wrong too often. Wait " + (s < 60 ? std::to_string(s) + (s == 1 ? " second" : " seconds") : std::to_string((s + 59) / 60) + (s <= 60 ? " minute" : " minutes"));
  }
  return !lock.save.wrong ? "" : left > 1 ? "Wrong. " + std::to_string(left) + " tries left" : left ? "Wrong. One try left, then you have to wait" : "One try, then you have to wait again";
}
inline void App::drawLock(Gfx &g) {
  if (forgot_) {
    ground(g);
    g.text(24, 60, forgot_ == 1 ? "Forgot the passcode?" : "Erase everything?", F28, TXT);
    y_ = 116;
    note(g, forgot_ == 1 ? "Nobody can read or reset it. The only way in is to erase NOMAD: its settings, all messages, saved places, saved Wi-Fi networks, the link with ATLAS and the TAK Server sign-in."
                         : "This can't be undone. NOMAD restarts, empty and without a passcode.", TXT);
    note(g, forgot_ == 1 ? "The mesh radio keeps its name, channels and keys, and the map card stays as it is." : "The mesh radio keeps its name, channels and keys.");
    // The dangerous button changes its place, so that two quick touches erase nothing.
    auto erase = [&](int y) {
      g.round(12, y, g.W - 24, 58, 29, RED);
      g.textC(g.W / 2, y + 15, forgot_ == 1 ? "Erase NOMAD" : "Yes, erase everything", F20, INK);
      hit({12, y, g.W - 24, 58}, [this] {
        if (forgot_ == 1) {
          forgot_ = 2;
        } else if (onReset) {
          onReset();
        }
      });
    };
    auto cancel = [&](int y) {
      card(g, 12, y, g.W - 24, 58, 29);
      g.textC(g.W / 2, y + 15, "Cancel", F20, TXT);
      hit({12, y, g.W - 24, 58}, [this] { forgot_ = 0; });
    };
    erase(forgot_ == 1 ? 480 : 640);
    cancel(forgot_ == 1 ? 560 : 480);
    return;
  }
  g.picture(back_.wall.data());
  bigClock(g);
  const int un = mesh.unread() + tak.unread();
  g.textC(g.W / 2, 182, un ? (std::to_string(un) + (un > 1 ? " new messages" : " new message")).c_str() : "", F16, ACCENT);
  const int secs = lock.wait(ms);
  const std::string wrong = codeWrong();
  g.textC(g.W / 2, 222, wrong.empty() ? "Passcode" : wrong.c_str(), F16, wrong.empty() ? TXT : ORANGE);
  keypad(g, 296, !secs, [this] {
    lock.open(code_, ms);
    code_.clear();
  });
  g.textC(g.W / 2, 726, "Forgot the passcode?", F16, SOFTTXT);
  hit({120, 706, 240, 60}, [this] { forgot_ = 1; });
}

// ---------------------------------------------------------------- in the settings
inline void App::askCode(const char *title, const char *hint, std::function<std::string(const std::string &)> done) {
  code_.clear();
  codeSays_.clear();
  codeTitle_ = title;
  codeHint_ = hint;
  codeDone_ = std::move(done);
  if (screen != S_CODE) {
    open(S_CODE);
  }
}
inline void App::drawCode(Gfx &g) {
  scroll_ = 0;
  page(g, codeTitle_.c_str());
  g.noClip();
  g.textC(g.W / 2, 112, codeHint_.c_str(), F16, DIM);
  g.textC(g.W / 2, 146, codeSays_.c_str(), F16, ORANGE);
  keypad(g, 226, true, [this] {
    const std::string code = code_;
    code_.clear();
    auto f = codeDone_;                                 // it may put another one in its place
    codeSays_ = f(code);
  });
}
inline void App::newCode() {
  askCode("New passcode", "4 to 8 digits", [this](const std::string &one) -> std::string {
    if (const char *no = Lock::weak(one)) {
      return no;
    }
    askCode("New passcode", "The same again", [this, one](const std::string &two) -> std::string {
      if (one != two) {
        newCode();
        return "They were not the same. Start again";
      }
      const bool kept = lock.set(two);
      back();
      toast(kept ? "NOMAD has a passcode now" : "It could not be saved");
      return "";
    });
    return "";
  });
}
// The old passcode first. Wrong tries count as they do on the lock screen.
inline void App::withCode(std::function<void()> then) {
  askCode("Your passcode", "The one you use now", [this, then](const std::string &code) -> std::string {
    if (!lock.open(code, ms)) {
      return codeWrong();
    }
    then();
    return "";
  });
}
inline void App::drawPasscode(Gfx &g) {
  page(g, "Passcode");
  if (!lock.save.on) {
    note(g, "NOMAD then asks for it at the start, and after the screen was off. Without it only the time, the battery and the number of new messages can be seen.", TXT);
    bigButton(g, "Set a passcode", ACCENT, INK, [this] { newCode(); });
  } else {
    auto when = [](int m) { return m == 0 ? std::string("At once") : std::to_string(m) + (m == 1 ? " minute" : " minutes"); };
    row(g, "Lock after the screen goes off", when(lock.save.after), [this, when] {
      Pick p{"Lock after the screen goes off", "During directions the screen stays on, so NOMAD doesn't lock.", {}, lock.save.after, [this](int v) { toast(lock.setAfter(v) ? "Saved" : "It could not be saved"); }};
      for (int m : {0, 1, 5, 15}) {
        p.items.push_back({when(m), m});
      }
      choose(p);
    }, set.screenSecs ? "" : "Your screen never goes off, so NOMAD only locks at the start and with the button below. Change that under Display.");
    row(g, "Change the passcode", "", [this] { withCode([this] { newCode(); }); });
    row(g, "Turn the passcode off", "", [this] {
      withCode([this] {
        const bool kept = lock.off();
        back();
        toast(kept ? "NOMAD has no passcode now" : "It could not be saved");
      });
    });
    y_ += 8;
    bigButton(g, "Lock now", LINE, TXT, [this] { lockNow(); });
  }
  note(g, "If you forget it, the lock screen can erase NOMAD. Nothing else opens it.");
  note(g, "A passcode keeps out people who pick NOMAD up. It does not stop somebody who opens it and reads its memory with a computer. The mesh radio inside keeps its own channels and keys.");
  endPage(g);
}
}  // namespace nomad
