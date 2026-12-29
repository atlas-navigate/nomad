// The computer player for chess and checkers: it looks ahead, assumes the best answer each time, and skips what can't matter (alpha-beta).
// G is the game (chess.h, checkers.h). It is copied for every move, which is simple and fast enough here.
#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <vector>
namespace nomad {
enum Level : uint8_t { VERY_EASY, EASY, MEDIUM, HARD };
struct LevelText { const char *name, *about; };
constexpr LevelText LEVELS[] = {
    {"Very easy", "Looks one move ahead, and often plays badly."},
    {"Easy", "Thinks of your answer too, with some mistakes."},
    {"Medium", "Looks a few moves ahead. No mistakes on purpose."},
    {"Hard", "Looks ahead as far as it can in a second and a half."},
};

inline uint64_t stir(uint64_t h, uint64_t v) {          // a fingerprint of a position
  h = (h ^ v) * 0x9E3779B97F4A7C15ull;
  return h ^ h >> 29;
}

template <class G>
class Thinker {
 public:
  using Move = typename G::Move;
  static constexpr int WON = 30000, DEEPEST = 32, SLOTS = 1 << 14;
  std::function<bool()> stop;                           // true: play the best found so far
  uint32_t nodes = 0;
  int depth = 0;                                        // how far it got

  // past: the fingerprints of the positions before this one. seed: any number, so that games differ.
  Move best(const G &g, const std::vector<uint64_t> &past, Level level, uint32_t seed) {
    table_.assign(SLOTS, {});
    past_ = past;
    past_.push_back(g.key());
    nodes = 0;
    out_ = false;
    depth = 0;
    std::vector<Move> all;
    g.legal(all);
    if (all.empty()) {
      return {};
    }
    auto random = [&](uint32_t n) {
      seed = seed * 1664525u + 1013904223u;
      return (seed >> 8) % n;
    };
    for (size_t i = all.size(); i > 1; i--) {
      std::swap(all[i - 1], all[random(i)]);
    }
    if (all.size() == 1) {
      return all[0];
    }
    if (level <= EASY) {
      if (random(100) < (level == VERY_EASY ? 35u : 12u)) {
        return all[0];                                  // the mistake
      }
      const int doubt = level == VERY_EASY ? 160 : 50;
      Move pick = all[0];
      int top = -WON * 2;
      for (auto &m : all) {
        G next = g;
        next.play(m);
        const int s = (level == VERY_EASY ? -next.score() : -look(next, 1, -WON, WON, 1)) + int(random(doubt));
        if (s > top) {
          top = s;
          pick = m;
        }
      }
      return pick;
    }
    const int most = level == MEDIUM ? G::MEDIUM_DEPTH : DEEPEST - 4;
    for (int d = 1; d <= most; d++) {
      int alpha = -WON;
      size_t at = 0;
      for (size_t i = 0; i < all.size(); i++) {
        G next = g;
        next.play(all[i]);
        const int s = -look(next, d - 1, -WON, -alpha, 1);
        if (out_) {
          break;
        }
        if (s > alpha) {
          alpha = s;
          at = i;
        }
      }
      std::rotate(all.begin(), all.begin() + at, all.begin() + at + 1);                     // the best so far is tried first next time
      if (out_ || alpha > WON - 100 || alpha < 100 - WON) {
        break;                                          // out of time, or the end of the game is in sight
      }
      depth = d;
    }
    return all[0];
  }

 private:
  struct Slot { uint64_t key = 0; int16_t score = 0; int8_t depth = -1; uint8_t kind = 0, move = 0; };                 // kind: 0 exact, 1 at least, 2 at most
  std::vector<Slot> table_;                             // positions already looked at
  std::vector<Move> lists_[DEEPEST + 1];
  Move good_[DEEPEST + 1];
  int worth_[DEEPEST + 1][256];
  std::vector<uint64_t> past_;
  bool out_ = false;

  int look(const G &g, int d, int alpha, int beta, int ply) {
    if (out_ || ((++nodes & 255) == 0 && stop && stop())) {
      out_ = true;
      return 0;
    }
    if (g.drawn()) {
      return 0;
    }
    const uint64_t key = g.key();
    if (std::find(past_.begin(), past_.end(), key) != past_.end()) {
      return 0;                                         // the same position again: nobody gets further
    }
    const bool deep = d > 0;
    int top = -WON;
    const int start = alpha;
    Slot &slot = table_[key % SLOTS];
    int first = -1;
    if (deep && slot.key == key) {
      first = slot.move;
      if (slot.depth >= d && (slot.kind == 0 || (slot.kind == 1 && slot.score >= beta) || (slot.kind == 2 && slot.score <= alpha))) {
        return slot.score;
      }
    }
    if (ply >= DEEPEST) {
      return g.score();
    }
    if (!deep && !g.forced()) {                         // only captures from here on, and nobody has to capture
      top = g.score();
      if (top >= beta) {
        return top;
      }
      alpha = std::max(alpha, top);
    }
    std::vector<Move> &list = lists_[ply];
    list.clear();
    g.moves(list, !deep);
    int *worth = worth_[ply];                           // not on the stack: the background task on the board has little of it
    const int n = std::min<int>(256, list.size());
    for (int i = 0; i < n; i++) {
      worth[i] = i == first ? 1 << 20 : list[i] == good_[ply] ? std::max(90, g.guess(list[i])) : g.guess(list[i]);
    }
    if (deep) {
      past_.push_back(key);
    }
    int legal = 0, best = 0;
    for (int k = 0; k < n; k++) {
      const int i = std::max_element(worth, worth + n) - worth;
      worth[i] = -(1 << 30);
      G next = g;
      if (!next.play(list[i])) {
        continue;
      }
      legal++;
      const int s = -look(next, d - 1, -beta, -alpha, ply + 1);
      if (out_) {
        break;
      }
      if (s > top) {
        top = s;
        best = i;
      }
      alpha = std::max(alpha, s);
      if (alpha >= beta) {
        good_[ply] = list[i];                           // likely to be good against the next move too
        break;
      }
    }
    if (deep) {
      past_.pop_back();
    }
    if (out_) {
      return 0;
    }
    if (!legal && deep) {
      return g.lost() ? ply - WON : 0;
    }
    if (deep && abs(top) < WON - 100) {                 // a win counts its moves from here, so it is not kept for elsewhere
      slot = {key, int16_t(top), int8_t(d), uint8_t(top >= beta ? 1 : top <= start ? 2 : 0), uint8_t(best)};
    }
    return top;
  }
};
}  // namespace nomad
