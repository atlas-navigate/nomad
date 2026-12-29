// A board game that is being played, and the computer's turn in the background. The rules are in chess.h and checkers.h.
#pragma once
#include <atomic>
#include <chrono>
#include <memory>
#include "arcade.h"
#include "checkers.h"
#include "chess.h"
namespace nomad {
constexpr uint8_t A_FRIEND = 4;                         // as an opponent, after the four levels
inline int steps(const Chess::Move &) { return 2; }
inline int stepAt(const Chess::Move &m, int i) { return i ? m.to : m.from; }
inline int steps(const Checkers::Move &m) { return m.n; }
inline int stepAt(const Checkers::Move &m, int i) { return m.at[i]; }

template <class G>
struct Match {
  using Move = typename G::Move;
  enum End { GOING, WON, STUCK, DRAW };                 // WON: by whoever moved last. STUCK: nobody can win, or no move and no check
  G now;
  std::vector<G> before;                                // for taking a move back, and for positions that come again
  std::vector<uint64_t> past;
  std::vector<int> path;                                // squares touched so far
  Move last{};
  bool on = false, moved = false;
  uint8_t against = 0, me = 0;                          // a level or A_FRIEND, and the side of the person
  End end = GOING;
  uint32_t id = 0;                                      // changes with every move

  void begin(uint8_t opponent, uint8_t side) {
    const uint32_t next = id + 1;
    *this = {};
    id = next;
    on = true;
    against = opponent;
    me = opponent == A_FRIEND ? 0 : side;
  }
  bool mine() const { return on && end == GOING && (against == A_FRIEND || now.side == me); }
  bool computers() const { return on && end == GOING && against != A_FRIEND && now.side != me; }
  void play(const Move &m) {
    before.push_back(now);
    past.push_back(now.key());
    now.play(m);
    last = m;
    moved = true;
    path.clear();
    id++;
    std::vector<Move> all;
    now.legal(all);
    const int again = std::count(past.begin(), past.end(), now.key());
    end = all.empty() ? (now.lost() ? WON : STUCK) : now.drawn() || again >= 2 ? DRAW : GOING;
  }
  bool canTakeBack() const { return before.size() > (against != A_FRIEND && me ? 1u : 0u); }
  void takeBack() {                                     // to the person's own turn
    path.clear();
    for (bool more = true; more && !before.empty();) {
      now = before.back();
      before.pop_back();
      past.pop_back();
      end = GOING;
      more = against != A_FRIEND && now.side != me;
    }
    moved = false;
    id++;
  }
  // A square was touched. Returns the moves that are now complete: none, one, or several (what should the pawn become?).
  std::vector<Move> touch(int q, const char **say) {
    std::vector<Move> all, done;
    now.legal(all);
    const int k = path.size();
    auto fits = [&](const Move &m) {
      for (int i = 0; i < k; i++) {
        if (stepAt(m, i) != path[i]) {
          return false;
        }
      }
      return k > 0;
    };
    bool goes = false;
    int ends = 0;
    for (auto &m : all) {
      if (fits(m)) {
        goes |= steps(m) > k && stepAt(m, k) == q;
        ends += stepAt(m, steps(m) - 1) == q;
      }
    }
    for (auto &m : all) {
      if (fits(m) && ((goes && steps(m) == k + 1 && stepAt(m, k) == q) || (!goes && ends == 1 && stepAt(m, steps(m) - 1) == q))) {
        done.push_back(m);
      }
    }
    if (!done.empty()) {
      return done;
    }
    if (goes) {
      path.push_back(q);
      return done;
    }
    path.clear();
    const bool own = now.side ? now.b[q] < 0 : now.b[q] > 0;
    if (own) {
      for (auto &m : all) {
        if (stepAt(m, 0) == q) {
          path = {q};
          return done;
        }
      }
      *say = now.forced() ? "Another piece has to jump" : now.check() ? "Check: save the king first" : "This piece can't move";
    }
    return done;
  }
};
// The computer's turn. run() is called by a background task on the board, so that maps, messages and touches go on.
struct Mind {
  enum { FREE, ASKED, DONE };
  std::atomic<int> state{FREE};
  std::atomic<bool> drop{false};                        // the answer is not wanted any more
  bool chess = true;
  uint32_t id = 0, seed = 0;
  uint8_t level = 0;
  Chess c;
  Checkers k;
  std::vector<uint64_t> past;
  Chess::Move cm;
  Checkers::Move km;
  uint32_t nodes = 0;
  int depth = 0;

  void run() {
    if (state != ASKED) {
      return;
    }
    if (chess) {
      think(c, cm);
    } else {
      think(k, km);
    }
    state = DONE;
  }

 private:
  template <class G>
  void think(const G &g, typename G::Move &m) {
    auto t = std::make_unique<Thinker<G>>();
    const auto began = std::chrono::steady_clock::now();
    t->stop = [&] { return drop || std::chrono::steady_clock::now() - began > std::chrono::milliseconds(1500); };
    m = t->best(g, past, Level(level), seed);
    nodes = t->nodes;
    depth = t->depth;
  }
};
}  // namespace nomad
