// American checkers: men go forward, kings both ways, and who can jump must jump. Squares count as in chess.h, and the dark ones are used.
#pragma once
#include <cstdlib>
#include <cstring>
#include "thinker.h"
namespace nomad {
class Checkers {
 public:
  enum Piece : int8_t { NONE, MAN, KING };              // those of the second player are negative
  struct Move {
    uint8_t n = 0, at[13] = {};                         // the squares it touches. With twelve men there are at most twelve jumps
    bool jump() const { return n > 1 && abs((at[0] >> 3) - (at[1] >> 3)) == 2; }
    bool operator==(const Move &o) const { return n == o.n && !memcmp(at, o.at, n); }
  };
  static constexpr int MEDIUM_DEPTH = 5;
  int8_t b[64] = {};
  uint8_t side = 0;                                     // 0 begins, and moves up
  uint8_t quiet = 0;                                    // moves without a jump or a man's step

  Checkers() {
    for (int i = 0; i < 64; i++) {
      if (dark(i) && (i < 24 || i >= 40)) {
        b[i] = i < 24 ? MAN : -MAN;
      }
    }
  }
  static bool dark(int i) { return !((i ^ i >> 3) & 1); }
  void moves(std::vector<Move> &o, bool captures) const {
    const size_t before = o.size();
    Move m;
    for (int i = 0; i < 64; i++) {
      if (mine(i)) {
        m.n = 1;
        m.at[0] = i;
        Checkers c = *this;
        const int8_t p = b[i];
        c.b[i] = 0;                                     // it may come back over its first square
        c.jumps(o, m, p);
      }
    }
    if (o.size() > before || captures) {
      return;
    }
    for (int i = 0; i < 64; i++) {
      if (!mine(i)) {
        continue;
      }
      for (int k = 0; k < 4; k++) {
        const int x = (i & 7) + DX[k], y = (i >> 3) + DY[k];
        if (may(b[i], k) && in(x, y) && !b[y * 8 + x]) {
          m.n = 2;
          m.at[0] = i;
          m.at[1] = y * 8 + x;
          o.push_back(m);
        }
      }
    }
  }
  void legal(std::vector<Move> &o) const { moves(o, false); }
  bool play(const Move &m) {
    const int to = m.at[m.n - 1];
    int8_t p = b[m.at[0]];
    quiet = m.jump() || abs(p) == MAN ? 0 : std::min(quiet + 1, 200);
    b[m.at[0]] = 0;
    if (m.jump()) {
      for (int i = 1; i < m.n; i++) {
        b[(m.at[i - 1] + m.at[i]) / 2] = 0;
      }
    }
    if (to >> 3 == (side ? 0 : 7)) {
      p = side ? -KING : KING;
    }
    b[to] = p;
    side = !side;
    return true;
  }
  uint64_t key() const {
    uint64_t h = side;
    for (int i = 0; i < 64; i += 8) {
      uint64_t v;
      memcpy(&v, b + i, 8);
      h = stir(h, v);
    }
    return h;
  }
  bool forced() const {                                 // somebody can jump, so somebody must
    for (int i = 0; i < 64; i++) {
      for (int k = 0; mine(i) && k < 4; k++) {
        if (jump(b[i], i, k) >= 0) {
          return true;
        }
      }
    }
    return false;
  }
  bool lost() const { return true; }                    // who can't move has lost
  bool check() const { return false; }
  bool drawn() const { return quiet >= 80; }            // forty moves each without any progress
  int guess(const Move &m) const { return m.jump() ? m.n * 10 : abs(b[m.at[0]]) == MAN ? 1 : 0; }
  int score() const {
    int s = 0, count[2] = {}, kings[2] = {};
    for (int i = 0; i < 64; i++) {
      if (!b[i]) {
        continue;
      }
      const int who = b[i] < 0, x = i & 7, y = who ? 7 - (i >> 3) : i >> 3;
      count[who]++;
      int v;
      if (abs(b[i]) == KING) {
        kings[who]++;
        v = 160 - (abs(2 * x - 7) + abs(2 * y - 7)) * 2;
      } else {
        v = 100 + y * 3 + (x > 1 && x < 6 ? 4 : 0) + (y == 0 ? 8 : 0);
      }
      s += who ? -v : v;
    }
    if (count[0] != count[1]) {                         // who is ahead gains by exchanging, and has to come close to win
      const int more = count[0] > count[1] ? 1 : -1;
      s += more * (24 - count[0] - count[1]) * 3;
      if (kings[0] + kings[1] == count[0] + count[1] || count[0] + count[1] < 8) {
        int far = 0;
        for (int i = 0; i < 64; i++) {
          for (int j = i + 1; j < 64; j++) {
            if (b[i] * b[j] < 0) {
              far += std::max(abs((i & 7) - (j & 7)), abs((i >> 3) - (j >> 3)));
            }
          }
        }
        s -= more * far / std::max(1, count[0] * count[1]) * 6;
      }
    }
    return side ? -s : s;
  }

 private:
  static constexpr int DX[4] = {-1, 1, -1, 1}, DY[4] = {1, 1, -1, -1};
  static bool in(int x, int y) { return x >= 0 && x < 8 && y >= 0 && y < 8; }
  bool mine(int i) const { return side ? b[i] < 0 : b[i] > 0; }
  bool may(int8_t p, int k) const { return abs(p) == KING || (k < 2) == (p > 0); }
  int jump(int8_t p, int from, int k) const {           // where it lands, or -1
    const int x = (from & 7) + 2 * DX[k], y = (from >> 3) + 2 * DY[k];
    if (!may(p, k) || !in(x, y) || b[y * 8 + x]) {
      return -1;
    }
    const int over = (from + y * 8 + x) / 2;
    return p > 0 ? (b[over] < 0 ? y * 8 + x : -1) : (b[over] > 0 ? y * 8 + x : -1);
  }
  // This copy is changed on the way: what was jumped is gone, so it can't be jumped twice.
  void jumps(std::vector<Move> &o, Move &m, int8_t p) {
    const int from = m.at[m.n - 1];
    bool more = false;
    for (int k = 0; k < 4 && m.n < 13; k++) {
      const int to = jump(p, from, k);
      if (to < 0) {
        continue;
      }
      more = true;
      const int over = (from + to) / 2;
      const int8_t taken = b[over];
      b[over] = 0;
      m.at[m.n++] = to;
      if (abs(p) == MAN && to >> 3 == (p > 0 ? 7 : 0)) {
        o.push_back(m);                                 // a man that becomes a king stops there
      } else {
        jumps(o, m, p);
      }
      m.n--;
      b[over] = taken;
    }
    if (!more && m.n > 1) {
      o.push_back(m);
    }
  }
};
}  // namespace nomad
