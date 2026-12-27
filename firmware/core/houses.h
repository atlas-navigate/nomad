// House numbers: the card's "houses" file. Made by card-tools/housec.cpp, read by the phone. Little endian.
// Where the National Address Database has a house, its real place. Everywhere else the Census only says which numbers a block has,
// "101 to 199 on this side", and a number is placed on that line.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include "page_store.h"
#include "place_query.h"
namespace nomad {
constexpr uint32_t HOUSES_MAGIC = 0x31484D4E;           // "NMH1"
constexpr uint32_t HOUSE_BUCKETS = 65536;               // by the upper half of the street's hash
struct HousesHeader { uint32_t magic, version; Section first, blocks; char source[32]; };                // first: uint32 [HOUSE_BUCKETS + 1], the first block of each bucket
// One straight piece of one side of a street. Sorted by street, then lat.
struct HouseBlock {
  uint32_t street;                                      // streetHash of its name
  int32_t lat, lon;                                     // where number `from` is, 1e-6 degrees
  int16_t dlat, dlon;                                   // from there to number `to`, 1e-5 degrees
  uint32_t from, to;                                    // `to` can be the smaller one
  bool has(uint32_t n) const { return n >= std::min(from & ~BOTH, to) && n <= std::max(from & ~BOTH, to) && (from & BOTH || (n ^ to) % 2 == 0); }
  static constexpr uint32_t BOTH = 0x80000000u;         // in `from`: even and odd numbers are on this side
};
static_assert(sizeof(HouseBlock) == 24, "packing");

// The same for "Wisconsin Ave NW" and "Wisconsin Avenue Northwest". The compiler and the phone must agree on this.
inline uint32_t streetHash(const Words &name) {
  uint32_t h = 2166136261u;
  for (unsigned char c : joined(plainRoad(writtenOut(name)))) {
    h = (h ^ c) * 16777619u;
  }
  return h;
}

class Houses {
 public:
  // A street is in the search about every 4 km (nomadc.cpp), at the middle of one of its pieces. In the country those pieces are long.
  static constexpr int32_t REACH = 90000;               // 10 km
  PageStore store;
  bool open(ReadAt r, uint32_t cachePages, void *(*alloc)(size_t) = malloc) {
    ready_ = store.open(std::move(r), cachePages, alloc) && store.readRaw(0, &H_, sizeof H_) && H_.magic == HOUSES_MAGIC && H_.version == 1 && H_.first.count == HOUSE_BUCKETS + 1;
    return ready_;
  }
  bool ready() const { return ready_; }
  // The screen stands still while a list of results looks for houses. After too many reads for one list no other street is tried.
  void newList() { before_ = store.reads; }
  bool enough() const { return store.reads - before_ > MOST_READS; }
  // Where this number is, on the street with this name that is closest to a point, and not further away than `reach` (1e-6 degrees).
  bool find(uint32_t street, uint32_t number, int32_t lat, int32_t lon, int32_t &atLat, int32_t &atLon, int32_t reach = REACH) {
    if (!ready_) {
      return false;
    }
    uint32_t in[2];
    if (!store.read(H_.first.off + 4ull * (street >> 16), in, sizeof in) || in[0] > in[1] || in[1] > H_.blocks.count) {
      return false;
    }
    uint32_t lo = in[0], hi = in[1];
    while (lo < hi) {
      const uint32_t m = lo + (hi - lo) / 2;
      const HouseBlock b = store.get<HouseBlock>(H_.blocks.off + sizeof(HouseBlock) * uint64_t(m));
      if (b.street < street || (b.street == street && b.lat < lat - reach)) {
        lo = m + 1;
      } else {
        hi = m;
      }
    }
    const float squeeze = cosf(lat * 1e-6f * float(M_PI / 180));
    float best = float(reach);
    std::vector<HouseBlock> some(170);                  // about a page, and then 16 KB at a time
    while (lo < in[1]) {
      const uint32_t have = std::min<uint32_t>(some.size(), in[1] - lo);
      if (!store.readRaw(H_.blocks.off + sizeof(HouseBlock) * uint64_t(lo), some.data(), have * sizeof(HouseBlock))) {
        break;
      }
      for (uint32_t i = 0; i < have; i++) {
        const HouseBlock &b = some[i];
        if (b.street != street || b.lat > lat + reach) {
          return best < reach;
        }
        if (!b.has(number)) {
          continue;
        }
        const float from = float(b.from & ~HouseBlock::BOTH), along = b.to == (b.from & ~HouseBlock::BOTH) ? .5f : (float(number) - from) / (float(b.to) - from);
        const int32_t y = b.lat + int32_t(b.dlat * 10 * along), x = b.lon + int32_t(b.dlon * 10 * along);
        const bool guess = b.dlat || b.dlon || b.to != (b.from & ~HouseBlock::BOTH);
        const float dy = float(y - lat), dx = float(x - lon) * squeeze, d = sqrtf(dy * dy + dx * dx) + (guess ? GUESS : 0);
        if (d < best) {
          best = d;
          atLat = y;
          atLon = x;
        }
      }
      lo += have;
      some.resize(680);
    }
    return best < reach;
  }

 private:
  static constexpr float GUESS = 9000;                  // 1 km: a real place wins from one on a line, unless that is another town's street
  static constexpr uint32_t MOST_READS = 300;           // measured with 27,502 addresses: without a limit no more of them are found
  HousesHeader H_{};
  uint32_t before_ = 0;
  bool ready_ = false;
};
}  // namespace nomad
