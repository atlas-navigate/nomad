// Share my location: who can see you, chosen friends, and a group for other Meshtastic radios. Part of App (app.h).
#pragma once
namespace nomad {
constexpr const char *GROUP = "Friends";
inline uint32_t App::midnight() const {                 // the next one, where the user is
  struct tm t = localTime(now);
  t.tm_mday++;
  t.tm_hour = t.tm_min = t.tm_sec = 0;
  t.tm_isdst = -1;                                      // the day the clocks change has 23 or 25 hours
  return uint32_t(mktime(&t));
}
inline std::string App::untilText(uint32_t until) {
  if (until == FOR_EVER) {
    return "Always";
  }
  char b[24];
  clock(until, b, 24);
  return std::string("Until ") + b;
}
inline std::string App::friendState(const Friend &f) {
  switch (f.error) {
    case 0: break;
    case 34: return "Not sent. Their key changed, so NOMAD can't be sure that it is them. If they have a new radio, stop sharing and start again.";
    case 35: return "Their radio doesn't know yours yet. This solves itself when your radios hear each other for a while.";
    case 39: return "Not sent. Your radio lost their key. It comes back by itself when your radios hear each other.";
    default: return f.arrived ? "Out of reach now. Last arrived " + agoText(f.arrived) + "." : "Out of reach. NOMAD keeps trying.";
  }
  if (f.arrived) {
    return "Arrived " + agoText(f.arrived) + "." + (f.seen ? "" : " No NOMAD answered yet. Friends without a NOMAD need a Friends group.");
  }
  return !st.radioOk ? "Starts when the mesh radio is on." : !fix.valid ? "Starts when GPS has your position." : "On its way.";
}
inline void App::pickUntil(uint32_t num) {
  const Friend *f = friends.find(num);
  const bool on = f && f->until;
  Pick p{mesh.nameOf(num), "For how long may this person see where you are? Only their radio can read it.", {{"For 1 hour", 1}, {"Until midnight", 2}, {"Until I stop it", 3}}, on ? (f->until == FOR_EVER ? 3 : -1) : -1, [this, num](int v) {
    if (!v) {
      friends.stop(num);
      toast("Not shared any more");
      return;
    }
    if (v != 3 && now < TIME_KNOWN) {
      toast("NOMAD doesn't know the time yet");
      return;
    }
    const char *no = friends.start(num, v == 1 ? now + 3600 : v == 2 ? midnight() : FOR_EVER);
    if (no) {
      toast(no);
      return;
    }
    while (screen == S_FRIEND) {
      back();
    }
  }};
  if (on) {
    p.items.push_back({"Stop sharing", 0});
  }
  choose(p);
}
inline int App::friendsGroup() const {
  for (int c = 1; radio && c < 8; c++) {
    if (radio->channelRole(c) != ROLE_OFF && radio->value(SLOT_CHANNEL + c, CH_FIELDS[CH_NAME]).s == GROUP) {
      return c;
    }
  }
  return -1;
}
inline void App::makeGroup() {
  const int c = radio->freeChannel();
  const char *no = radio->readOnly() ? radio->readOnly() : c < 0 ? "All eight channels are in use" : radio->addChannel(c, GROUP, radio->newKey());
  no = no ? no : radio->setPrecision(c, 32);
  if (no) {
    toast(no);
    return;
  }
  startSave();
}
inline void App::stopSharing() {
  friends.stopAll();
  if (tak.me.share) {
    tak.me.share = false;
    if (onTak) {
      onTak();
    }
  }
  bool left = false;
  for (int c = 0; radio && c < 8; c++) {
    if (radio->channelRole(c) != ROLE_OFF && radio->precision(c)) {
      left |= radio->readOnly() || radio->setPrecision(c, 0);
    }
  }
  const int bridge = radioSection("mqtt", RS_MODULE);
  const RadioField &map = *radioField(bridge, "map_reporting_enabled");
  if (radio && radio->known(bridge) && radio->value(bridge, map).n) {
    left |= radio->readOnly() || radio->set(bridge, map, RadioValue::num(0));
  }
  if (left) {
    toast(st.radioOk ? "The channels still show you. Try again" : "Turn on the mesh radio to stop the channels");
  } else if (radio && radio->changed()) {
    startSave();
  } else {
    toast("Nobody can see you now");
  }
}
inline void App::drawShare(Gfx &g) {
  page(g, "Share my location");
  if (!st.radioOk) {
    note(g, "The mesh radio is off, so friends and channels get nothing now. When it is on again, sharing goes on.", ORANGE);
  }
  heading(g, "Who can see me");
  bool any = false;
  for (auto &f : friends.list) {
    if (f.until) {
      any = true;
      const uint32_t num = f.num;
      row(g, mesh.nameOf(num), untilText(f.until), [this, num] { pickUntil(num); }, {ACCENT, friendState(f), false, f.error ? ORANGE : DIM});
    }
  }
  for (int c = 0; radio && c < 8; c++) {
    if (radio->channelRole(c) == ROLE_OFF || !radio->precision(c)) {
      continue;
    }
    any = true;
    const std::string name = radio->value(SLOT_CHANNEL + c, CH_FIELDS[CH_NAME]).s;
    const bool open_ = radio->live() && radio->value(SLOT_CHANNEL + c, CH_FIELDS[CH_KEY]).s.size() <= 1;
    row(g, name.empty() ? "First channel" : name, sharing(radio->precision(c)), [this, c] {
      chan_ = c;
      showKey_ = false;
      open(S_CHANNEL);
    }, {ACCENT, open_ ? "Everyone nearby can read this channel, also strangers." : "Everyone on this channel.", false, open_ ? ORANGE : DIM});
  }
  const int bridge = radioSection("mqtt", RS_MODULE);
  if (radio && radio->known(bridge) && radio->value(bridge, *radioField(bridge, "map_reporting_enabled")).n) {
    any = true;
    row(g, "Public map", "On", [this, bridge] {
      section_ = bridge;
      open(S_SECTION);
    }, {ACCENT, "Anyone on the internet, if your radio can reach it.", false, ORANGE});
  }
  if (tak.on() && tak.me.share) {
    any = true;
    row(g, "ATAK", "On", [this] { open(S_TAK); }, "Everyone on your ATAK server or Wi-Fi.");
  }
  if (!any) {
    row(g, radio && !radio->known(SLOT_CHANNEL) ? "Not known until the mesh radio is on" : "Nobody", "", nullptr);
  }
  for (auto &f : friends.list) {
    if (!f.until) {
      note(g, "Telling " + mesh.nameOf(f.num) + "'s NOMAD to remove your pin.");
    }
  }
  if (any) {
    y_ += 8;
    bigButton(g, "Stop sharing with everyone", LINE, RED, [this] {
      confirm({"Stop sharing?", "Nobody gets your position any more: no friends, no channels, and not ATAK. Messages still work. What people already got stays with them, but a friend's NOMAD removes your pin.", "Stop sharing", true, [this] { stopSharing(); }});
    });
  }
  heading(g, "Share with");
  row(g, "A friend with a NOMAD", "", [this] { open(S_FRIEND); }, "Only this person sees where you are.");
  const int group = friendsGroup();
  if (group > 0) {
    row(g, "Show the Friends group's code", "", [this, group] {
      if (!radio->live()) {
        toast("Turn on the mesh radio first");
        return;
      }
      chan_ = group;
      open(S_QR);
    }, "Friends scan it with the Meshtastic app. It contains the key, so show it only to them.");
  } else {
    row(g, "Make a Friends group", "", [this] { makeGroup(); }, "For friends with any other Meshtastic radio. They scan a code once. Everyone in the group sees you, and you see those who share.");
  }
  heading(g, "Who shares with me");
  any = false;
  for (auto &n : mesh.nodes) {
    if (n.sharedUntil) {
      any = true;
      char d[20] = "";
      if (fix.valid) {
        distText(distM(pt(fix), {int32_t(n.lat * 1e6), int32_t(n.lon * 1e6)}), d, 20);
      }
      row(g, mesh.nameOf(n.num), d, [this, num = n.num] { openChat(false, num); }, "Position from " + agoText(n.sharedAt) + ". " + untilText(n.sharedUntil) + ".");
    }
  }
  if (!any) {
    row(g, "No friend with a NOMAD yet", "", nullptr);
  }
  note(g, "A friend gets your position every 15 minutes, and sooner when you move: after a few hundred feet, but at most every 2 minutes.");
  endPage(g);
}
inline void App::drawFriend(Gfx &g) {
  page(g, "Pick a friend");
  note(g, "Both of you need a NOMAD. The message is locked with your friend's own key, so nobody else can read it.");
  std::vector<const MeshNode *> all;
  for (auto &n : mesh.nodes) {
    if (n.num != mesh.me) {
      all.push_back(&n);
    }
  }
  std::stable_sort(all.begin(), all.end(), [](const MeshNode *a, const MeshNode *b) { return a->heard > b->heard; });
  for (const MeshNode *n : all) {
    const uint32_t num = n->num;
    const bool key = n->key.size() == 32;
    const Friend *f = friends.find(num);
    row(g, mesh.nameOf(num), f && f->until ? untilText(f->until) : "", key ? std::function<void()>([this, num] { pickUntil(num); }) : nullptr,
        {ACCENT, key ? n->heard ? "Heard " + agoText(n->heard) + "." : "In your radio's list." : "Your radio doesn't have their key yet. It comes by itself, within a few hours of being near each other.", !key, DIM});
  }
  if (all.empty()) {
    note(g, "Nobody heard yet. People appear here when your radios hear each other.");
  }
  endPage(g);
}
}  // namespace nomad
