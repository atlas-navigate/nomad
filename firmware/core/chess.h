// The rules of chess, all of them, and what a position is worth. Squares count from a1 = 0 to h8 = 63.
#pragma once
#include <cstdlib>
#include <cstring>
#include <string>
#include "thinker.h"
namespace nomad {
class Chess {
 public:
  enum Piece : int8_t { NONE, PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING };                    // black ones are negative
  struct Move {
    uint8_t from = 0, to = 0, promote = 0;
    bool operator==(const Move &o) const { return from == o.from && to == o.to && promote == o.promote; }
  };
  static constexpr int MEDIUM_DEPTH = 3;
  int8_t b[64];
  uint8_t side = 0;                                     // whose turn: 0 white, 1 black
  uint8_t castle = 15;                                  // still allowed: 1 white short, 2 white long, 4 black short, 8 black long
  int8_t passed = -1;                                   // the square a pawn has just jumped over, when it can be taken there
  uint8_t quiet = 0;                                    // half moves without a pawn move or a capture

  Chess() { load("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"); }
  bool load(const char *fen) {                          // Forsyth-Edwards notation
    memset(b, 0, sizeof b);
    int x = 0, y = 7;
    for (; *fen && *fen != ' '; fen++) {
      if (*fen == '/') {
        x = 0;
        y--;
      } else if (*fen >= '1' && *fen <= '8') {
        x += *fen - '0';
      } else if (const char *p = strchr(" pnbrqk", *fen | 32)) {
        if (x > 7 || y < 0) {
          return false;
        }
        b[y * 8 + x++] = *fen < 'a' ? int(p - " pnbrqk") : -int(p - " pnbrqk");
      }
    }
    char turn = 'w', rights[8] = "-", over[4] = "-";
    int half = 0;
    sscanf(fen, " %c %7s %3s %d", &turn, rights, over, &half);
    side = turn == 'b';
    castle = (strchr(rights, 'K') ? 1 : 0) | (strchr(rights, 'Q') ? 2 : 0) | (strchr(rights, 'k') ? 4 : 0) | (strchr(rights, 'q') ? 8 : 0);
    passed = over[0] >= 'a' ? (over[1] - '1') * 8 + over[0] - 'a' : -1;
    quiet = half;
    kings_[0] = kings_[1] = -1;
    for (int i = 0; i < 64; i++) {
      if (abs(b[i]) == KING) {
        kings_[b[i] < 0] = i;
      }
    }
    return true;
  }
  int king(int s) const { return kings_[s]; }
  bool check() const {
    const int k = king(side);
    return k >= 0 && attacked(k, !side);
  }
  // Can side s take on this square?
  bool attacked(int q, int s) const {
    const int x = q & 7, y = q >> 3, m = s ? -1 : 1;
    for (int dx : {-1, 1}) {
      const int px = x + dx, py = y - m;
      if (in(px, py) && b[py * 8 + px] == PAWN * m) {
        return true;
      }
    }
    for (auto &d : JUMPS) {
      if (in(x + d[0], y + d[1]) && b[(y + d[1]) * 8 + x + d[0]] == KNIGHT * m) {
        return true;
      }
    }
    for (int i = 0; i < 8; i++) {
      const int straight = i < 4 ? ROOK : BISHOP;
      for (int n = 1, px = x + WAYS[i][0], py = y + WAYS[i][1]; in(px, py); n++, px += WAYS[i][0], py += WAYS[i][1]) {
        const int p = b[py * 8 + px] * m;
        if (p) {
          if (p == QUEEN || p == straight || (p == KING && n == 1)) {
            return true;
          }
          break;
        }
      }
    }
    return false;
  }
  // Every move a piece can make. Some may leave the own king in check: play() says so.
  void moves(std::vector<Move> &o, bool captures) const {
    const int m = side ? -1 : 1;
    for (int q = 0; q < 64; q++) {
      const int p = b[q] * m, x = q & 7, y = q >> 3;
      if (p <= 0) {
        continue;
      }
      if (p == PAWN) {
        const int to = q + 8 * m;
        if (!b[to] && (!captures || y == (side ? 1 : 6))) {
          pawn(o, q, to);
          if (y == (side ? 6 : 1) && !b[to + 8 * m] && !captures) {
            o.push_back({uint8_t(q), uint8_t(to + 8 * m), 0});
          }
        }
        for (int dx : {-1, 1}) {
          if (in(x + dx, y + m) && (b[to + dx] * m < 0 || to + dx == passed)) {
            pawn(o, q, to + dx);
          }
        }
      } else if (p == KNIGHT) {
        for (auto &d : JUMPS) {
          step(o, q, x + d[0], y + d[1], m, captures);
        }
      } else {
        for (int i = p == BISHOP ? 4 : 0; i < (p == ROOK ? 4 : 8); i++) {
          for (int px = x + WAYS[i][0], py = y + WAYS[i][1]; step(o, q, px, py, m, captures) && p != KING; px += WAYS[i][0], py += WAYS[i][1]) {
          }
        }
        if (p == KING && !captures) {
          const int home = side ? 60 : 4, rights = side ? castle >> 2 : castle;
          if (q == home && rights & 3 && !attacked(home, !side)) {
            if (rights & 1 && !b[home + 1] && !b[home + 2] && b[home + 3] == ROOK * m && !attacked(home + 1, !side)) {
              o.push_back({uint8_t(q), uint8_t(home + 2), 0});
            }
            if (rights & 2 && !b[home - 1] && !b[home - 2] && !b[home - 3] && b[home - 4] == ROOK * m && !attacked(home - 1, !side)) {
              o.push_back({uint8_t(q), uint8_t(home - 2), 0});
            }
          }
        }
      }
    }
  }
  void legal(std::vector<Move> &o) const {
    moves(o, false);
    o.erase(std::remove_if(o.begin(), o.end(), [this](const Move &m) {
      Chess next = *this;
      return !next.play(m);
    }), o.end());
  }
  // False: it left the own king in check, and this position is not to be used.
  bool play(const Move &v) {
    const int m = side ? -1 : 1, p = b[v.from] * m;
    quiet = p == PAWN || b[v.to] ? 0 : std::min(quiet + 1, 200);
    if (p == PAWN && v.to == passed) {
      b[v.to - 8 * m] = 0;
    }
    if (p == KING && abs(v.to - v.from) == 2) {
      const int rook = v.to > v.from ? v.to + 1 : v.to - 2;
      b[(v.from + v.to) / 2] = b[rook];
      b[rook] = 0;
    }
    b[v.to] = v.promote ? v.promote * m : b[v.from];
    b[v.from] = 0;
    if (p == KING) {
      kings_[side] = v.to;
    }
    for (int q : {int(v.from), int(v.to)}) {            // a king or rook that moved, or a rook that was taken
      castle &= ~(q == 4 ? 3 : q == 60 ? 12 : q == 7 ? 1 : q == 0 ? 2 : q == 63 ? 4 : q == 56 ? 8 : 0);
    }
    passed = -1;
    if (p == PAWN && abs(v.to - v.from) == 16) {
      const int x = v.to & 7;
      if ((x > 0 && b[v.to - 1] == -PAWN * m) || (x < 7 && b[v.to + 1] == -PAWN * m)) {
        passed = (v.from + v.to) / 2;
      }
    }
    const int k = king(side);
    side = !side;
    return k < 0 || !attacked(k, side);
  }
  uint64_t key() const {
    uint64_t h = side | castle << 1 | uint64_t(passed + 1) << 8;
    for (int i = 0; i < 64; i += 8) {
      uint64_t v;
      memcpy(&v, b + i, 8);
      h = stir(h, v);
    }
    return h;
  }
  bool forced() const { return false; }
  bool lost() const { return check(); }                 // when there is no move left: checkmate, or else a draw
  bool drawn() const { return quiet >= 100 || !enough(); }
  bool enough() const {                                 // can anybody still give checkmate?
    int small = 0, colors = 0;
    for (int i = 0; i < 64; i++) {
      const int p = abs(b[i]);
      if (p == PAWN || p == ROOK || p == QUEEN) {
        return true;
      }
      if (p == KNIGHT) {
        small++;
        colors = 3;
      } else if (p == BISHOP) {
        small++;
        colors |= ((i ^ i >> 3) & 1) + 1;
      }
    }
    return small > 1 && colors == 3;
  }
  int guess(const Move &m) const {                      // big pieces taken by small ones first
    static const int WORTH[] = {0, 1, 3, 3, 5, 9, 20};
    const int taken = abs(b[m.to]);
    return (taken ? 100 + WORTH[taken] * 10 - WORTH[abs(b[m.from])] : 0) + m.promote * 20;
  }
  // For the side whose turn it is, in hundredths of a pawn.
  int score() const {
    static const int WORTH[] = {0, 100, 320, 330, 500, 900, 0};
    int s = 0, big[2] = {}, all[2] = {}, bishops[2] = {};
    uint8_t pawns[2][10] = {};                          // for each file, with one spare at both sides: the rows with a pawn
    for (int i = 0; i < 64; i++) {
      const int p = abs(b[i]), who = b[i] < 0;
      if (p) {
        all[who] += WORTH[p];
        big[who] += p > PAWN ? WORTH[p] : 0;
        bishops[who] += p == BISHOP;
        if (p == PAWN) {
          pawns[who][(i & 7) + 1] |= 1 << (i >> 3);
        }
      }
    }
    const bool late = big[0] + big[1] < 2600;
    for (int i = 0; i < 64; i++) {
      if (!b[i]) {
        continue;
      }
      const int p = abs(b[i]), who = b[i] < 0, x = i & 7, y = who ? 7 - (i >> 3) : i >> 3;
      const int center = 6 - abs(2 * x - 7) / 2 - abs(2 * y - 7) / 2;                         // 0 in the corner, 6 in the middle
      int v = WORTH[p];
      switch (p) {
        case PAWN: {
          v += late ? y * y * 3 : y * 4 + (x > 1 && x < 6 ? y * 5 : 0) - ((x == 3 || x == 4) && y == 1 ? 20 : 0);
          const int row = i >> 3, ahead = who ? (1 << row) - 1 : 0xFE << row & 0xFF;
          const bool twin = pawns[who][x + 1] & ahead, friends = pawns[who][x] | pawns[who][x + 2];
          const bool free = !((pawns[!who][x] | pawns[!who][x + 1] | pawns[!who][x + 2]) & ahead);
          v += (free ? y * y * 2 : 0) - (twin ? 15 : 0) - (friends ? 0 : 12);
          break;
        }
        case KNIGHT: v += center * 9 - 25; break;
        case BISHOP: v += center * 5 - (y == 0 ? 15 : 0); break;
        case ROOK: v += (y == 6 ? 20 : 0) + (x == 3 || x == 4 ? 6 : 0); break;
        case QUEEN: v += center * 2; break;
        case KING: v += late ? center * 8 : y > 0 ? -25 * y : x > 5 || x < 3 ? 25 : 0; break;
      }
      s += who ? -v : v;
    }
    s += (bishops[0] > 1 ? 30 : 0) - (bishops[1] > 1 ? 30 : 0);
    for (int who : {0, 1}) {                            // the last king has to be driven to the edge, by the other king too
      if (!big[!who] && big[who] >= 500 && all[who] > all[!who] + 300) {
        const int x = kings_[!who] & 7, y = kings_[!who] >> 3, far = abs(x - (kings_[who] & 7)) + abs(y - (kings_[who] >> 3));
        const int v = (abs(2 * x - 7) + abs(2 * y - 7)) * 12 + (14 - far) * 10;
        s += who ? -v : v;
      }
    }
    return side ? -s : s;
  }

 private:
  int8_t kings_[2] = {4, 60};
  static constexpr int8_t WAYS[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
  static constexpr int8_t JUMPS[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
  static bool in(int x, int y) { return x >= 0 && x < 8 && y >= 0 && y < 8; }
  bool step(std::vector<Move> &o, int from, int x, int y, int m, bool captures) const {                             // true: it could go on
    if (!in(x, y)) {
      return false;
    }
    const int to = y * 8 + x, there = b[to] * m;
    if (there < 0 || (!there && !captures)) {
      o.push_back({uint8_t(from), uint8_t(to), 0});
    }
    return !there;
  }
  void pawn(std::vector<Move> &o, int from, int to) const {
    if (to >> 3 == (side ? 0 : 7)) {
      for (int p : {QUEEN, KNIGHT, ROOK, BISHOP}) {
        o.push_back({uint8_t(from), uint8_t(to), uint8_t(p)});
      }
    } else {
      o.push_back({uint8_t(from), uint8_t(to), 0});
    }
  }
};
}  // namespace nomad
