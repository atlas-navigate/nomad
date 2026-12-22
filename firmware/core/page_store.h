// Read-only paged access to one file on the card, with a clock cache that lives in PSRAM.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include "roads_format.h"
namespace nomad {
typedef std::function<bool(uint64_t off, void *dst, size_t n)> ReadAt;    // the phone reads raw SD sectors, a PC reads a file

// The card is one raw, read-only partition: a directory page, then each file on a 4 KiB boundary.
// No FAT means no 4 GiB limit, no cluster chains to walk on every seek, and nothing a power cut can corrupt.
struct CardFile { char name[16]; uint64_t off, size; };
struct CardDir { char magic[8]; uint32_t version, count; CardFile f[8]; };  // magic "NOMADSD1"
inline ReadAt cardFile(const ReadAt &card, const char *name, uint64_t *size = nullptr) {
  CardDir d; if (!card(0, &d, sizeof d) || memcmp(d.magic, "NOMADSD1", 8) || d.count > 8) return nullptr;
  for (uint32_t i = 0; i < d.count; i++) if (!strncmp(d.f[i].name, name, 16)) { uint64_t o = d.f[i].off, z = d.f[i].size; if (size) *size = z; return [card, o, z](uint64_t p, void *t, size_t n) { if (p >= z) return false; size_t m = n; if (p + m > z) m = z - p; if (!card(o + p, t, m)) return false; if (m < n) memset((uint8_t *)t + m, 0, n - m); return true; }; }
  return nullptr;
}
class PageStore {
 public:
  uint32_t reads = 0, hits = 0, errors = 0;
  ~PageStore() { close(); }
  bool open(const char *path, uint32_t cachePages) { FILE *f = fopen(path, "rb"); if (!f) return false; setvbuf(f, nullptr, _IONBF, 0); return open([f](uint64_t o, void *d, size_t n) { if (fseeko(f, (off_t)o, SEEK_SET)) return false; size_t g = fread(d, 1, n, f); if (g < n) memset((uint8_t *)d + g, 0, n - g); return g > 0; }, cachePages); }
  bool open(ReadAt r, uint32_t cachePages, void *(*alloc)(size_t) = malloc) {
    close(); if (!r) return false; read_ = std::move(r);
    n_ = cachePages; slots_ = 1; while (slots_ < n_ * 2) slots_ *= 2;
    data_ = (uint8_t *)alloc(size_t(n_) * PAGE); tag_ = (uint32_t *)alloc(n_ * 4); ref_ = (uint8_t *)alloc(n_); hash_ = (uint32_t *)alloc(slots_ * 4);
    if (!data_ || !tag_ || !ref_ || !hash_) { close(); return false; }
    memset(tag_, 0xFF, n_ * 4); memset(ref_, 0, n_); memset(hash_, 0xFF, slots_ * 4); hand_ = 0; return true;
  }
  void close() { free(data_); free(tag_); free(ref_); free(hash_); data_ = nullptr; tag_ = nullptr; ref_ = nullptr; hash_ = nullptr; read_ = nullptr; }
  bool read(uint64_t off, void *dst, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    while (n) { uint32_t in = off % PAGE; size_t m = PAGE - in; if (m > n) m = n; const uint8_t *p = page(off / PAGE); if (!p) { memset(d, 0, n); return false; } memcpy(d, p + in, m); d += m; off += m; n -= m; }
    return true;
  }
  template <class T> T get(uint64_t off) { T t; read(off, &t, sizeof t); return t; }
  bool readRaw(uint64_t off, void *dst, size_t n) { reads++; if (!read_ || !read_(off, dst, n)) { errors++; return false; } return true; }   // large reads go past the cache
 private:
  uint32_t slot(uint32_t pg) { return (pg * 2654435761u) & (slots_ - 1); }
  const uint8_t *page(uint64_t pg64) {
    uint32_t pg = (uint32_t)pg64, h = slot(pg);
    while (hash_[h] != NONE) { uint32_t i = hash_[h]; if (tag_[i] == pg) { hits++; ref_[i] = 1; return data_ + size_t(i) * PAGE; } h = (h + 1) & (slots_ - 1); }
    while (ref_[hand_]) { ref_[hand_] = 0; hand_ = (hand_ + 1) % n_; }
    uint32_t i = hand_; hand_ = (hand_ + 1) % n_; if (tag_[i] != NONE) erase(tag_[i]); tag_[i] = NONE;
    if (!readRaw(uint64_t(pg) * PAGE, data_ + size_t(i) * PAGE, PAGE)) return nullptr;
    tag_[i] = pg; ref_[i] = 1; h = slot(pg); while (hash_[h] != NONE) h = (h + 1) & (slots_ - 1); hash_[h] = i; return data_ + size_t(i) * PAGE;
  }
  void erase(uint32_t pg) {                                               // linear probing with back-shift
    uint32_t h = slot(pg); while (hash_[h] == NONE || tag_[hash_[h]] != pg) h = (h + 1) & (slots_ - 1);
    uint32_t j = h; while (true) { j = (j + 1) & (slots_ - 1); if (hash_[j] == NONE) break; uint32_t k = slot(tag_[hash_[j]]); if ((h <= j) ? (h < k && k <= j) : (h < k || k <= j)) continue; hash_[h] = hash_[j]; h = j; }
    hash_[h] = NONE;
  }
  ReadAt read_; uint32_t n_ = 0, slots_ = 0, hand_ = 0; uint8_t *data_ = nullptr, *ref_ = nullptr; uint32_t *tag_ = nullptr, *hash_ = nullptr;
};
}  // namespace nomad
