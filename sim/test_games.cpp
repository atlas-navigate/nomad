// Chess and checkers follow the rules, the computer only makes legal moves, and each level is clearly stronger than the one before. Snake and Flappy.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include "../firmware/core/arcade.h"
#include "../firmware/core/checkers.h"
#include "../firmware/core/chess.h"
#include "check.h"
using namespace nomad;

template <class G>
static uint64_t count(const G &g, int d) {
  std::vector<typename G::Move> v;
  g.moves(v, false);
  uint64_t n = 0;
  for (auto &m : v) {
    G next = g;
    if (next.play(m)) {
      n += d > 1 ? count(next, d - 1) : 1;
    }
  }
  return n;
}

// One whole game between two levels. Returns 2, 1 or 0 for a win, a draw or a loss of the first player.
static std::atomic<int> illegal{0}, slow{0};
template <class G>
static int game(Level first, Level second, uint32_t seed) {
  G g;
  std::vector<uint64_t> past;
  Thinker<G> mind;
  for (int ply = 0; ply < 300; ply++) {
    std::vector<typename G::Move> all;
    g.legal(all);
    if (all.empty()) {
      return g.lost() ? (g.side ? 2 : 0) : 1;
    }
    if (g.drawn() || std::count(past.begin(), past.end(), g.key()) >= 2) {
      return 1;
    }
    mind.stop = [&] { return mind.nodes > 25000; };     // no more than the board can do in a second and a half
    const auto m = mind.best(g, past, g.side ? second : first, seed * 7919 + ply);
    if (std::find(all.begin(), all.end(), m) == all.end()) {
      illegal++;
      return 1;
    }
    slow += mind.nodes > 26000;
    past.push_back(g.key());
    g.play(m);
  }
  const int s = g.side ? -g.score() : g.score();        // not over after 150 moves each: who is far ahead counts as the winner
  return s > 250 ? 2 : s < -250 ? 0 : 1;
}
template <class G>
static int series(Level strong, Level weak, int games) {                               // percent of the points
  std::atomic<int> points{0}, next{0};
  std::vector<std::thread> all;
  for (int t = 0; t < 4; t++) {
    all.emplace_back([&] {
      for (int i; (i = next++) < games;) {
        points += i % 2 ? 2 - game<G>(weak, strong, i + 1) : game<G>(strong, weak, i + 1);
      }
    });
  }
  for (auto &t : all) {
    t.join();
  }
  return points * 50 / games;
}
template <class G>
static typename G::Move think(const G &g, Level l, uint32_t nodes = 400000) {
  Thinker<G> t;
  t.stop = [&] { return t.nodes > nodes; };
  return t.best(g, {}, l, 3);
}

int main() {
  // ---- the rules: how many ways there are to go on, as published (chessprogramming.org, and Aart Bik for checkers)
  static const struct { const char *fen; int deep; uint64_t ways; } KNOWN[] = {
      {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5, 4865609},
      {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603},
      {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624},
      {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333},
      {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487},
      {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 4, 3894594}};
  int right = 0;
  for (auto &k : KNOWN) {
    Chess c;
    c.load(k.fen);
    right += count(c, k.deep) == k.ways;
  }
  ok(right == 6, "chess: the number of possible games matches the published ones, six positions");
  static const uint64_t DRAUGHTS[] = {7, 49, 302, 1469, 7361, 36768, 179740, 845931, 3963680};
  right = 0;
  for (int d = 1; d <= 9; d++) {
    right += count(Checkers(), d) == DRAUGHTS[d - 1];
  }
  ok(right == 9, "checkers: the same, up to nine moves");

  // ---- how a game ends
  auto left = [](const char *fen) {
    Chess c;
    c.load(fen);
    std::vector<Chess::Move> v;
    c.legal(v);
    return v.size() ? -1 : int(c.lost());
  };
  ok(left("rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 1 3") == 1 && left("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1") == 0 && left("7k/8/6K1/8/8/8/8/8 b - - 0 1") == -1, "checkmate, stalemate, and neither");
  auto enough = [](const char *fen) {
    Chess c;
    c.load(fen);
    return !c.drawn();
  };
  ok(!enough("8/8/4k3/8/8/3K4/8/8 w - - 0 1") && !enough("8/8/4k3/8/8/3KN3/8/8 w - - 0 1") && !enough("8/8/4kb2/8/8/3KB3/8/8 w - - 0 1") && enough("8/8/4kb2/8/8/3K1B2/8/8 w - - 0 1") && enough("8/8/4k3/8/8/3KP3/8/8 w - - 0 1") &&
         !enough("8/8/4k3/8/8/3KP3/8/8 w - - 100 90"),
     "a draw when nobody can win any more, or after fifty quiet moves");

  // ---- the computer finds what it should
  auto finds = [](const char *fen, int from, int to, Level l) {
    Chess c;
    c.load(fen);
    const Chess::Move m = think(c, l);
    return m.from == from && m.to == to;
  };
  ok(finds("6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1", 0, 56, MEDIUM) && finds("6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1", 0, 56, HARD), "checkmate in one move");
  {
    Chess c;                                            // Morphy's problem: checkmate in two, beginning with the rook to a6
    c.load("kbK5/pp6/1P6/8/8/8/8/R7 w - - 0 1");
    const Chess::Move m = think(c, HARD);
    ok(m.from == 0 && m.to == 40, "checkmate in two moves, with a rook given away");
  }
  ok(finds("4k3/8/8/3q4/8/8/3R4/3K4 w - - 0 1", 11, 35, MEDIUM), "takes a queen for nothing");
  int mates = 0;
  for (const char *fen : {"8/8/8/4k3/8/8/8/4K2Q w - - 0 1", "8/8/8/4k3/8/8/8/4K2R w - - 0 1"}) {
    Chess c;
    c.load(fen);
    std::vector<uint64_t> past;
    Thinker<Chess> t;
    t.stop = [&] { return t.nodes > 60000; };
    for (int i = 0; i < 100; i++) {
      std::vector<Chess::Move> v;
      c.legal(v);
      if (v.empty() || c.drawn()) {
        mates += v.empty() && c.lost();
        break;
      }
      const auto m = t.best(c, past, HARD, i);
      past.push_back(c.key());
      c.play(m);
    }
  }
  ok(mates == 2, "wins with a queen, and with a rook, against the king alone");

  // ---- the levels
  const auto began = std::chrono::steady_clock::now();
  static const char *NAMES[] = {"Very easy", "Easy", "Medium", "Hard"};
  bool better = true;
  for (int l = EASY; l <= HARD; l++) {
    const int c = series<Chess>(Level(l), Level(l - 1), 16), k = series<Checkers>(Level(l), Level(l - 1), 24);
    printf("      %s against %s: %d%% of the points in chess, %d%% in checkers\n", NAMES[l], NAMES[l - 1], c, k);
    better &= c >= 70 && k >= 65;
  }
  printf("      %.0f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count());
  ok(better, "each level clearly beats the one before");
  ok(!illegal, "not one illegal move in 120 games");
  ok(!slow, "it stops when it is told to");

  // ---- snake
  Snake s;
  s.begin(1);
  ok(!s.tick(1000) && !s.tick(5000) && s.body.size() == 3, "snake: waits for the first swipe");
  uint32_t ms = 10000;
  s.turn(0, -1);
  s.tick(ms);
  s.turn(1, 0);
  s.turn(0, 1);
  for (int i = 0; i < 2; i++) {
    ms += s.pace();
    s.tick(ms);
  }
  ok(s.alive && s.body.front() == Snake::Cell{10, 13}, "two quick turns are both made");
  s.turn(0, -1);
  ms += s.pace();
  s.tick(ms);
  ok(s.alive, "it can't turn back into itself");
  for (int i = 0; i < 30; i++) {
    ms += s.pace();
    s.tick(ms);
  }
  ok(!s.alive && s.body.size() < 6, "the edge ends the game");
  int broken = 0, total = 0;
  for (int round = 0; round < 60; round++) {            // a player who goes for the food, and avoids what is in the way
    s.begin(round);
    s.turn(0, -1);
    for (int i = 0; i < 4000 && s.alive; i++) {
      const Snake::Cell h = s.body.front();
      static const int D[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
      int pick = -1, near = 999;
      for (int k = 0; k < 4; k++) {
        const Snake::Cell c{int8_t(h.x + D[k][0]), int8_t(h.y + D[k][1])};
        const bool free = c.x >= 0 && c.y >= 0 && c.x < Snake::W && c.y < Snake::H && std::find(s.body.begin(), s.body.end() - 1, c) == s.body.end() - 1;
        const int far = abs(c.x - s.food.x) + abs(c.y - s.food.y);
        if (free && far < near) {
          near = far;
          pick = k;
        }
      }
      if (pick >= 0) {
        s.turn(D[pick][0], D[pick][1]);
      }
      const size_t before = s.body.size();
      const int had = s.score;
      ms += s.pace();
      s.tick(ms);
      broken += s.alive && (s.body.size() != before + (s.score - had) || std::find(s.body.begin(), s.body.end(), s.food) != s.body.end() || s.body.size() != size_t(3 + s.score));
    }
    total += s.score;
  }
  printf("      %.0f points on average\n", total / 60.);
  ok(!broken && total / 60 > 12, "60 games: it grows by one with each bite, and the food is never under it");

  // ---- Flappy
  Flappy f;
  f.begin(1);
  ok(!f.tick(1000) && !f.tick(9000) && f.alive, "Flappy: waits for the first touch");
  f.flap();
  for (uint32_t t = 1000; t < 6000; t += 16) {
    f.tick(t);
  }
  ok(!f.alive && f.score == 0, "without another touch it falls down");
  auto play = [](int picture, int rounds) {             // somebody who touches when the bird is below the middle of the opening, and sees one picture every so often
    int points = 0;
    for (int i = 0; i < rounds; i++) {
      Flappy f;
      f.begin(i * 77 + 1);
      f.flap();
      for (uint32_t t = 1000; t < 121000 && f.alive; t += picture) {
        f.tick(t);
        int gap = Flappy::H / 2;
        for (auto &w : f.walls) {
          if (w.x + Flappy::WALL > Flappy::BIRD_X - Flappy::SIZE) {
            gap = w.gap;
            break;
          }
        }
        if (f.y > gap + 22 && f.speed > -50) {
          f.flap();
        }
      }
      points += f.score;
    }
    return points / rounds;
  };
  const int smooth = play(16, 40), slowly = play(60, 40);
  printf("      two minutes: %d points with 60 pictures a second, %d with 16\n", smooth, slowly);
  ok(smooth >= 40 && slowly >= 25, "it can be won, also with few pictures a second");
  return bad != 0;
}
