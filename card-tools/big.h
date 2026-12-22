// Memory for a whole country's roads on an ordinary PC.
//   Big<T>    a growing array that never moves, either in a temporary file (the system may page it out) or in memory
//   BitSet    one bit per OpenStreetMap id, with a running count, so an id can be turned into its position in order
//   LinkPool  short lists of links, one per junction, packed into one block of memory
#pragma once
#include <sys/mman.h>
#include <unistd.h>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

static std::string bigDir = ".";  // where the temporary files go

enum Where { DISK, MEMORY };

template <class T>
class Big {
  static_assert(std::is_trivially_copyable<T>::value, "plain data only");
  static constexpr size_t ROOM = size_t(1) << 38;  // address space only: nothing is used until it is written
  Where where_;
  T *p_ = nullptr;
  size_t n_ = 0;
  int fd_ = -1;

  void open() {
    int flags = MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE;
    if (where_ == DISK) {
      std::string name = bigDir + "/nomadc-XXXXXX";
      fd_ = mkstemp(&name[0]);
      if (fd_ < 0) throw std::runtime_error("cannot make a temporary file in " + bigDir);
      unlink(name.c_str());  // it disappears by itself when the program ends
      if (ftruncate(fd_, ROOM)) throw std::runtime_error("temporary file refused in " + bigDir);
      flags = MAP_SHARED;
    }
    void *m = mmap(nullptr, ROOM, PROT_READ | PROT_WRITE, flags, fd_, 0);
    if (m == MAP_FAILED) throw std::runtime_error("no address space left");
    p_ = static_cast<T *>(m);
  }

 public:
  explicit Big(Where where) : where_(where) {}
  Big(const Big &) = delete;
  Big &operator=(const Big &) = delete;
  ~Big() { release(); }

  void release() {
    if (p_) munmap(p_, ROOM);
    if (fd_ >= 0) close(fd_);
    p_ = nullptr;
    fd_ = -1;
    n_ = 0;
  }
  void resize(size_t n) {  // new items are zero, because the array is only ever grown
    if (!p_) open();
    if (n > ROOM / sizeof(T)) throw std::runtime_error("array too large");
    n_ = n;
  }
  void push_back(const T &v) {
    resize(n_ + 1);
    p_[n_ - 1] = v;
  }
  void append(const T *from, size_t count) {
    size_t at = n_;
    resize(n_ + count);
    std::copy(from, from + count, p_ + at);
  }
  size_t size() const { return n_; }
  bool empty() const { return !n_; }
  T *data() { return p_; }
  T *begin() { return p_; }
  T *end() { return p_ + n_; }
  T &operator[](size_t i) { return p_[i]; }
};

class BitSet {
  Big<uint64_t> words_{MEMORY};
  std::vector<uint32_t> before_;  // set bits before each group of 8 words

 public:
  bool test(int64_t id) { return id >= 0 && size_t(id >> 6) < words_.size() && (words_[id >> 6] >> (id & 63) & 1); }
  bool insert(int64_t id) {  // true if it was not there yet
    if (id < 0 || id >> 38) throw std::runtime_error("OpenStreetMap id out of range");
    if (size_t(id >> 6) >= words_.size()) words_.resize((id >> 6) + 1);
    uint64_t bit = uint64_t(1) << (id & 63);
    bool fresh = !(words_[id >> 6] & bit);
    words_[id >> 6] |= bit;
    return fresh;
  }
  size_t count() {  // call once after the last insert, before position()
    size_t total = 0;
    before_.clear();
    for (size_t w = 0; w < words_.size(); w++) {
      if (w % 8 == 0) before_.push_back(total);
      total += __builtin_popcountll(words_[w]);
    }
    if (total >= 0xFFFFFFFFu) throw std::runtime_error("too many road points");
    return total;
  }
  int64_t position(int64_t id) {  // place among the set ids in rising order, or -1
    if (!test(id)) return -1;
    size_t w = id >> 6;
    int64_t n = before_[w / 8];
    for (size_t i = w / 8 * 8; i < w; i++) n += __builtin_popcountll(words_[i]);
    return n + __builtin_popcountll(words_[w] & ((uint64_t(1) << (id & 63)) - 1));
  }
  template <class F>
  void each(F f) {  // every set id in rising order
    for (size_t w = 0; w < words_.size(); w++)
      for (uint64_t b = words_[w]; b; b &= b - 1) f(int64_t(w * 64 + __builtin_ctzll(b)));
  }
};

template <class E>
class LinkPool {
  struct Row {
    uint32_t at;
    uint16_t n, cap;
  };
  Big<Row> rows_{MEMORY};
  Big<E> pool_{MEMORY};
  std::vector<std::vector<uint32_t>> free_;  // unused places, by size

  uint32_t take(uint32_t cap) {
    if (cap < free_.size() && !free_[cap].empty()) {
      uint32_t at = free_[cap].back();
      free_[cap].pop_back();
      return at;
    }
    size_t at = pool_.size();
    if (at + cap > 0xFFFFFFFFu) throw std::runtime_error("too many links");
    pool_.resize(at + cap);
    return at;
  }
  void give(uint32_t at, uint32_t cap) {
    if (!cap) return;
    if (free_.size() <= cap) free_.resize(cap + 1);
    free_[cap].push_back(at);
  }

 public:
  struct List {
    E *b, *e;
    E *begin() const { return b; }
    E *end() const { return e; }
  };
  void start(const std::vector<uint32_t> &room) {  // how many links each junction will have at first
    rows_.resize(room.size());
    for (size_t v = 0; v < room.size(); v++) {
      if (room[v] > 65535) throw std::runtime_error("a junction has too many roads");
      rows_[v] = {take(room[v]), 0, uint16_t(room[v])};
    }
  }
  List operator[](uint32_t v) { return {pool_.data() + rows_[v].at, pool_.data() + rows_[v].at + rows_[v].n}; }
  uint32_t size(uint32_t v) { return rows_[v].n; }
  E at(uint32_t v, uint32_t i) { return pool_[rows_[v].at + size_t(i)]; }
  void add(uint32_t v, const E &e) {
    Row &r = rows_[v];
    if (r.n == r.cap) {
      uint32_t cap = r.cap + 1 + r.cap / 4;
      if (cap > 65535) throw std::runtime_error("a junction has too many links");
      uint32_t at = take(cap);
      std::copy(pool_.data() + r.at, pool_.data() + r.at + r.n, pool_.data() + at);
      give(r.at, r.cap);
      r.at = at;
      r.cap = cap;
    }
    pool_[r.at + size_t(r.n++)] = e;
  }
  void removeTo(uint32_t v, uint32_t to) {  // the last link takes its place
    Row &r = rows_[v];
    E *l = pool_.data() + r.at;
    for (uint32_t i = 0; i < r.n; i++)
      if (l[i].to == to) {
        l[i] = l[--r.n];
        return;
      }
  }
  void drop(uint32_t v) {
    give(rows_[v].at, rows_[v].cap);
    rows_[v] = {0, 0, 0};
  }
  size_t used() { return pool_.size(); }
  void release() {
    rows_.release();
    pool_.release();
    free_ = {};
  }
};
