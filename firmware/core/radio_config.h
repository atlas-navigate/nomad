// Reads and changes the settings of NOMAD's own wired Meshtastic radio.
// A section is always kept as the exact bytes the radio sent. An edit replaces one field in those bytes, so fields NOMAD doesn't know survive.
// Every byte that changes a setting goes through refuse(), which is where locked settings and too much transmit power are stopped.
#pragma once
#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include "mesh_client.h"
#include "radio_fields.h"
namespace nomad {

// ---------------------------------------------------------------- single fields inside protobuf bytes
struct PbPiece {
  int num, wire;
  size_t from, to;                                      // the whole field, with its tag
  uint64_t val;
  std::string data;
};
inline bool pbSplit(const std::string &raw, std::vector<PbPiece> &out) {
  out.clear();
  PbIn in(raw.data(), raw.size());
  const uint8_t *start = in.p;
  while (in.p < in.e) {
    size_t from = in.p - start;
    if (!in.next() || in.field < 1) {
      return false;
    }
    size_t body = from;                                 // PbIn reads a number that is cut off as if it were whole. Here that is an error
    while (body < raw.size() && uint8_t(raw[body]) > 127) {
      body++;
    }
    if (++body >= raw.size() || (in.wire == 0 && uint8_t(in.p[-1]) > 127)) {
      return false;
    }
    PbPiece p{in.field, in.wire, from, size_t(in.p - start), in.val, ""};
    if (in.wire == 2) {
      p.data = in.str();
    }
    out.push_back(p);
  }
  return true;
}
// Puts `with` (complete fields, or nothing) where field `num` was. Everything else stays byte for byte.
inline std::string pbReplace(const std::string &raw, int num, const std::string &with) {
  std::vector<PbPiece> v;
  pbSplit(raw, v);
  std::string out;
  bool put = false;
  for (auto &p : v) {
    if (p.num != num) {
      out += raw.substr(p.from, p.to - p.from);
    } else if (!put) {
      out += with;
      put = true;
    }
  }
  return put ? out : out + with;
}
inline std::string pbSub(const std::string &raw, int num) {
  std::vector<PbPiece> v;
  pbSplit(raw, v);
  std::string d;
  for (auto &p : v) {
    if (p.num == num && p.wire == 2) {
      d = p.data;
    }
  }
  return d;
}

// ---------------------------------------------------------------- one setting's value
struct RadioValue {
  uint64_t n = 0;                                       // switches, numbers and choices. Negative numbers as in protobuf: 64 bits
  float f = 0;
  std::string s;                                        // texts and keys
  std::vector<uint64_t> ns;                             // lists
  std::vector<std::string> ss;
  static RadioValue num(int64_t v) {
    RadioValue r;
    r.n = uint64_t(v);
    return r;
  }
  static RadioValue real(float v) {
    RadioValue r;
    r.f = v;
    return r;
  }
  static RadioValue text(const std::string &v) {
    RadioValue r;
    r.s = v;
    return r;
  }
  bool operator==(const RadioValue &o) const { return n == o.n && f == o.f && s == o.s && ns == o.ns && ss == o.ss; }
  bool operator!=(const RadioValue &o) const { return !(*this == o); }
};
inline RadioValue radioGet(const std::string &section, const RadioField &f) {
  RadioValue r;
  std::vector<PbPiece> v;
  pbSplit(f.parent ? pbSub(section, f.parent) : section, v);
  for (auto &p : v) {
    if (p.num != f.num) {
      continue;
    }
    if (f.many && f.type == FT_UINT) {
      if (p.wire == 2) {
        PbIn in(p.data.data(), p.data.size());
        while (in.p < in.e) {
          r.ns.push_back(in.vi());
        }
      } else {
        r.ns.push_back(p.val);
      }
    } else if (f.many) {
      r.ss.push_back(p.data);
    } else if (f.type == FT_FLOAT) {
      uint32_t x = p.val;
      memcpy(&r.f, &x, 4);
    } else if (p.wire == 2) {
      r.s = p.data;
    } else {
      r.n = p.val;
    }
  }
  return r;
}
inline std::string radioSet(const std::string &section, const RadioField &f, const RadioValue &v) {
  PbOut o;
  if (f.many && f.type == FT_UINT) {
    PbOut list;
    for (uint64_t x : v.ns) {
      list.vi(x);
    }
    if (v.ns.size()) {
      o.s(f.num, list.b);
    }
  } else if (f.many) {
    for (auto &x : v.ss) {
      o.s(f.num, x);
    }
  } else if (f.type == FT_FLOAT) {
    uint32_t x;
    memcpy(&x, &v.f, 4);
    if (x) {
      o.f32(f.num, x);
    }
  } else if (f.type == FT_FIXED) {
    if (v.n) {
      o.f32(f.num, v.n);
    }
  } else if (f.type == FT_TEXT || f.type == FT_BYTES || f.type == FT_OTHER) {
    if (v.s.size()) {
      o.s(f.num, v.s);
    }
  } else if (v.n) {
    o.u(f.num, v.n);
  }
  if (!f.parent) {
    return pbReplace(section, f.num, o.b);
  }
  PbOut sub;
  sub.s(f.parent, pbReplace(pbSub(section, f.parent), f.num, o.b));
  return pbReplace(section, f.parent, sub.b);
}

// ---------------------------------------------------------------- places: the sections, then eight channels, then the names
constexpr int SLOT_CHANNEL = RADIO_SECTION_COUNT, SLOT_OWNER = SLOT_CHANNEL + 8, SLOT_COUNT = SLOT_OWNER + 1;
constexpr RadioField CH_FIELDS[] = {
    {0, 2, 3, FT_TEXT, false, 11, nullptr, 0, "name", "Name"},
    {0, 2, 2, FT_BYTES, false, 32, nullptr, 0, "psk", "Key"},
    {0, 0, 3, FT_UINT, false, 2, nullptr, 0, "role", "In use"},
    {0, 2, 7, FT_OTHER, false, 0, nullptr, 0, "module_settings", "Position and mute"},
    {0, 2, 5, FT_BOOL, false, 32, nullptr, 0, "uplink_enabled", "To MQTT"},
    {0, 2, 6, FT_BOOL, false, 32, nullptr, 0, "downlink_enabled", "From MQTT"},
    {0, 2, 4, FT_FIXED, false, 32, nullptr, 0, "id", "ID"},
};
constexpr RadioField OWNER_FIELDS[] = {
    {0, 0, 2, FT_TEXT, false, 39, nullptr, 0, "long_name", "Long name"},
    {0, 0, 3, FT_TEXT, false, 4, nullptr, 0, "short_name", "Short name"},
    {0, 0, 6, FT_BOOL, false, 32, nullptr, 0, "is_licensed", "Licensed (ham) mode"},
};
enum { CH_NAME, CH_KEY, CH_ROLE, CH_MODULE, CH_UP, CH_DOWN, CH_ID };
enum { OWNER_LONG, OWNER_SHORT, OWNER_LICENSED };
enum { ROLE_OFF, ROLE_PRIMARY, ROLE_SECONDARY };
constexpr RadioField IN_MODULE_PRECISION{0, 0, 1, FT_UINT, false, 32, nullptr, 0, "position_precision", ""};
constexpr RadioField IN_MODULE_MUTED{0, 0, 2, FT_BOOL, false, 32, nullptr, 0, "is_muted", ""};

inline int radioSection(const char *name, RadioKind kind) {
  for (int i = 0; i < RADIO_SECTION_COUNT; i++) {
    if (RADIO_SECTIONS[i].kind == kind && !strcmp(RADIO_SECTIONS[i].name, name)) {
      return i;
    }
  }
  return -1;
}
inline const RadioField *radioField(int section, const char *name) {
  for (auto &f : RADIO_FIELDS) {
    if (f.section == section && !strcmp(f.name, name)) {
      return &f;
    }
  }
  return nullptr;
}
inline std::vector<const RadioField *> slotFields(int slot) {
  std::vector<const RadioField *> v;
  if (slot == SLOT_OWNER) {
    for (auto &f : OWNER_FIELDS) {
      v.push_back(&f);
    }
  } else if (slot >= SLOT_CHANNEL) {
    for (auto &f : CH_FIELDS) {
      v.push_back(&f);
    }
  } else {
    for (auto &f : RADIO_FIELDS) {
      if (f.section == slot) {
        v.push_back(&f);
      }
    }
  }
  return v;
}

// ---------------------------------------------------------------- what may never be changed from here, and why
constexpr const char *LOCK_WIRE = "Changing this would cut NOMAD off from the radio.";
constexpr const char *LOCK_PINS = "Pin numbers are fixed by NOMAD's wiring. A wrong one would cut the radio off.";
constexpr const char *LOCK_POWER = "The radio's own Wi-Fi and Bluetooth need extra current. Locked until that is measured on the real phone.";
constexpr const char *LOCK_MANAGED = "Managed mode would lock NOMAD out of the radio's settings.";
constexpr const char *LOCK_LAW = "Only allowed with a ham license, or not at all.";
constexpr const char *LOCK_GPS = "NOMAD gives the radio its position.";
constexpr const char *LOCK_KEY = "This is the radio's identity. NOMAD never shows or changes it.";
constexpr const char *LOCK_PUBLIC = "Made from the radio's private key.";
constexpr const char *LOCK_CHIP = "This would turn the mesh off.";

inline const char *lockReason(int slot, const RadioField &f) {
  if (slot == SLOT_OWNER) {
    return &f == &OWNER_FIELDS[OWNER_LICENSED] ? LOCK_LAW : nullptr;
  }
  if (slot >= SLOT_CHANNEL) {
    return nullptr;
  }
  const RadioSection &s = RADIO_SECTIONS[slot];
  std::string n = f.name, sec = s.name;
  auto has = [&](const char *t) { return n.find(t) != std::string::npos; };
  if (sec == "serial" || (sec == "security" && n == "serial_enabled")) {
    return LOCK_WIRE;
  }
  if (sec == "network" || sec == "bluetooth" || (sec == "paxcounter" && n == "enabled")) {
    return LOCK_POWER;
  }
  if (has("gpio") || has("_pin") || (sec == "audio" && has("i2s_")) || n == "output" || n == "output_vibra" || n == "output_buzzer" || has("pin_access")) {
    return LOCK_PINS;
  }
  if (n == "is_managed") {
    return LOCK_MANAGED;
  }
  if (n == "override_frequency" || n == "override_duty_cycle") {
    return LOCK_LAW;
  }
  if (sec == "position" && n == "gps_mode") {
    return LOCK_GPS;
  }
  if (n == "private_key") {
    return LOCK_KEY;
  }
  if (n == "public_key") {
    return LOCK_PUBLIC;
  }
  if (n == "serial_hal_only") {
    return LOCK_CHIP;
  }
  return nullptr;
}
// Not locked, but worth a warning next to the setting.
inline const char *fieldNote(int slot, const RadioField &f) {
  if (slot >= SLOT_CHANNEL) {
    return nullptr;
  }
  std::string n = std::string(RADIO_SECTIONS[slot].name) + "." + f.name;
  if (n == "device.role") {
    return "Tracker and sensor roles can make the radio sleep. It then stops answering NOMAD.";
  }
  if (n == "power.is_power_saving") {
    return "On: the radio may sleep, and then it stops answering NOMAD.";
  }
  if (n == "lora.tx_enabled") {
    return "Off: this radio can't send anything.";
  }
  if (n == "position.fixed_position") {
    return "On: the radio ignores the position NOMAD gives it.";
  }
  return nullptr;
}
inline bool fieldSecret(int slot, const RadioField &f) {
  std::string n = f.name;
  return n == "private_key" || n == "psk" || n == "wifi_psk" || n == "password" || (slot < SLOT_CHANNEL && n == "fixed_pin");
}

// ----------------------------------------------------------------
class RadioConfig {
 public:
  enum Step : uint8_t { IDLE, READING, SENDING, RESTARTING, SAVED, DIFFERENT, FAILED } step = IDLE;
  struct Diff {
    int slot;
    const RadioField *f;
    RadioValue want, got;
  };
  std::vector<Diff> diffs;                              // after DIFFERENT
  bool refused = false;                                 // the radio said no to a part of it
  bool overdue = false;                                 // not back after 60 seconds. NOMAD keeps looking
  std::string why;                                      // after FAILED, in plain words
  std::string version;                                  // of the radio's firmware
  std::function<void()> onKnown;                        // a full set of settings has arrived: save lastKnown()

  explicit RadioConfig(MeshClient &m) : mesh(m) {
    mesh.onSettings = [this](int field, const std::string &d) { arrived(field, d); };
    mesh.onAdmin = [this](const std::string &d) { answered(d); };
    mesh.onRefused = [this](uint32_t id, int) {
      if (std::find(sent_.begin(), sent_.end(), id) != sent_.end()) {
        refused = true;
      }
    };
  }

  // ---- what is known
  bool live() const { return live_; }                   // read from the radio since it last came on. If not, these are the last known settings
  bool known(int slot) const { return got_[slot]; }
  bool complete() const {
    for (int i = 0; i < SLOT_COUNT; i++) {
      if (!got_[i] && !(i < RADIO_SECTION_COUNT && RADIO_SECTIONS[i].kind == RS_MODULE)) {
        return false;                                   // an older radio may not have every module
      }
    }
    return true;
  }
  RadioValue value(int slot, const RadioField &f) const { return radioGet(edited(slot), f); }
  RadioValue original(int slot, const RadioField &f) const { return radioGet(have_[slot], f); }
  bool changed(int slot, const RadioField &f) const { return edits_.count({slot, &f}) != 0; }
  bool changed() const { return !edits_.empty(); }
  int channelRole(int c) const { return got_[SLOT_CHANNEL + c] ? value(SLOT_CHANNEL + c, CH_FIELDS[CH_ROLE]).n : 0; }
  int txPower() const { return got_[lora_] ? int(int64_t(value(lora_, *power_).n)) : 22; }
  bool powerBad() const { return got_[lora_] && powerWrong(have_[lora_]); }

  // Why nothing can be changed at all right now, or nullptr.
  const char *readOnly() const {
    if (!live_ || !complete()) {
      return "Turn on the mesh switch to change settings.";
    }
    if (original(security_, *managed_).n) {
      return "This radio is in managed mode, so NOMAD can't change it.";
    }
    if (busy()) {
      return "Saving.";
    }
    return nullptr;
  }
  // Why the Advanced page can't be edited, or nullptr. Its fields come from one version, and were tested with that and the few before it.
  const char *advancedReadOnly() const {
    if (const char *r = readOnly()) {
      return r;
    }
    int a = 0, b = 0, c = 0;
    if (sscanf(version.c_str(), "%d.%d.%d", &a, &b, &c) != 3 || a != 2 || b != 7 || c < 20 || c > 26) {
      return "NOMAD was tested with radio firmware 2.7.20 to 2.7.26. This radio has another version, so these can only be read.";
    }
    return nullptr;
  }
  bool busy() const { return step == READING || step == SENDING || step == RESTARTING; }

  // ---- editing. Nothing is sent until save(). Returns nullptr, or why the value can't be used.
  const char *set(int slot, const RadioField &f, const RadioValue &v) {
    if (const char *r = readOnly()) {
      return r;
    }
    if (const char *r = lockReason(slot, f)) {
      return r;
    }
    if (const char *r = checkValue(slot, f, v)) {
      return r;
    }
    if (radioGet(have_[slot], f) == v) {
      edits_.erase({slot, &f});
    } else {
      edits_[{slot, &f}] = v;
    }
    return nullptr;
  }
  void cancel() {
    if (!busy()) {
      edits_.clear();
      restoring_ = false;
      step = IDLE;
    }
  }
  // The README's values. Names, channels and keys stay. The country is only set when asked, because it must match where the radio is.
  void restoreNomad(bool region) {
    if (readOnly()) {
      return;
    }
    edits_.clear();
    restoring_ = true;
    for (auto &r : readme()) {
      if (r.f != region_ || region) {
        if (radioGet(have_[r.slot], *r.f) != r.v) {
          edits_[{r.slot, r.f}] = r.v;
        }
      }
    }
  }
  // After DIFFERENT: ask for what the radio had before. Too much power is never asked for again.
  void useOldValues() {
    if (busy() || old_.empty()) {
      return;
    }
    edits_.clear();
    restoring_ = false;
    for (auto &o : old_) {
      for (const RadioField *f : slotFields(o.first)) {
        RadioValue was = radioGet(o.second, *f);
        if (was != radioGet(have_[o.first], *f) && !lockReason(o.first, *f) && !checkValue(o.first, *f, was)) {
          edits_[{o.first, f}] = was;
        }
      }
    }
    step = IDLE;
  }
  // Does the save change something every other radio on the mesh must match?
  bool changesMesh() const {
    for (auto &e : edits_) {
      std::string n = e.first.f->name;
      if (e.first.slot == lora_ && (e.first.f == region_ || n == "modem_preset" || n == "use_preset" || n == "bandwidth" || n == "spread_factor" || n == "coding_rate" || n == "frequency_offset" || n == "channel_num")) {
        return true;
      }
      if (e.first.slot >= SLOT_CHANNEL && e.first.slot < SLOT_OWNER && (e.first.f == &CH_FIELDS[CH_KEY] || e.first.f == &CH_FIELDS[CH_NAME])) {
        return true;                                    // the radio channel is picked from the first channel's name
      }
    }
    return false;
  }
  bool save(uint32_t ms) {
    why.clear();
    if (edits_.empty()) {
      return false;
    }
    if (const char *r = readOnly()) {
      return fail(r);
    }
    for (auto &e : edits_) {                            // check everything first, so a bad value stops the save before anything is sent
      if (std::string r = refuse(e.first.slot, have_[e.first.slot], apply(e.first.slot, have_[e.first.slot])); r.size()) {
        return fail(r);
      }
    }
    refused = overdue = false;
    diffs.clear();
    old_.clear();
    want_.clear();
    sent_.clear();
    todo_.clear();
    for (auto &e : edits_) {
      if (std::find(todo_.begin(), todo_.end(), e.first.slot) == todo_.end()) {
        todo_.push_back(e.first.slot);
      }
    }
    at_ = 0;
    step = READING;
    askAgain_ = 0;
    ask(ms);
    return true;
  }
  // The wire to the radio went dead, or came back.
  void power(bool on, uint32_t) {
    live_ = false;
    std::fill(fresh_, fresh_ + SLOT_COUNT, false);
    if (on) {
      return;
    }
    if (step == READING) {
      fail("The radio went off. Nothing was changed.");
    } else if (step == SENDING) {
      step = RESTARTING;                                // unknown how far it got: look when it is back
    }
    if (step == RESTARTING) {
      restarted_ = true;
    }
  }
  // Call every loop.
  void tick(uint32_t ms) {
    if (mesh.restarts != restarts_) {
      restarts_ = mesh.restarts;
      restarted_ = true;
    }
    if (mesh.synced && mesh.syncs != syncs_) {          // everything has been read
      syncs_ = mesh.syncs;
      live_ = true;
      if (onKnown && complete()) {
        onKnown();
      }
      if (step == RESTARTING && (restarted_ || ms - sentAt_ > QUIET_MS)) {
        compare();
      }
    }
    if (step == READING && ms - sentAt_ > 3000) {
      if (++askAgain_ > 3) {
        fail("The radio didn't answer. Nothing was changed.");
      } else {
        ask(ms);
      }
    } else if (step == READING && readDone_) {
      readDone_ = false;
      askAgain_ = 0;
      if (++at_ < todo_.size()) {
        ask(ms);
      } else {
        begin(ms);
      }
    } else if (step == SENDING && ms - sentAt_ > 200) {
      sendNext(ms);
    } else if (step == RESTARTING) {
      if (!overdue && ms - commitAt_ > 60000) {
        overdue = true;
      }
      if (!restarted_ && ms - sentAt_ > QUIET_MS && !asked_) {
        asked_ = true;                                  // it did not restart, so just read everything again
        mesh.connect();
      }
    }
  }

  // ---- the last known settings, kept for when the mesh switch is off. No keys and no passwords.
  std::string lastKnown() const {
    std::string o = "NRC1";
    auto put = [&](const std::string &s) {
      o += char(s.size() & 255);
      o += char(s.size() >> 8);
      o += s;
    };
    put(version);
    for (int i = 0; i < SLOT_COUNT; i++) {
      std::string s = got_[i] ? have_[i] : "";
      for (const RadioField *f : slotFields(i)) {
        if (fieldSecret(i, *f)) {
          s = radioSet(s, *f, RadioValue());
        }
      }
      put(s);
    }
    return o;
  }
  void loadLastKnown(const std::string &d) {
    size_t p = 4;
    auto take = [&](std::string &s) {
      if (p + 2 > d.size()) {
        return false;
      }
      size_t n = uint8_t(d[p]) | uint8_t(d[p + 1]) << 8;
      p += 2;
      if (p + n > d.size()) {
        return false;
      }
      s = d.substr(p, n);
      p += n;
      return true;
    };
    if (live_ || d.compare(0, 4, "NRC1") || !take(version)) {
      return;
    }
    for (int i = 0; i < SLOT_COUNT; i++) {
      if (!take(have_[i])) {
        return;
      }
      got_[i] = true;
    }
  }
  void forget() {                                       // NOMAD's reset. The radio keeps its settings
    for (int i = 0; i < SLOT_COUNT; i++) {
      have_[i].clear();
      got_[i] = false;
    }
    live_ = false;
  }

  // ---- channels
  int freeChannel() const {
    for (int i = 1; i < 8; i++) {
      if (channelRole(i) == ROLE_OFF) {
        return i;
      }
    }
    return -1;
  }
  const char *addChannel(int c, const std::string &name, const std::string &key) {
    int slot = SLOT_CHANNEL + c;
    const char *r = set(slot, CH_FIELDS[CH_NAME], RadioValue::text(name));
    r = r ? r : set(slot, CH_FIELDS[CH_KEY], RadioValue::text(key));
    r = r ? r : set(slot, CH_FIELDS[CH_MODULE], RadioValue());                           // no position sharing until it is turned on
    return r ? r : set(slot, CH_FIELDS[CH_ROLE], RadioValue::num(ROLE_SECONDARY));
  }
  // The other channels keep their places, because messages are stored by place.
  const char *removeChannel(int c) {
    if (c == 0) {
      return "The first channel can't be removed.";
    }
    int slot = SLOT_CHANNEL + c;
    for (int f : {CH_NAME, CH_KEY, CH_MODULE, CH_UP, CH_DOWN, CH_ID, CH_ROLE}) {
      if (const char *r = set(slot, CH_FIELDS[f], RadioValue())) {
        return r;
      }
    }
    return nullptr;
  }
  uint32_t precision(int c) const { return radioGet(value(SLOT_CHANNEL + c, CH_FIELDS[CH_MODULE]).s, IN_MODULE_PRECISION).n; }
  bool muted(int c) const { return radioGet(value(SLOT_CHANNEL + c, CH_FIELDS[CH_MODULE]).s, IN_MODULE_MUTED).n; }
  const char *setPrecision(int c, uint32_t bits) {      // 0: not shared. 32: exact
    std::string m = value(SLOT_CHANNEL + c, CH_FIELDS[CH_MODULE]).s;
    return set(SLOT_CHANNEL + c, CH_FIELDS[CH_MODULE], RadioValue::text(radioSet(m, IN_MODULE_PRECISION, RadioValue::num(std::min<uint32_t>(bits, 32)))));
  }
  const char *setMuted(int c, bool on) {
    std::string m = value(SLOT_CHANNEL + c, CH_FIELDS[CH_MODULE]).s;
    return set(SLOT_CHANNEL + c, CH_FIELDS[CH_MODULE], RadioValue::text(radioSet(m, IN_MODULE_MUTED, RadioValue::num(on))));
  }
  std::string newKey() {                                // 256 random bits
    std::string k;
    for (int i = 0; i < 8; i++) {
      uint32_t r = mesh.rnd();
      k.append((const char *)&r, 4);
    }
    return k;
  }
  // The link other Meshtastic apps read from a QR code. It holds the channel's key.
  std::string channelLink(int c) const {
    PbOut set, lora;
    set.s(1, pbSub(edited(SLOT_CHANNEL + c), 2));
    for (const char *n : {"use_preset", "modem_preset", "bandwidth", "spread_factor", "coding_rate", "region", "hop_limit"}) {
      const RadioField *f = radioField(lora_, n);
      lora.b = radioSet(lora.b, *f, value(lora_, *f));
    }
    set.s(2, lora.b);
    return "https://meshtastic.org/e/?add=true#" + base64(set.b, true);
  }
  static std::string base64(const std::string &s, bool url) {
    const char *t = url ? "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_" : "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (size_t i = 0; i < s.size(); i += 3) {
      size_t left = std::min<size_t>(3, s.size() - i);
      uint32_t v = uint8_t(s[i]) << 16 | (left > 1 ? uint8_t(s[i + 1]) << 8 : 0) | (left > 2 ? uint8_t(s[i + 2]) : 0);
      for (size_t k = 0; k <= left; k++) {
        o += t[v >> (18 - 6 * k) & 63];
      }
      for (size_t k = left; k < 3 && !url; k++) {
        o += '=';
      }
    }
    return o;
  }
  static bool unbase64(const std::string &s, std::string &out) {
    out.clear();
    uint32_t v = 0;
    int bits = 0;
    for (char c : s) {
      int x = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 71 : c >= '0' && c <= '9' ? c + 4 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
      if (c == '=' || c == ' ') {
        continue;
      }
      if (x < 0) {
        return false;
      }
      v = v << 6 | x;
      bits += 6;
      if (bits >= 8) {
        bits -= 8;
        out += char(v >> bits);
      }
    }
    return true;
  }

  // The last gate before the wire: `out` may differ from what the radio just sent only where that is allowed. Empty means fine.
  std::string refuse(int slot, const std::string &now, const std::string &out) const {
    std::vector<PbPiece> v;
    if (!pbSplit(out, v)) {
      return "NOMAD made a mistake with this setting. Nothing was sent.";
    }
    for (const RadioField *f : slotFields(slot)) {
      const char *r = lockReason(slot, *f);
      if (!r) {
        continue;
      }
      RadioValue to = radioGet(out, *f);
      if (to == radioGet(now, *f)) {
        continue;
      }
      bool fixed = false;
      for (auto &x : readme()) {
        fixed |= restoring_ && x.slot == slot && x.f == f && x.v == to;
      }
      if (!fixed) {
        return r;
      }
    }
    if (slot == lora_ && powerWrong(out)) {
      return "Transmit power must be 1 to 22. Set it to 22 first.";
    }
    if (out.size() > 220) {
      return "These settings are too long for the radio.";
    }
    return "";
  }

 private:
  struct Key {
    int slot;
    const RadioField *f;
    bool operator<(const Key &o) const { return slot != o.slot ? slot < o.slot : f < o.f; }
  };
  struct Readme {
    int slot;
    const RadioField *f;
    RadioValue v;
  };
  static constexpr uint32_t QUIET_MS = 12000;           // the radio restarts 5 to 7 seconds after a save, if it does
  MeshClient &mesh;
  std::string have_[SLOT_COUNT];
  bool got_[SLOT_COUNT] = {}, fresh_[SLOT_COUNT] = {};
  std::map<Key, RadioValue> edits_;
  std::map<int, std::string> old_, want_;
  std::vector<int> todo_;
  std::vector<uint32_t> sent_;
  size_t at_ = 0;
  bool live_ = false, readDone_ = false, restarted_ = false, restoring_ = false, asked_ = false;
  int askAgain_ = 0;
  uint32_t sentAt_ = 0, commitAt_ = 0, restarts_ = 0, syncs_ = 0;
  int lora_ = radioSection("lora", RS_CONFIG), security_ = radioSection("security", RS_CONFIG);
  const RadioField *power_ = radioField(lora_, "tx_power"), *region_ = radioField(lora_, "region"), *managed_ = radioField(security_, "is_managed");

  bool powerWrong(const std::string &lora) const {
    int64_t p = radioGet(lora, *power_).n;
    return p < 1 || p > 22;
  }
  std::vector<Readme> readme() const {
    int pos = radioSection("position", RS_CONFIG), bt = radioSection("bluetooth", RS_CONFIG), disp = radioSection("display", RS_CONFIG), ser = radioSection("serial", RS_MODULE);
    auto r = [](int s, const char *n, int64_t v) { return Readme{s, radioField(s, n), RadioValue::num(v)}; };
    return {r(lora_, "region", 1), r(lora_, "tx_power", 22), r(pos, "gps_mode", 2), r(bt, "enabled", 0), r(disp, "screen_on_secs", 10),
            r(ser, "enabled", 1), r(ser, "mode", 2), r(ser, "baud", 11), r(ser, "rxd", 44), r(ser, "txd", 43)};
  }
  const char *checkValue(int slot, const RadioField &f, const RadioValue &v) const {
    if (slot == lora_ && &f == power_ && (int64_t(v.n) < 1 || int64_t(v.n) > 22)) {
      return "Transmit power must be 1 to 22.";
    }
    if (slot == lora_ && !strcmp(f.name, "hop_limit") && v.n > 7) {
      return "Hop limit must be 0 to 7.";
    }
    if (f.type == FT_ENUM) {
      for (int i = 0; i < f.choiceCount; i++) {
        if (f.choices[i].value == int64_t(v.n)) {
          return nullptr;
        }
      }
      return "Not one of the choices.";
    }
    if (f.type == FT_BOOL && v.n > 1) {
      return "On or off only.";
    }
    if (f.type == FT_UINT && !f.many && f.limit < 32 && v.n >> f.limit) {
      return "That number is too big.";
    }
    if (f.type == FT_UINT && !f.many && v.n > 0xFFFFFFFFu && strcmp(f.name, "powermon_enables")) {
      return "That number is too big.";
    }
    if (f.type == FT_INT) {
      int64_t top = int64_t(1) << (f.limit - 1), x = int64_t(v.n);
      if (x < -top || x >= top) {
        return "That number is too big.";
      }
    }
    if (f.type == FT_FLOAT && !(v.f > -1e6f && v.f < 1e6f)) {
      return "That number is too big.";
    }
    if (f.type == FT_TEXT && !utf8(v.s)) {
      return "That text has broken characters.";
    }
    if (f.type == FT_OTHER && v.s.size()) {             // only position and mute may differ. The rest must be what the radio sent
      auto rest = [](const std::string &m) { return pbReplace(pbReplace(m, 1, ""), 2, ""); };
      std::vector<PbPiece> inside;
      bool good = pbSplit(v.s, inside) && rest(v.s) == rest(radioGet(have_[slot], f).s);
      for (auto &p : inside) {
        good &= p.num > 2 || p.wire == 0;
      }
      if (!good) {
        return "NOMAD made a mistake with this setting.";
      }
    }
    if (f.type == FT_TEXT && v.s.size() > f.limit) {
      return "That is too long.";
    }
    if (slot == SLOT_OWNER && f.type == FT_TEXT && v.s.find_first_not_of(" \t") == std::string::npos) {
      return "A name needs at least one letter or digit.";
    }
    if (&f == &CH_FIELDS[CH_KEY] && v.s.size() > 1 && v.s.size() != 16 && v.s.size() != 32) {
      return "A key is 16 or 32 bytes.";
    }
    if (f.many && f.type == FT_BYTES) {
      if (v.ss.size() > 3) {
        return "Three at most.";
      }
      for (auto &k : v.ss) {
        if (k.size() != 32) {
          return "An admin key is 32 bytes.";
        }
      }
    }
    if (f.many && f.type == FT_UINT && v.ns.size() > 3) {
      return "Three at most.";
    }
    return nullptr;
  }
  static bool utf8(const std::string &s) {
    for (size_t i = 0; i < s.size();) {
      uint8_t c = s[i++];
      int more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
      if (more < 0 || i + more > s.size() || !c) {
        return false;
      }
      uint8_t next = more ? s[i] : 0;
      if ((c == 0xE0 && next < 0xA0) || (c == 0xED && next > 0x9F) || (c == 0xF0 && next < 0x90) || (c == 0xF4 && next > 0x8F)) {
        return false;
      }
      while (more--) {
        if ((uint8_t(s[i++]) & 0xC0) != 0x80) {
          return false;
        }
      }
    }
    return true;
  }
  std::string apply(int slot, std::string raw) const {
    for (auto &e : edits_) {
      if (e.first.slot == slot) {
        raw = radioSet(raw, *e.first.f, e.second);
      }
    }
    if (slot >= SLOT_CHANNEL && slot < SLOT_OWNER) {    // an empty channel arrives without its number
      static constexpr RadioField INDEX{0, 0, 1, FT_INT, false, 8, nullptr, 0, "index", ""};
      raw = radioSet(raw, INDEX, RadioValue::num(slot - SLOT_CHANNEL));
    }
    return raw;
  }
  std::string edited(int slot) const { return apply(slot, have_[slot]); }
  bool fail(const std::string &s) {
    why = s;
    step = FAILED;
    return false;
  }

  // ---- talking to the radio
  void store(int slot, const std::string &raw) {
    have_[slot] = raw;
    got_[slot] = fresh_[slot] = true;
  }
  int storeSection(RadioKind kind, const std::string &d) {
    std::vector<PbPiece> v;
    if (!pbSplit(d, v)) {
      return -1;
    }
    for (auto &p : v) {
      for (int i = 0; i < RADIO_SECTION_COUNT; i++) {
        if (RADIO_SECTIONS[i].kind == kind && RADIO_SECTIONS[i].num == p.num && p.wire == 2) {
          store(i, p.data);
          return i;
        }
      }
    }
    return -1;
  }
  int storeChannel(const std::string &d) {
    PbIn in(d.data(), d.size());
    int idx = 0;
    while (in.next()) {
      if (in.field == 1) {
        idx = in.val;
      }
    }
    if (idx < 0 || idx > 7) {
      return -1;
    }
    store(SLOT_CHANNEL + idx, d);
    return SLOT_CHANNEL + idx;
  }
  // From the full read-out that follows every connect().
  void arrived(int field, const std::string &d) {
    if (field == 5) {
      storeSection(RS_CONFIG, d);
    } else if (field == 9) {
      storeSection(RS_MODULE, d);
    } else if (field == 10) {
      storeChannel(d);
    } else if (field == 13) {
      version = pbSub(d, 1);
    } else if (field == 4) {
      store(SLOT_OWNER, d);
    }
  }
  void answered(const std::string &d) {
    int slot = -1;
    std::vector<PbPiece> v;
    if (!pbSplit(d, v)) {
      return;
    }
    for (auto &p : v) {
      if (p.wire != 2) {
        continue;
      }
      if (p.num == 2) {
        slot = storeChannel(p.data);
      } else if (p.num == 4) {
        store(SLOT_OWNER, p.data);
        slot = SLOT_OWNER;
      } else if (p.num == 6) {
        slot = storeSection(RS_CONFIG, p.data);
      } else if (p.num == 8) {
        slot = storeSection(RS_MODULE, p.data);
      }
    }
    if (step == READING && at_ < todo_.size() && slot == todo_[at_]) {
      readDone_ = true;
    }
  }
  void ask(uint32_t ms) {
    int slot = todo_[at_];
    PbOut o;
    if (slot == SLOT_OWNER) {
      o.u(3, 1);
    } else if (slot >= SLOT_CHANNEL) {
      o.u(1, slot - SLOT_CHANNEL + 1);
    } else {
      o.u(RADIO_SECTIONS[slot].kind == RS_CONFIG ? 5 : 7, RADIO_SECTIONS[slot].num - 1);
    }
    readDone_ = false;
    sentAt_ = ms;
    mesh.sendAdmin(o.b);
  }
  void begin(uint32_t ms) {
    for (int slot : todo_) {                            // checked once more, against what the radio says it has right now
      old_[slot] = have_[slot];
      want_[slot] = apply(slot, have_[slot]);
      if (std::string r = refuse(slot, have_[slot], want_[slot]); r.size()) {
        fail(r);
        return;
      }
    }
    step = SENDING;
    at_ = 0;
    restarted_ = asked_ = false;
    PbOut o;
    o.u(64, 1);
    sentAt_ = ms;
    sent_.push_back(mesh.sendAdmin(o.b));
  }
  void sendNext(uint32_t ms) {
    PbOut o;
    sentAt_ = ms;
    if (at_ < todo_.size()) {
      int slot = todo_[at_++];
      if (slot == SLOT_OWNER) {
        o.s(32, want_[slot]);
      } else if (slot >= SLOT_CHANNEL) {
        o.s(33, want_[slot]);
      } else {
        PbOut section;
        section.s(RADIO_SECTIONS[slot].num, want_[slot]);
        o.s(RADIO_SECTIONS[slot].kind == RS_CONFIG ? 34 : 35, section.b);
      }
      sent_.push_back(mesh.sendAdmin(o.b));
      return;
    }
    o.u(65, 1);
    commitAt_ = ms;
    step = RESTARTING;
    std::fill(fresh_, fresh_ + SLOT_COUNT, false);
    sent_.push_back(mesh.sendAdmin(o.b));
  }
  // The radio is back and has told everything. Is it what was asked for?
  void compare() {
    diffs.clear();
    for (auto &w : want_) {
      for (const RadioField *f : slotFields(w.first)) {
        RadioValue a = radioGet(w.second, *f), b = radioGet(have_[w.first], *f);
        if (a != b || !fresh_[w.first]) {
          diffs.push_back({w.first, f, a, b});
        }
      }
    }
    edits_.clear();
    restoring_ = false;
    overdue = false;
    step = diffs.empty() ? SAVED : DIFFERENT;
  }
};
}  // namespace nomad
