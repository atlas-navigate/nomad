// Messages, one conversation, and the people list, with the mesh radio's people and ATAK's side by side. Part of App (app.h).
#pragma once
namespace nomad {
inline void App::openChat(bool isTak, uint32_t who, int channel) {
  if (chatTak != isTak || chatWith != who || chatChannel != channel) {
    draft.clear();                                      // half a message for one person must not go to another
  }
  chatTak = isTak;
  chatWith = who;
  chatChannel = channel;
  screen = CHAT;
  scroll_ = 0;
}
// The one place that sends what was typed. What belongs to ATAK never goes to the mesh radio, nor the other way round.
inline void App::sendDraft() {
  if (draft.empty()) {
    return;
  }
  if (chatTak) {
    if (const char *why = tak.sendText(draft, chatWith)) {
      toast(why);
      return;
    }
  } else {
    if (!st.radioOk) {
      toast("Mesh radio is off");
      return;
    }
    mesh.sendText(draft, chatWith, chatWith == BROADCAST ? chatChannel : 0, now);
  }
  draft.clear();
  shift_ = true;
  scroll_ = 0;
}
inline void App::takTag(Gfx &g, int x, int y) {
  int w = Gfx::width(F13, "TAK") + 14;
  g.round(x, y, w, 20, 10, LINE);
  g.text(x + 7, y + 2, "TAK", F13, TXT);
}

// ---------------------------------------------------------------- all conversations
inline std::vector<App::Talk> App::talks() {
  std::vector<Talk> all;
  for (int c = 0; c < 8; c++) {
    if (c == 0 || mesh.channelOn[c]) {
      all.push_back({false, BROADCAST, c, nullptr, 0});
    }
  }
  if (tak.on()) {
    all.push_back({true, BROADCAST, 0, nullptr, 0});
  }
  size_t groups = all.size();
  auto collect = [&](bool isTak, const std::deque<MeshMsg> &msgs, uint32_t me) {
    for (auto m = msgs.rbegin(); m != msgs.rend(); ++m) {
      uint32_t who = m->to == BROADCAST ? BROADCAST : m->from == me ? m->to : m->from;
      auto t = std::find_if(all.begin(), all.end(), [&](const Talk &t) { return t.tak == isTak && t.who == who && (who != BROADCAST || t.channel == m->channel); });
      if (t == all.end()) {
        all.push_back({isTak, who, m->channel, &*m, m->unread});
        continue;
      }
      if (!t->last) {
        t->last = &*m;
      }
      t->unread += m->unread;
    }
  };
  collect(false, mesh.msgs, mesh.me);
  collect(true, tak.msgs, Tak::ME);
  std::stable_sort(all.begin() + groups, all.end(), [](const Talk &a, const Talk &b) { return a.last->time > b.last->time; });
  return all;
}
inline void App::drawMsgs(Gfx &g) {
  header(g, "Messages");
  int y = 98 - scroll_;
  g.setClip({0, 92, g.W, bar_ - 92});
  const std::vector<Talk> list = talks();
  card(g, 12, y, g.W - 24, int(list.size()) * 82);
  for (auto &t : list) {
    if (y > 92 - 82 && y < bar_) {
      const bool all = t.who == BROADCAST;
      MeshNode *node = all || t.tak ? nullptr : mesh.node(t.who);
      TakPerson *person = all || !t.tak ? nullptr : tak.person(t.who);
      Color disc = all ? LINE : person ? takColor(person->team) : SOFT;
      Color ink = all ? TXT : person ? readable(disc) : SOFTTXT;
      std::string letters = all ? "#" : person ? person->name.substr(0, 2) : node && !node->shortName.empty() ? node->shortName : "?";
      g.circle(46, y + 40, 25, disc);
      g.textC(46, y + 30, letters.c_str(), F16, ink);
      std::string name = !all ? nameOf(t.tak, t.who) : t.tak ? "Everyone on ATAK" : channelTitle(t.channel);
      int end = g.textFit(84, y + 16, t.tak ? 230 : 270, name.c_str(), F20, TXT);
      if (t.tak) {
        takTag(g, end + 10, y + 19);
      }
      if (t.last) {
        const bool mine = t.last->from == (t.tak ? Tak::ME : mesh.me);
        std::string text = (mine ? "You: " : all ? nameOf(t.tak, t.last->from) + ": " : "") + t.last->text;
        g.textFit(84, y + 46, g.W - 150, text.c_str(), F16, t.unread ? TXT : DIM);
        std::string when = ago(t.last->time);
        g.text(g.W - 28 - Gfx::width(F13, when.c_str()), y + 20, when.c_str(), F13, DIM);
      } else {
        g.text(84, y + 46, "No messages yet", F16, DIM);
      }
      if (t.unread) {
        char b[8];
        snprintf(b, 8, "%d", t.unread);
        g.circle(g.W - 40, y + 56, 11, ACCENT);
        g.textC(g.W - 40, y + 47, b, F13, INK);
      }
      if (&t != &list.back()) {
        g.rect(84, y + 81, g.W - 112, 1, 0xFFFFFF, 3);
      }
    }
    if (y > 60 && y < bar_ - 30) {
      hit({0, y, g.W, 82}, [this, t] { openChat(t.tak, t.who, t.channel); });
    }
    y += 82;
  }
  g.noClip();
  if (!st.radioOk) {
    g.round(20, bar_ - 62, g.W - 40, 46, 23, 0x4A1C1E);
    g.textC(g.W / 2, bar_ - 50, "Mesh radio is off (side switch)", F16, 0xFFB3AE);
  }
}

// ---------------------------------------------------------------- one conversation
inline void App::drawChat(Gfx &g) {
  const bool all = chatWith == BROADCAST;
  const uint32_t me = chatTak ? Tak::ME : mesh.me;
  std::deque<MeshMsg> &msgs = chatTak ? tak.msgs : mesh.msgs;
  const int kb = g.H - 240;
  ground(g);
  int y = kb - 66 + scroll_;
  g.setClip({0, 96, g.W, kb - 66 - 96});
  for (auto m = msgs.rbegin(); m != msgs.rend() && y > 90; ++m) {
    const bool mine = m->from == me;
    const bool here = all ? m->to == BROADCAST && m->channel == chatChannel : m->to != BROADCAST && (m->from == chatWith || (mine && m->to == chatWith));
    if (!here) {
      continue;
    }
    m->unread = false;
    auto lines = wrap(m->text, F16, 300);
    int w = 0;
    for (auto &l : lines) {
      w = std::max(w, Gfx::width(F16, l.c_str()));
    }
    int h = lines.size() * F16.line + 20, x = mine ? g.W - 16 - w - 28 : 16;
    static const char *STATES[] = {"", "Sending", "Sent", "Delivered", "Not delivered"};
    char s[60], time[16];
    clock(m->time, time, 16);
    if (mine) {
      snprintf(s, 60, "%s  %s", time, STATES[m->state]);
    } else if (all) {
      snprintf(s, 60, "%s  %s", nameOf(chatTak, m->from).substr(0, 24).c_str(), time);
    } else {
      snprintf(s, 60, "%s", time);
    }
    y -= 24;
    g.text(mine ? g.W - 20 - Gfx::width(F13, s) : 20, y, s, F13, m->state == MeshMsg::FAILED ? RED : DIM);
    y -= h + 3;
    g.round(x, y, w + 28, h, 16, mine ? MINE : CARD);
    for (size_t i = 0; i < lines.size(); i++) {
      g.text(x + 14, y + 10 + i * F16.line, lines[i].c_str(), F16, TXT);
    }
    y -= 8;
  }
  g.noClip();

  icon(g, 9, 28, 66, TXT);
  hit({0, 36, 64, 60}, [this] { back(); });
  std::string name = !all ? nameOf(chatTak, chatWith) : chatTak ? "Everyone on ATAK" : channelTitle(chatChannel), about;
  MeshNode *node = all || chatTak ? nullptr : mesh.node(chatWith);
  TakPerson *person = all || !chatTak ? nullptr : tak.person(chatWith);
  bool hasPos = false;
  Point at{};
  if (node) {
    about = node->hops > 0 ? std::to_string(node->hops) + (node->hops > 1 ? " hops away" : " hop away") : "Direct";
    if (node->battery > 0) {
      about += ", battery " + std::to_string(std::min(100, node->battery)) + "%";
    }
    hasPos = node->hasPos;
    at = {int32_t(node->lat * 1e6), int32_t(node->lon * 1e6)};
  } else if (person) {
    about = person->alarm.empty() ? "ATAK" + (person->team.empty() ? "" : ", " + person->team + " team") + (person->role.empty() ? "" : ", " + person->role) : "EMERGENCY: " + person->alarm;
    hasPos = person->hasPos;
    at = {int32_t(person->lat * 1e6), int32_t(person->lon * 1e6)};
  } else if (all) {
    about = chatTak ? "Not sent over the mesh radio" : mesh.channelMuted[chatChannel] ? "Everyone on this channel. Muted" : "Everyone on this channel";
  }
  g.textFit(56, 44, g.W - 170, name.c_str(), F20, TXT);
  g.textFit(56, 70, g.W - 180, about.c_str(), F13, person && !person->alarm.empty() ? RED : DIM);
  if (hasPos) {
    g.round(g.W - 116, 46, 100, 40, 20, ACCENT);
    g.textC(g.W - 66, 55, "Go to", F16, INK);
    hit({g.W - 120, 40, 120, 54}, [this, at, name] { go(at, name.c_str()); });
  }
  g.rect(0, 95, g.W, 1, LINE);

  card(g, 12, kb - 56, g.W - 24, 48, 24);
  std::string t = draft;
  while (Gfx::width(F16, t.c_str()) > g.W - 80) {
    t.erase(0, 1);
  }
  int end = g.text(32, kb - 44, t.empty() ? "Message" : t.c_str(), F16, t.empty() ? DIM : TXT);
  if (!t.empty()) {
    g.rect(end + 2, kb - 44, 2, 22, ACCENT);
  }
  keyboard(g, kb, draft, "Send", [this] { sendDraft(); });
}

// ---------------------------------------------------------------- people
inline void App::drawPeople(Gfx &g) {
  header(g, "People");
  struct Line { uint32_t heard; MeshNode *node; TakPerson *person; };
  std::vector<Line> lines;
  for (auto &n : mesh.nodes) {
    if (n.num != mesh.me) {
      lines.push_back({n.heard, &n, nullptr});
    }
  }
  for (auto &p : tak.people) {
    lines.push_back({p.heard, nullptr, &p});
  }
  std::stable_sort(lines.begin(), lines.end(), [](const Line &a, const Line &b) { return a.heard > b.heard; });
  int y = 98 - scroll_;
  g.setClip({0, 92, g.W, bar_ - 92});
  if (lines.empty()) {
    g.textC(g.W / 2, 300, "Nobody heard yet", F16, DIM);
  }
  card(g, 12, y, g.W - 24, int(lines.size()) * 78);
  for (auto &l : lines) {
    if (y <= 92 - 78 || y >= bar_) {
      y += 78;
      continue;
    }
    MeshNode *n = l.node;
    TakPerson *p = l.person;
    Color disc = p ? takColor(p->team) : SOFT;
    bool on = p ? tak.fresh(*p, now) : now < n->heard + 7200;
    std::string letters = p ? p->name.substr(0, 2) : n->shortName.empty() ? "?" : n->shortName, name = p ? p->name : mesh.nameOf(n->num), about = ago(l.heard);
    g.circle(46, y + 38, 25, disc);
    g.textC(46, y + 28, letters.c_str(), F16, p ? readable(disc) : SOFTTXT);
    g.circle(65, y + 56, 7, BG);
    g.circle(65, y + 56, 5, on ? GREEN : OFF);
    int end = g.textFit(84, y + 14, g.W - 200 - (p ? 40 : 0), name.c_str(), F20, TXT);
    if (p) {
      takTag(g, end + 10, y + 17);
      about += (about.empty() ? "" : "  /  ") + (p->role.empty() ? std::string("ATAK") : p->role);
    } else {
      about = n->sharedUntil ? "Shares with you, " + ago(n->sharedAt) : about;
      about += n->hops > 0 ? "  /  " + std::to_string(n->hops) + " hop" + (n->hops > 1 ? "s" : "") : "  /  direct";
    }
    int battery = p ? p->battery : n->battery;
    if (battery > 0) {
      about += "  /  " + std::to_string(std::min(100, battery)) + "%";
    }
    if (p && !p->alarm.empty()) {
      about = "EMERGENCY: " + p->alarm;
    }
    g.textFit(84, y + 44, g.W - 190, about.c_str(), F13, p && !p->alarm.empty() ? RED : DIM);
    if ((p ? p->hasPos : n->hasPos) && fix.valid) {
      char d[20];
      Point at{int32_t((p ? p->lat : n->lat) * 1e6), int32_t((p ? p->lon : n->lon) * 1e6)};
      distText(distM(pt(fix), at), d, 20);
      g.text(g.W - 28 - Gfx::width(F16, d), y + 26, d, F16, TXT);
    }
    if (&l != &lines.back()) {
      g.rect(84, y + 77, g.W - 112, 1, 0xFFFFFF, 3);
    }
    if (y > 60 && y < bar_ - 30) {
      uint32_t who = p ? p->id : n->num;
      hit({0, y, g.W, 78}, [this, who, isTak = p != nullptr] { openChat(isTak, who); });
    }
    y += 78;
  }
  g.noClip();
}
inline void App::drawTakOnMap(Gfx &g, const View &v) {
  for (auto &t : tak.people) {
    if (!t.hasPos) {
      continue;
    }
    V2 p = TileMap::project(v, t.lat, t.lon);
    if (p.x < -20 || p.y < 30 || p.x > g.W + 20 || p.y > bar_) {
      continue;
    }
    Color c = !t.alarm.empty() ? RED : tak.fresh(t, now) ? takColor(t.team) : 0x7A8794;                  // grey: not heard for a while
    std::string s = t.name.size() > 12 ? t.name.substr(0, 11) + "." : t.name;
    int w = Gfx::width(F13, s.c_str()) + 18;
    g.circle(p.x, p.y, 8, BG);                          // a dark edge, because teams can be white or dark blue on any map
    g.circle(p.x, p.y, 6, c);
    g.round(int(p.x - w / 2) - 2, int(p.y - 37), w + 4, 28, 14, BG);
    g.round(int(p.x - w / 2), int(p.y - 35), w, 24, 12, c);
    g.textC(p.x, p.y - 33, s.c_str(), F13, readable(c));
    uint32_t id = t.id;
    hit({int(p.x) - 30, int(p.y) - 40, 60, 56}, [this, id] { openChat(true, id); });
  }
}
}  // namespace nomad
