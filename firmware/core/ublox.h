// Settings for the u-blox DAN-F10N. Sent at every start, to its working memory only, so a power cut always brings back the factory settings.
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
inline std::vector<uint8_t> gpsMessages() { return ubxSet({{0x209100bb, 1}, {0x209100ac, 1}, {0x209100d4, 1}, {0x209100ca, 0}, {0x209100c0, 0}, {0x209100c5, 0}, {0x209100b1, 0}, {0x20110021, 0}}); }   // GGA, RMC and GST (accuracy) on; the rest off; "portable" motion model, for both car and foot
}  // namespace nomad
