// The mesh radio's settings: the everyday page, channels, and every other setting. Part of App (app.h).
#pragma once
#include "qrcodegen/qrcodegen.c"
namespace nomad {
inline std::string App::plainName(const RadioField &f, const char *choice) {             // LONG_FAST -> Long fast
  std::string s = choice;
  if (!strcmp(f.name, "region")) {
    return s;
  }
  for (size_t i = 1; i < s.size(); i++) {
    s[i] = s[i] == '_' ? ' ' : tolower(s[i]);
  }
  return s;
}
inline std::string App::sharing(uint32_t bits) {
  static const struct { uint32_t bits; const char *name; } STEPS[] = {{0, "Off"}, {10, "Within 15 miles"}, {11, "Within 7 miles"}, {12, "Within 4 miles"}, {13, "Within 2 miles"}, {14, "Within 1 mile"},
      {15, "Within half a mile"}, {16, "Within 1,200 ft"}, {17, "Within 600 ft"}, {18, "Within 300 ft"}, {19, "Within 150 ft"}, {32, "Exact"}};
  for (auto &s : STEPS) {
    if (bits <= s.bits) {
      return s.name;
    }
  }
  return "Exact";
}
inline std::string App::valueText(int slot, const RadioField &f, const RadioValue &v) {
  char b[80];
  if (fieldSecret(slot, f)) {
    return v.s.empty() && !v.n ? "Not set" : "Hidden";
  }
  if (f.many && f.type == FT_UINT) {
    std::string o;
    for (uint64_t x : v.ns) {
      snprintf(b, 80, "%s!%08x", o.empty() ? "" : ", ", (unsigned)x);
      o += b;
    }
    return o.empty() ? "None" : o;
  }
  if (f.many) {
    return v.ss.empty() ? "None" : std::to_string(v.ss.size());
  }
  switch (f.type) {
    case FT_BOOL: return v.n ? "On" : "Off";
    case FT_UINT: return std::to_string(v.n);
    case FT_INT: return std::to_string(int64_t(v.n));
    case FT_FLOAT: snprintf(b, 80, "%g", v.f); return b;
    case FT_FIXED: snprintf(b, 80, "%u.%u.%u.%u", unsigned(v.n & 255), unsigned(v.n >> 8 & 255), unsigned(v.n >> 16 & 255), unsigned(v.n >> 24 & 255)); return b;
    case FT_TEXT: return v.s.empty() ? "Empty" : v.s;
    case FT_BYTES: return v.s.empty() ? "Not set" : RadioConfig::base64(v.s, false);
    case FT_OTHER: return v.s.empty() ? "-" : sharing(radioGet(v.s, IN_MODULE_PRECISION).n) + (radioGet(v.s, IN_MODULE_MUTED).n ? ", muted" : "");
    case FT_ENUM:
      for (int i = 0; i < f.choiceCount; i++) {
        if (f.choices[i].value == int64_t(v.n)) {
          return plainName(f, f.choices[i].name);
        }
      }
      return "Unknown (" + std::to_string(v.n) + ")";
  }
  return "";
}

// ---------------------------------------------------------------- saving
inline void App::saveBar(Gfx &g) {                      // shown while something is changed and not saved
  if (!radio->changed()) {
    return;
  }
  int y = bar_ - 70;
  g.noClip();
  g.rect(0, y, g.W, 70, 0x0B1016);
  g.round(12, y + 8, 150, 54, 27, LINE);
  g.textC(87, y + 23, "Cancel", F16, TXT);
  hit({0, y, 170, 70}, [this] {
    radio->cancel();
    toast("Nothing was changed");
  });
  g.round(174, y + 8, g.W - 186, 54, 27, ORANGE);
  g.textC(174 + (g.W - 186) / 2, y + 23, "Save to the radio", F16, 0x10171F);
  hit({170, y, g.W - 170, 70}, [this] {
    if (radio->changesMesh()) {
      confirm({"Every radio must match", "Every radio on your mesh, including ATLAS's, needs the same region, modem preset, first channel name and channel keys. "
               "A radio that doesn't match can't be reached, and NOMAD can no longer find ATLAS over the mesh. The region must be the country you are in.", "Save anyway", true, [this] { startSave(); }});
    } else {
      startSave();
    }
  });
}
inline void App::startSave() {
  if (up.step == UpdateNews::WRITING || up.step == UpdateNews::DONE) {
    toast("Wait until NOMAD is updated");
    return;
  }
  radio->save(ms);
  radioStep_ = 255;
  if (screen != S_SAVE) {
    open(S_SAVE);
  }
}
inline void App::radioTick() {
  if (!radio) {
    return;
  }
  radio->tick(ms);
  if (radio->step != radioStep_ || radio->overdue != radioLate_) {
    radioStep_ = radio->step;
    radioLate_ = radio->overdue;
    dirty = true;
    if (screen != S_SAVE && !radio->busy() && radio->step != RadioConfig::IDLE) {
      toast(radio->step == RadioConfig::SAVED ? "Radio settings saved" : "Radio settings were not saved");
    }
  }
}
inline void App::drawSave(Gfx &g) {
  page(g, "Radio settings");
  auto done = [this] {
    radio->cancel();
    back();
  };
  switch (radio->step) {
    case RadioConfig::READING:
      note(g, "Asking the radio what it has now...", TXT);
      break;
    case RadioConfig::SENDING:
      note(g, "Sending the changes...", TXT);
      break;
    case RadioConfig::RESTARTING:
      if (!radio->overdue) {
        note(g, "Radio is restarting. NOMAD then reads everything back to check it. This takes up to a minute.", TXT);
        break;
      }
      warning(g, "The radio has not come back after 60 seconds.");
      note(g, "First switch the mesh radio off and on with its side switch, and wait a minute. NOMAD keeps looking.", TXT);
      note(g, "If that doesn't help, connect the Heltec's own USB-C port to a computer that has the Meshtastic command line tool, and run:");
      for (const char *l : {"meshtastic --set serial.enabled true", "  --set serial.mode PROTO", "  --set serial.baud BAUD_115200", "  --set serial.rxd 44 --set serial.txd 43", "  --set lora.tx_power 22"}) {
        note(g, l, TXT, F13);
        y_ -= 10;
      }
      break;
    case RadioConfig::SAVED:
      note(g, "Saved. NOMAD read the settings back and they match.", GREEN);
      bigButton(g, "Done", ORANGE, 0x10171F, done);
      break;
    case RadioConfig::DIFFERENT:
      warning(g, radio->refused ? "The radio refused a part of this." : "The radio has something else than what was asked for.");
      for (auto &d : radio->diffs) {
        std::string where = d.slot == SLOT_OWNER ? "Names" : d.slot >= SLOT_CHANNEL ? "Channel " + std::to_string(d.slot - SLOT_CHANNEL + 1) : RADIO_SECTIONS[d.slot].label;
        row(g, where + ": " + d.f->label, "", nullptr, "Asked for: " + valueText(d.slot, *d.f, d.want) + "\nThe radio has: " + valueText(d.slot, *d.f, d.got));
      }
      bigButton(g, "Go back to the old values", ORANGE, 0x10171F, [this] {
        radio->useOldValues();
        if (radio->changed()) {
          startSave();
        } else {
          toast("The radio already has the old values");
          back();
        }
      });
      bigButton(g, "Leave it like this", LINE, TXT, done);
      break;
    case RadioConfig::FAILED:
      warning(g, radio->why);
      bigButton(g, "OK", ORANGE, 0x10171F, [this] {     // the changes stay on the page, to correct or cancel them
        radio->step = RadioConfig::IDLE;
        back();
      });
      break;
    default:
      note(g, "Nothing is being saved.");
  }
  endPage(g);
}

// ---------------------------------------------------------------- everyday page
inline void App::pickField(int slot, const RadioField &f, const char *title, const char *why) {
  Pick p{title, why, {}, int(radio->value(slot, f).n), [this, slot, &f](int v) { tell(radio->set(slot, f, RadioValue::num(v))); }};
  for (int i = 0; i < f.choiceCount; i++) {
    bool none = !strcmp(f.choices[i].name, "UNSET");       // without a region the radio stays silent
    if ((!f.choices[i].old && !none) || f.choices[i].value == p.now) {
      p.items.push_back({plainName(f, f.choices[i].name), f.choices[i].value});
    }
  }
  choose(p);
}
inline void App::drawRadio(Gfx &g) {
  page(g, "Mesh radio");
  if (!radio || !radio->complete()) {
    note(g, st.radioOk ? "Reading the radio's settings..." : "The mesh radio is off. Turn on the switch on the side to see its settings.", TXT);
    endPage(g);
    return;
  }
  pageEnd_ = radio->changed() ? bar_ - 70 : bar_;
  g.setClip({0, 96, g.W, pageEnd_ - 96});
  const char *closed = radio->readOnly();
  const int lora = radioSection("lora", RS_CONFIG), pos = radioSection("position", RS_CONFIG), disp = radioSection("display", RS_CONFIG);
  auto field = [](int s, const char *n) -> const RadioField & { return *radioField(s, n); };
  auto show = [&](int s, const RadioField &f) { return valueText(s, f, radio->value(s, f)); };
  auto edit = [&](std::function<void()> f) { return closed ? std::function<void()>() : f; };
  if (radio->powerBad() && !radio->changed(lora, field(lora, "tx_power"))) {
    warning(g, "Transmit power is set too high for NOMAD's switch, or to automatic. It must be 1 to 22.");
    if (!closed) {
      bigButton(g, "Set to 22", ORANGE, 0x10171F, [this, lora] {
        tell(radio->set(lora, *radioField(lora, "tx_power"), RadioValue::num(22)));
        startSave();
      });
    }
  }
  if (closed) {
    note(g, radio->live() ? closed : "These are the last known settings. Turn on the mesh switch to change them.", ORANGE);
  }
  for (int i : {OWNER_LONG, OWNER_SHORT}) {
    const RadioField &f = OWNER_FIELDS[i];
    row(g, f.label, show(SLOT_OWNER, f), edit([this, &f] { editField(SLOT_OWNER, f); }), i == OWNER_LONG ? "The name others see." : "Up to 4 letters, shown on maps.");
  }
  row(g, "Region", show(lora, field(lora, "region")), edit([this, lora] { pickField(lora, *radioField(lora, "region"), "Region", "Pick the country you are in. The law sets the radio frequencies. Every radio on your mesh must match."); }),
      "Must be the country you are in.");
  row(g, "Speed and range", show(lora, field(lora, "modem_preset")), edit([this, lora] {
        pickField(lora, *radioField(lora, "modem_preset"), "Speed and range", "Long reaches further but is slower. Short is faster but reaches less far. Every radio on your mesh must match.");
      }), "Meshtastic calls this the modem preset. Every radio must match.");
  row(g, "Hop limit", show(lora, field(lora, "hop_limit")), edit([this, lora] {
        Pick p{"Hop limit", "How many times other radios pass your message on. 3 is right for most groups. More fills the air.", {}, int(radio->value(lora, *radioField(lora, "hop_limit")).n), [this, lora](int v) { tell(radio->set(lora, *radioField(lora, "hop_limit"), RadioValue::num(v))); }};
        for (int i = 1; i <= 7; i++) {
          p.items.push_back({std::to_string(i), i});
        }
        choose(p);
      }), "How many times a message is passed on.");
  heading(g, "Channels");
  for (int c = 0; c < 8; c++) {
    if (radio->channelRole(c) == ROLE_OFF) {
      continue;
    }
    std::string name = radio->value(SLOT_CHANNEL + c, CH_FIELDS[CH_NAME]).s;
    row(g, name.empty() ? "First channel" : name, "", [this, c] {
      chan_ = c;
      showKey_ = false;
      open(S_CHANNEL);
    }, "Position: " + sharing(radio->precision(c)) + (radio->muted(c) ? ". Muted" : ""));
  }
  if (!closed && radio->freeChannel() > 0) {
    row(g, "Add a channel", "", [this] {
      Entry e;
      e.title = "New channel";
      e.hint = "A name of up to 11 letters. NOMAD makes a strong random key for it.";
      e.max = 11;
      e.done = [this](const std::string &v) -> std::string {
        if (v.empty()) {
          return "Type a name.";
        }
        int c = radio->freeChannel();
        const char *no = c < 0 ? "All eight channels are in use." : radio->addChannel(c, v, radio->newKey());
        if (no) {
          return no;
        }
        chan_ = c;
        showKey_ = false;
        open(S_CHANNEL);
        return "";
      };
      ask(e);
    });
  }
  heading(g, "Position");
  row(g, "How often", std::to_string(radio->value(pos, field(pos, "position_broadcast_secs")).n / 60) + " min", edit([this, pos] {
        Pick p{"How often", "How often your position is sent. This is one setting for all channels. Who gets it, and how exact, is set on each channel's page.", {{"Every 5 minutes", 300}, {"Every 15 minutes", 900}, {"Every 30 minutes", 1800}, {"Every hour", 3600}, {"Every 3 hours", 10800}, {"Every 12 hours", 43200}},
               int(radio->value(pos, *radioField(pos, "position_broadcast_secs")).n), [this, pos](int v) { tell(radio->set(pos, *radioField(pos, "position_broadcast_secs"), RadioValue::num(v))); }};
        choose(p);
      }), "For all channels. Turn sharing on or off on each channel's page.");
  toggle(g, "Send sooner when moving", radio->value(pos, field(pos, "position_broadcast_smart_enabled")).n, edit([this, pos] {
           const RadioField &f = *radioField(pos, "position_broadcast_smart_enabled");
           tell(radio->set(pos, f, RadioValue::num(!radio->value(pos, f).n)));
         }));
  heading(g, "Power");
  row(g, "Transmit power", show(lora, field(lora, "tx_power")) + " dBm", edit([this, lora] {
        Pick p{"Transmit power", "22 is the most NOMAD's switch can carry. Less saves battery but reaches less far.", {}, radio->txPower(), [this, lora](int v) { tell(radio->set(lora, *radioField(lora, "tx_power"), RadioValue::num(v))); }};
        for (int i = 22; i >= 1; i--) {
          p.items.push_back({std::to_string(i) + " dBm", i});
        }
        choose(p);
      }), "1 to 22. NOMAD's switch can't carry more.");
  row(g, "Radio's own screen", show(disp, field(disp, "screen_on_secs")) + " s", edit([this, disp] {
        choose({"Radio's own screen", "The small screen on the radio turns off after this time.", {{"10 seconds", 10}, {"30 seconds", 30}, {"1 minute", 60}, {"5 minutes", 300}}, int(radio->value(disp, *radioField(disp, "screen_on_secs")).n),
                [this, disp](int v) { tell(radio->set(disp, *radioField(disp, "screen_on_secs"), RadioValue::num(v))); }});
      }), "Turns off after this time.");
  heading(g, "More");
  row(g, "Advanced settings", "", [this] { open(S_ADVANCED); }, "Every other setting this radio has.");
  if (!closed) {
    row(g, "Restore NOMAD's radio settings", "", [this, lora] {
      auto go = [this](bool region) {
        radio->restoreNomad(region);
        if (radio->changed()) {
          startSave();
        } else {
          toast("The radio already has them");
        }
      };
      std::string text = "Sets the radio back to what NOMAD needs: transmit power 22, the wire to NOMAD, its own GPS and Bluetooth off, and its screen off after 10 seconds. Names, channels and keys stay.";
      if (radio->value(lora, *radioField(lora, "region")).n == 1) {
        confirm({"Restore?", text, "Restore", false, [go] { go(false); }});
      } else {
        choose({"Restore?", text + " NOMAD's region is US. Yours is different: change it only if you are in the United States.", {{"Restore, keep my region", 1}, {"Restore, and set region US", 2}, {"Cancel", 0}}, 1, [go](int v) {
          if (v) {
            go(v == 2);
          }
        }});
      }
    });
  }
  endPage(g);
  saveBar(g);
}

// ---------------------------------------------------------------- one channel
inline void App::drawChannel(Gfx &g) {
  int slot = SLOT_CHANNEL + chan_;
  std::string name = radio->value(slot, CH_FIELDS[CH_NAME]).s, key = radio->value(slot, CH_FIELDS[CH_KEY]).s;
  page(g, name.empty() ? "First channel" : name.c_str());
  pageEnd_ = radio->changed() ? bar_ - 70 : bar_;
  g.setClip({0, 96, g.W, pageEnd_ - 96});
  bool closed = radio->readOnly();
  auto edit = [&](std::function<void()> f) { return closed ? std::function<void()>() : f; };
  row(g, "Name", name.empty() ? "Not named" : name, edit([this, slot] { editField(slot, CH_FIELDS[CH_NAME]); }));
  row(g, "Share my position", sharing(radio->precision(chan_)), edit([this] {
        Pick p{"Share my position", "Everyone who has this channel's key can see it.", {}, int(radio->precision(chan_)), [this](int v) { tell(radio->setPrecision(chan_, v)); }};
        for (int b : {0, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 32}) {
          p.items.push_back({sharing(b), b});
        }
        choose(p);
      }));
  toggle(g, "Muted", radio->muted(chan_), edit([this] { tell(radio->setMuted(chan_, !radio->muted(chan_))); }), "Messages still arrive, but don't light the screen.");
  heading(g, "Key");
  if (!radio->live()) {
    note(g, "NOMAD doesn't keep channel keys. Turn on the mesh switch to see it.");
  } else {
    std::string kind = key.empty() ? "None: anyone can read this channel" : key.size() == 1 ? "Meshtastic's public key: not private" : std::to_string(key.size() * 8) + " bits, private";
    row(g, "Key", showKey_ ? "Hide" : "Show", [this] { showKey_ = !showKey_; }, showKey_ && !key.empty() ? RadioConfig::base64(key, false) : kind);
    if (!closed) {
      row(g, "Make a new random key", "", [this, slot] { tell(radio->set(slot, CH_FIELDS[CH_KEY], RadioValue::text(radio->newKey()))); }, "Every radio on this channel then needs the new key.");
      row(g, "Type a key", "", [this, slot] {
        Entry e;
        e.title = "Channel key";
        e.hint = "As shown in the Meshtastic app: 24 or 44 letters, digits, + and /, ending in =.";
        e.secret = true;
        e.max = 48;
        e.done = [this, slot](const std::string &v) -> std::string {
          std::string k;
          if (!RadioConfig::unbase64(v, k) || (k.size() != 16 && k.size() != 32)) {
            return "That is not a complete key.";
          }
          const char *no = radio->set(slot, CH_FIELDS[CH_KEY], RadioValue::text(k));
          return no ? no : "";
        };
        ask(e);
      });
    }
    row(g, "Show QR code", "", [this] { open(S_QR); }, "Another phone's Meshtastic app can scan it. It contains the key.");
  }
  if (chan_ > 0 && !closed) {
    y_ += 8;
    bigButton(g, "Remove this channel", LINE, RED, [this] {
      const char *no = radio->removeChannel(chan_);
      tell(no);
      if (!no) {
        back();
      }
    });
  }
  endPage(g);
  saveBar(g);
}
inline void App::drawQr(Gfx &g) {
  page(g, "Share channel");
  std::string link = radio->channelLink(chan_);
  static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(15)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(15)];
  if (!qrcodegen_encodeText(link.c_str(), tmp, code, qrcodegen_Ecc_LOW, 1, 15, qrcodegen_Mask_AUTO, true)) {
    note(g, "This channel does not fit in a QR code.");
    endPage(g);
    return;
  }
  int n = qrcodegen_getSize(code), k = 400 / (n + 8), side = (n + 8) * k, x0 = (g.W - side) / 2;
  g.rect(x0, y_, side, side, 0xFFFFFF);
  for (int j = 0; j < n; j++) {
    for (int i = 0; i < n; i++) {
      if (qrcodegen_getModule(code, i, j)) {
        g.rect(x0 + (i + 4) * k, y_ + (j + 4) * k, k, k, 0);
      }
    }
  }
  std::fill(tmp, tmp + sizeof tmp, 0);
  std::fill(code, code + sizeof code, 0);               // it holds the key
  y_ += side + 10;
  note(g, "Scan this with the Meshtastic app. Anyone who sees it can read this channel.", TXT);
  if (radio->changed()) {
    note(g, "You have changes that are not saved yet.", ORANGE);
  }
  endPage(g);
}

// ---------------------------------------------------------------- every other setting
inline void App::drawAdvanced(Gfx &g) {
  page(g, "Advanced");
  if (const char *r = radio->advancedReadOnly()) {
    note(g, radio->live() ? r : "These are the last known settings. Turn on the mesh switch to change them.", ORANGE);
  }
  for (RadioKind kind : {RS_CONFIG, RS_MODULE}) {
    heading(g, kind == RS_CONFIG ? "Radio" : "Modules");
    for (int i = 0; i < RADIO_SECTION_COUNT; i++) {
      if (RADIO_SECTIONS[i].kind == kind && radio->known(i)) {
        row(g, RADIO_SECTIONS[i].label, "", [this, i] {
          section_ = i;
          open(S_SECTION);
        });
      }
    }
  }
  note(g, "Names are Meshtastic's own. meshtastic.org/docs explains each one.", DIM, F13);
  endPage(g);
  saveBar(g);
}
inline void App::drawSection(Gfx &g) {
  page(g, RADIO_SECTIONS[section_].label);
  pageEnd_ = radio->changed() ? bar_ - 70 : bar_;
  g.setClip({0, 96, g.W, pageEnd_ - 96});
  bool closed = radio->advancedReadOnly();
  if (closed) {
    note(g, radio->live() ? radio->advancedReadOnly() : "Last known settings. Turn on the mesh switch to change them.", ORANGE);
  }
  int slot = section_;
  for (const RadioField *f : slotFields(slot)) {
    const char *lock = lockReason(slot, *f), *warn = fieldNote(slot, *f);
    std::string sub = lock ? lock : warn ? warn : "";
    std::string v = f->name == std::string("private_key") ? "Never shown" : valueText(slot, *f, radio->value(slot, *f));
    if (radio->changed(slot, *f)) {
      sub += std::string(sub.empty() ? "" : " ") + "Changed, not saved yet.";
    }
    std::function<void()> tap;
    if (!closed && !lock) {
      tap = [this, slot, f] { editField(slot, *f); };
    }
    row(g, f->label, v, tap, {f->type == FT_BOOL ? (radio->value(slot, *f).n ? GREEN : DIM) : TXT, sub, lock != nullptr, warn && !lock ? ORANGE : DIM});
  }
  endPage(g);
  saveBar(g);
}
inline void App::editField(int slot, const RadioField &f) {
  RadioValue now = radio->value(slot, f);
  if (f.type == FT_BOOL) {
    tell(radio->set(slot, f, RadioValue::num(!now.n)));
    return;
  }
  if (f.type == FT_ENUM) {
    pickField(slot, f, f.label, "");
    return;
  }
  Entry e;
  e.title = f.label;
  e.max = f.type == FT_TEXT ? f.limit : 160;
  e.secret = fieldSecret(slot, f);
  if (f.many) {
    e.hint = f.type == FT_UINT ? "Up to three radio numbers like !a1b2c3d4, with commas between them." : "Up to three keys of 44 characters, with commas between them.";
    std::string all;
    for (auto &k : now.ss) {
      all += (all.empty() ? "" : ",") + RadioConfig::base64(k, false);
    }
    e.value = f.type == FT_UINT ? (now.ns.empty() ? "" : valueText(slot, f, now)) : all;
  } else if (f.type == FT_TEXT) {
    e.hint = "Up to " + std::to_string(f.limit) + " characters.";
    e.value = e.secret ? "" : now.s;
  } else {
    e.hint = f.type == FT_FLOAT ? "A number. Decimals are allowed." : "A whole number.";
    e.numbers = true;
    e.value = e.secret ? "" : valueText(slot, f, now);
  }
  const RadioField *p = &f;
  e.done = [this, slot, p](const std::string &t) -> std::string {
    RadioValue v;
    char *end = nullptr;
    if (p->many) {
      size_t at = 0;
      while (at <= t.size() && t.find_first_not_of(" ,", at) != std::string::npos) {
        size_t c = t.find(',', at);
        std::string one = t.substr(at, c == std::string::npos ? c : c - at);
        one.erase(std::remove(one.begin(), one.end(), ' '), one.end());
        std::string k;
        if (p->type == FT_UINT) {
          uint64_t n = strtoull(one.c_str() + (one[0] == '!'), &end, 16);
          if (one.size() < 2 || *end || n > 0xFFFFFFFFu) {
            return "Not a radio number: " + one;
          }
          v.ns.push_back(n);
        } else if (RadioConfig::unbase64(one, k)) {
          v.ss.push_back(k);
        } else {
          return "Not a complete key.";
        }
        if (c == std::string::npos) {
          break;
        }
        at = c + 1;
      }
    } else if (p->type == FT_TEXT) {
      v.s = t;
    } else if (p->type == FT_FLOAT) {
      v.f = strtof(t.c_str(), &end);
      if (t.empty() || *end) {
        return "Type a number.";
      }
    } else {
      long long n = strtoll(t.c_str(), &end, 10);
      if (t.empty() || *end || (p->type == FT_UINT && n < 0)) {
        return "Type a whole number.";
      }
      v.n = uint64_t(n);
    }
    const char *no = radio->set(slot, *p, v);
    return no ? no : "";
  };
  ask(e);
}
}  // namespace nomad
