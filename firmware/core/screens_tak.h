// Settings, ATAK: who NOMAD is there, the TAK Server, and ATAK on the same Wi-Fi. Part of App (app.h).
#pragma once
namespace nomad {
// From the main loop, with what the network task has gathered.
inline void App::takNews(const std::vector<TakIn> &in, const std::vector<std::pair<uint32_t, bool>> &sent, const TakNews &n) {
  dirty |= n.server != tak.net.server || n.sign != tak.net.sign || n.wifi != tak.net.wifi || n.problem != tak.net.problem;
  tak.net = n;
  tak.tick(ms, now, fix, st.battery);
  for (auto &i : in) {
    tak.hear(i);
  }
  for (auto &s : sent) {
    tak.sent(s.first, s.second);
  }
  if (!in.empty() && ms - takDrawn_ > 1000 && (screen == MAP || screen == PEOPLE)) {       // a busy server moves somebody many times a second
    takDrawn_ = ms;
    dirty = true;
  }
}
inline std::string App::takState() const {
  if (!tak.on()) {
    return "Off";
  }
  if (tak.online()) {
    return "Connected";
  }
  return tak.me.server ? "Not connected" : tak.net.wifi ? "On this Wi-Fi" : "No Wi-Fi";
}
inline void App::takConnect() {
  if (!st.wifiUp) {
    toast("Join a Wi-Fi network first");
    return;
  }
  Entry e;
  e.title = "TAK Server";
  e.hint = "Its address, such as tak.example.org or 192.168.1.20";
  e.value = takHost_;
  e.ok = "Next";
  e.done = [this](const std::string &v) -> std::string {
    if (v.empty() || v.size() > 200 || v.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-") != std::string::npos) {
      return "Only the address: letters, numbers, dots and dashes.";
    }
    takHost_ = v;
    Entry u;
    u.title = "User name";
    u.hint = "For " + v;
    u.ok = "Next";
    u.done = [this](const std::string &v) -> std::string {
      if (v.empty() || v.size() > 60 || v.find(':') != std::string::npos) {
        return "Type the user name of your account on that server.";
      }
      takUser_ = v;
      Entry p;
      p.title = "Password";
      p.hint = "For " + takUser_ + ". Used once and not saved.";
      p.secret = true;
      p.ok = "Connect";
      p.done = [this](const std::string &v) -> std::string {
        if (v.empty()) {
          return "Type the password.";
        }
        if (onTakSignIn) {
          onTakSignIn(takHost_, takUser_, v);
        }
        return "";
      };
      ask(p);
      return "";
    };
    ask(u);
    return "";
  };
  ask(e);
}
inline void App::drawTak(Gfx &g) {
  page(g, "ATAK");
  if (!tak.on()) {
    note(g, "Shows people who use ATAK on the map, and exchanges messages with them. Everything else works without it.");
  }
  auto changed = [this] {
    tak.changed();
    if (onTak) {
      onTak();
    }
  };
  heading(g, "TAK Server");
  const TakNews &n = tak.net;
  if (n.sign == TakNews::ASK) {
    warning(g, "NOMAD can't check this server by itself. Ask its owner for the SHA-256 fingerprint of its certificate, and compare:");
    std::string groups;
    for (size_t i = 0; i < n.print.size(); i += 4) {
      groups += n.print.substr(i, 4) + " ";
    }
    note(g, groups, TXT, F20);
    note(g, "Your password has not been sent yet.");
    bigButton(g, "It is the same", ORANGE, 0x10171F, [this] { onTakAnswer(true); });
    bigButton(g, "Cancel", LINE, TXT, [this] { onTakAnswer(false); });
  } else if (n.sign == TakNews::WORKING) {
    note(g, "Signing in to " + takHost_ + ". NOMAD makes a key of its own, which can take a minute.", TXT);
  } else if (tak.me.signedIn()) {
    static const char *STATE[] = {"Off", "Waiting for Wi-Fi", "Connecting", "Connected", "Not reached. Trying again by itself"};
    toggle(g, tak.me.host, tak.me.server, [this, changed] {
      tak.me.server = !tak.me.server;
      changed();
    }, (n.server == TakNews::TROUBLE && !n.problem.empty() ? n.problem : STATE[n.server]) + ". Signed in as " + tak.me.user);
    row(g, "Sign out", "", [this, changed] {
      confirm({"Sign out?", "NOMAD forgets its certificate for " + tak.me.host + ". To come back you need the password again.", "Sign out", true, [this, changed] {
        tak.me.signOut();
        changed();
      }});
    });
  } else {
    if (n.sign == TakNews::FAILED) {
      warning(g, n.problem);
    }
    row(g, "Connect to a TAK Server", "", [this] { takConnect(); }, "Over the internet or on your network. The server must hand out certificates itself (enrollment, port 8446).");
  }
  heading(g, "ATAK phones close by");
  toggle(g, "ATAK on this Wi-Fi", tak.me.wifi, [this, changed] {
    tak.me.wifi = !tak.me.wifi;
    changed();
  }, "No server needed. Everyone on the same Wi-Fi can see your name, position and messages.");
  heading(g, "How others see you");
  row(g, "Callsign", tak.me.name, [this, changed] {
    Entry e;
    e.title = "Callsign";
    e.hint = "The name others see in ATAK";
    e.value = tak.me.name;
    e.ok = "Save";
    e.done = [this, changed](const std::string &v) -> std::string {
      size_t a = v.find_first_not_of(' '), b = v.find_last_not_of(' ');
      if (a == std::string::npos || b - a >= 20) {
        return "From 1 to 20 characters.";
      }
      tak.me.name = v.substr(a, b - a + 1);
      changed();
      return "";
    };
    ask(e);
  });
  row(g, "Team color", tak.me.team, [this, changed] {
    Pick p;
    p.title = "Team color";
    for (auto &t : TAK_TEAMS) {
      p.now = tak.me.team == t.name ? int(p.items.size()) : p.now;
      p.items.push_back({t.name, int(p.items.size())});
    }
    p.done = [this, changed](int i) {
      tak.me.team = TAK_TEAMS[i].name;
      changed();
    };
    choose(p);
  });
  row(g, "Role", tak.me.role, [this, changed] {
    Pick p;
    p.title = "Role";
    for (auto t : TAK_ROLES) {
      p.now = tak.me.role == t ? int(p.items.size()) : p.now;
      p.items.push_back({t, int(p.items.size())});
    }
    p.done = [this, changed](int i) {
      tak.me.role = TAK_ROLES[i];
      changed();
    };
    choose(p);
  });
  toggle(g, "Share my position", tak.me.share, [this, changed] {
    tak.me.share = !tak.me.share;
    changed();
  }, tak.me.share ? "Every 15 seconds while you move, once a minute when you don't." : "Others see your name, but not where you are.");
  note(g, "ATAK's markers, routes, drawings, files and video are not shown here.");
  endPage(g);
}
}  // namespace nomad
