// Settings for the u-blox NEO-F10N. Sent at every start, to its working memory only, so a power cut always brings back the factory settings. The one exception is GainSetup, below.
// Keys: u-blox F10 SPG 6.00 interface description (UBX-23002975). GPS L5 health setting: application note UBX-21038688.
#pragma once
#include <cstdint>
#include <algorithm>
#include <initializer_list>
#include <utility>
#include <vector>
namespace nomad {
inline std::vector<uint8_t> ubxFrame(uint8_t cls, uint8_t id, const std::vector<uint8_t> &p) {
  std::vector<uint8_t> f{0xB5, 0x62, cls, id, uint8_t(p.size()), uint8_t(p.size() >> 8)}; f.insert(f.end(), p.begin(), p.end()); uint8_t a = 0, b = 0; for (size_t i = 2; i < f.size(); i++) a += f[i], b += a; f.push_back(a); f.push_back(b); return f;
}
inline std::vector<uint8_t> ubxSet(std::initializer_list<std::pair<uint32_t, uint32_t>> kv) {                     // UBX-CFG-VALSET, layer 1 = RAM
  std::vector<uint8_t> p{0, 1, 0, 0}; for (auto &i : kv) { for (int s = 0; s < 32; s += 8) p.push_back(i.first >> s); static const int L[] = {0, 1, 1, 2, 4}; for (int n = L[std::min<uint32_t>(4, i.first >> 28 & 7)], s = 0; n--; s += 8) p.push_back(i.second >> s); } return ubxFrame(0x06, 0x8A, p);
}
// The second GPS band (L5) is still marked "not yet operational" by the satellites. This tells the receiver to trust it whenever the same satellite's first band is healthy.
inline std::vector<uint8_t> gpsUseL5(bool on) { return ubxSet({{0x10320001, on}}); }
// How the person moves. The receiver uses it to tell a real movement from noise. 0 is right for both car and foot.
struct GpsMove { uint8_t value; const char *name, *about; };
constexpr GpsMove GPS_MOVES[] = {{0, "Any way", "Right for most people."}, {3, "Walking", "Smoother when you are slow. Wrong in a car."}, {4, "By car", "Expects no jumps up or down."}, {5, "By boat", "Expects you to be at the height of the sea."}, {6, "By aircraft", "Allows climbing and fast turns."}, {2, "Standing still", "For a NOMAD that stays in one place."}};
// Which satellites to use. The United States' own (GPS) always stay on, because the receiver needs one complete system and NOMAD's second signal is theirs.
struct GpsSystem { uint32_t key; const char *name, *about; };
constexpr GpsSystem GPS_SYSTEMS[] = {{0x10310021, "Europe (Galileo)", "Worldwide."}, {0x10310022, "China (BeiDou)", "Worldwide."}, {0x10310024, "Japan (QZSS)", "Only in and around Japan and Australia."}, {0x10310026, "India (NavIC)", "Only in and around India."}, {0x10310020, "Corrections (SBAS)", "Satellites that send corrections, for more exact positions."}};
constexpr uint8_t GPS_USUAL = 1 | 2 | 16;                 // one bit for each of GPS_SYSTEMS, as the receiver leaves the factory
inline std::vector<uint8_t> gpsSystems(uint8_t on) { return ubxSet({{0x1031001f, 1}, {GPS_SYSTEMS[0].key, on & 1}, {GPS_SYSTEMS[1].key, on >> 1 & 1}, {GPS_SYSTEMS[2].key, on >> 2 & 1}, {GPS_SYSTEMS[3].key, on >> 3 & 1}, {GPS_SYSTEMS[4].key, on >> 4 & 1}}); }
// A change of systems restarts the receiver's search, so it is sent only when it differs from what the receiver has.
struct GpsSystemsSetup {
  uint8_t has = GPS_USUAL;
  uint32_t at = 0;
  bool due(uint8_t want, uint32_t ms) {                   // ask when the receiver is known to listen. True: send gpsSystems(want) now
    if (want == has || (at && ms - at < 1000)) {          // after a change the receiver doesn't listen for half a second
      return false;
    }
    has = want;
    at = ms ? ms : 1;
    return true;
  }
  void restarted(uint32_t ms) {                           // it may have lost everything. Not believed right after a change, which makes it silent for a moment too
    if (!at || ms - at > 600000) {
      has = GPS_USUAL;
    }
  }
};
inline std::vector<uint8_t> gpsMessages(uint8_t move = 0) { return ubxSet({{0x209100bb, 1}, {0x209100ac, 1}, {0x209100d4, 1}, {0x209100ca, 0}, {0x209100c0, 0}, {0x209100c5, 0}, {0x209100b1, 0}, {0x20110021, move}}); }   // GGA, RMC and GST (accuracy) on; the rest off; how the person moves
// The GPS antenna's own amplifier gives 28 dB. The receiver takes up to 25 dB as it leaves the factory, and up to 35 dB in its low-gain mode.
// That mode only starts with a hardware reset, so it has to be in the receiver's flash. NOMAD reads it at every start, and writes it only when it is still at the factory setting.
// Source: NEO-F10N integration manual UBXDOC-963802114-12193, sections 2.1.2 and 4.2.1.
inline std::vector<uint8_t> gpsReadGain() { return ubxFrame(0x06, 0x8B, {0, 0, 0, 0, 0x57, 0x00, 0xA3, 0x20}); }                    // UBX-CFG-VALGET of CFG-HW-RF_LNA_MODE, layer 0 = in use now
inline std::vector<uint8_t> gpsLowGain() { return ubxFrame(0x06, 0x8A, {1, 4, 0, 0, 0x57, 0x00, 0xA3, 0x20, 1}); }                  // UBX-CFG-VALSET, layer 4 = flash
inline std::vector<uint8_t> gpsRestart() { return ubxFrame(0x06, 0x04, {0, 0, 0, 0}); }                                           // UBX-CFG-RST: hardware reset, and it keeps what it knows of the satellites
struct GainSetup {
  uint8_t got[17]; int n = 0; bool tried = false; int mode = -1;          // mode: 0 normal, 1 low gain, 2 bypass, -1 not known yet
  // Give it every byte the receiver sends. True once, when the receiver has to be changed to low gain.
  bool feed(uint8_t b) {
    static const uint8_t HEAD[] = {0xB5, 0x62, 0x06, 0x8B, 9, 0, 1, 0, 0, 0, 0x57, 0x00, 0xA3, 0x20};
    if (n < 14 && b != HEAD[n]) { n = b == HEAD[0]; got[0] = b; return false; }
    got[n++] = b; if (n < 17) return false;
    n = 0; auto good = ubxFrame(0x06, 0x8B, std::vector<uint8_t>(got + 6, got + 15)); if (good[15] != got[15] || good[16] != got[16]) return false;
    mode = got[14]; if (mode != 0 || tried) return false;
    return tried = true;                                                  // once for each start of NOMAD, so a receiver that refuses it is not reset again and again
  }
};
}  // namespace nomad
