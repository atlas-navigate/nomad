// The games as they are played: by touch, with the computer thinking in the background, and with directions running at the same time.
#include <pthread.h>
#include <chrono>
#include <cstdio>
#include <random>
#include <thread>
#include "../firmware/core/app.h"
#include "check.h"
bool nomad::gunzip(const uint8_t *, size_t, std::vector<uint8_t> &, size_t) { return false; }
using namespace nomad;
namespace nomad {
struct Pages {                                          // looks inside the app
  App &a;
  Match<Chess> &chess() { return a.chess_; }
  Match<Checkers> &checkers() { return a.checkers_; }
  Mind &mind() { return a.mind_; }
  Snake &snake() { return a.snake_; }
  Flappy &flappy() { return a.flappy_; }
  std::string toast() { return a.toast_; }
};
}

// How much of its stack the computer player uses. The board gives it 24 KB, and a program that needs more crashes.
static size_t stackUsed(Mind &m) {
  constexpr size_t SIZE = 1 << 20;
  std::vector<uint8_t> room(SIZE + 4096, 0xA5);
  uint8_t *mem = room.data() + 4096 - uintptr_t(room.data()) % 4096;
  pthread_attr_t with;
  pthread_attr_init(&with);
  pthread_attr_setstack(&with, mem, SIZE);
  pthread_t t;
  pthread_create(&t, &with, [](void *p) -> void * {
    static_cast<Mind *>(p)->run();
    return nullptr;
  }, &m);
  pthread_join(t, nullptr);
  pthread_attr_destroy(&with);
  return SIZE - (std::find_if(mem, mem + SIZE, [](uint8_t b) { return b != 0xA5; }) - mem);
}

int main() {
  static uint16_t px[480 * 800];
  Gfx g{px, 480, 800};
  Router r;
  TileMap m;
  MeshClient mesh;
  mesh.write = [](const uint8_t *, size_t) {};
  mesh.rnd = [] { return 7u; };
  App a(r, m, mesh);
  Pages p{a};
  a.now = 1797900000;
  a.ms = 5000;
  int kept = 0;
  a.onSettings = [&] { kept++; };
  auto show = [&] {
    a.tick();
    a.draw(g);
  };
  auto touch = [&](int x, int y) {
    a.ms += 100;
    a.tap(x, y);
    show();
  };
  auto square = [&](const char *s, bool turned = false) {                              // such as "e2"
    int col = s[0] - 'a', row = 8 - (s[1] - '0');
    if (turned) {
      col = 7 - col;
      row = 7 - row;
    }
    touch(12 + col * 57 + 28, 134 + row * 57 + 28);
  };
  auto answered = [&](auto &game) {                     // until the computer has moved
    for (int i = 0; i < 400 && game.computers(); i++) {
      a.ms += 100;
      show();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return !game.computers();
  };

  // From the home page to a first move
  a.screen = App::HOME;
  show();
  touch(85, 660);
  ok(a.screen == App::GAMES, "Home has a tile for the games");
  touch(120, 220);
  ok(a.screen == App::GAME_SETUP, "chess asks who plays first");
  touch(200, 400);                                      // hard
  ok(a.set.chessLevel == HARD && kept == 1, "a level is picked and kept");
  touch(200, 175);
  ok(a.set.chessLevel == VERY_EASY, "and another one");
  touch(240, 690);
  ok(a.screen == App::CHESS && p.chess().on && p.chess().against == VERY_EASY, "Start is on the screen, and starts");
  square("e2");
  ok(p.chess().path.size() == 1, "a pawn is picked");
  square("e5");
  ok(p.chess().now.b[12] == Chess::PAWN && p.chess().path.empty(), "it can't go where it may not");
  square("e2");
  square("e4");
  ok(p.chess().now.b[28] == Chess::PAWN && !p.chess().now.b[12], "and goes where it may");
  ok(answered(p.chess()) && p.chess().before.size() == 2 && p.chess().now.side == 0, "NOMAD answers");
  touch(120, 660);
  ok(p.chess().before.empty() && p.chess().now.b[12] == Chess::PAWN, "take back undoes both moves");

  // The computer thinks in another task, as on the board
  std::thread worker;
  a.onThink = [&] {
    if (worker.joinable()) {
      worker.join();
    }
    worker = std::thread([&] { a.think(); });
  };
  p.chess().begin(HARD, 0);
  square("d2");
  square("d4");
  const auto began = std::chrono::steady_clock::now();
  int pictures = 0;
  while (p.mind().state != Mind::DONE) {
    a.ms += 10;
    show();
    pictures++;
  }
  const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
  ok(pictures > 20 && secs < 2.5, "while it thinks, the screen goes on, and it stops after a second and a half");
  answered(p.chess());
  ok(p.chess().before.size() == 2, "then it moves");
  square("c2");
  square("c4");
  touch(120, 660);                                      // taken back while it thinks
  const auto later = std::chrono::steady_clock::now();
  for (int i = 0; i < 300 && p.mind().state != Mind::FREE; i++) {
    a.ms += 100;
    show();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  ok(p.chess().before.size() == 2 && p.chess().now.b[10] == Chess::PAWN && std::chrono::steady_clock::now() - later < std::chrono::milliseconds(700), "taken back while it thinks: its answer is thrown away");
  a.onThink = nullptr;
  worker.join();

  // Its stack, also where it looks as far ahead as it ever does: two kings and blocked pawns
  size_t most = 0;
  int far = 0;
  for (const char *f : {"k7/8/p1p1p1p1/P1P1P1P1/8/8/8/K7 w - - 0 1", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", ""}) {
    auto m = std::make_unique<Mind>();
    m->chess = *f;
    m->level = HARD;
    if (*f) {
      m->c.load(f);
    }
    m->state = Mind::ASKED;
    most = std::max(most, stackUsed(*m));
    far = std::max(far, m->depth);
  }
  printf("      %zu bytes of stack, %d moves ahead\n", most, far);
  ok(far > 20 && most < 16384, "the computer player needs much less stack than the board gives it");

  // A pawn at the other end
  p.chess().begin(A_FRIEND, 0);
  p.chess().now.load("4k3/P7/8/8/8/8/7p/4K3 w - - 0 1");
  square("a7");
  square("a8");
  ok(a.screen == App::CHOOSE, "it asks what the pawn becomes");
  touch(200, 300);
  ok(a.screen == App::CHESS && p.chess().now.b[56] == Chess::KNIGHT, "a knight, if that is wanted");
  p.chess().begin(A_FRIEND, 0);
  for (const char *s : {"f2", "f3", "e7", "e5", "g2", "g4", "d8", "h4"}) {
    square(s);
  }
  ok(p.chess().end == Match<Chess>::WON, "checkmate is seen");
  p.chess().begin(A_FRIEND, 0);
  for (int i = 0; i < 2; i++) {
    for (const char *s : {"g1", "f3", "g8", "f6", "f3", "g1", "f6", "g8"}) {
      square(s);
    }
  }
  ok(p.chess().end == Match<Chess>::DRAW, "the same position for the third time is a draw");

  // Checkers: a double jump, square by square or straight to its end
  auto jump = [&](std::initializer_list<const char *> way) {
    p.checkers().begin(A_FRIEND, 0);
    memset(p.checkers().now.b, 0, 64);
    p.checkers().now.b[0] = p.checkers().now.b[6] = 1;  // a1 and g1
    p.checkers().now.b[9] = p.checkers().now.b[27] = -1;                                // b2 and d4
    p.checkers().now.b[63] = -1;
    a.screen = App::CHECKERS;
    show();
    for (const char *s : way) {
      square(s);
    }
    return p.checkers().now.b[36] == 1 && !p.checkers().now.b[9] && !p.checkers().now.b[27];
  };
  ok(jump({"a1", "c3", "e5"}) && jump({"a1", "e5"}), "a double jump, either way of touching");
  jump({"g1"});
  ok(p.toast() == "Another piece has to jump", "who can jump must jump, and is told so");

  // Black against the computer: it begins, and the board is turned round
  p.chess().begin(EASY, 1);
  a.screen = App::CHESS;
  show();
  ok(answered(p.chess()) && p.chess().now.side == 1, "when it plays white, it begins");
  square("e7", true);
  ok(p.chess().path.size() == 1 && p.chess().path[0] == 52, "and the person's side is at the bottom");
  int wrong = 0;
  std::mt19937 rnd(3);
  for (int games = 0; games < 6; games++) {             // whole games with random touches
    p.chess().begin(rnd() % 2 ? VERY_EASY : EASY, rnd() % 2);
    p.checkers().begin(rnd() % 3, rnd() % 2);
    for (int i = 0; i < 6000; i++) {
      a.screen = games % 2 ? App::CHESS : App::CHECKERS;
      a.ms += 100;
      show();
      a.tap(12 + rnd() % 456, 134 + rnd() % 456);
      int kings = 0;
      for (int q = 0; q < 64; q++) {
        kings += abs(p.chess().now.b[q]) == Chess::KING;
      }
      wrong += kings != 2;
    }
  }
  ok(!wrong, "36,000 random touches: the board stays a legal one");

  // Snake and Flappy
  a.screen = App::SNAKE;
  show();
  a.drag(0, -30);
  a.ms += 20;
  show();
  a.ms += 20;
  a.drag(30, 2);
  for (int i = 0; i < 80; i++) {
    a.ms += 60;
    show();
  }
  ok(!p.snake().alive && p.snake().body.front().x == Snake::W - 1, "a swipe steers the snake, here into the edge");
  a.ms += 1000;
  show();
  touch(240, 400);
  ok(p.snake().alive, "Play again");
  a.screen = App::FLAPPY;
  show();
  const float before = p.flappy().y;
  ok(a.finger(200, 400, true) && p.flappy().started, "Flappy flies when the finger comes down, not when it leaves");
  a.ms += 20;
  show();
  a.ms += 60;
  show();
  ok(p.flappy().y < before && a.quick(), "and up it goes");
  a.finger(0, 0, false);
  a.screen = App::MAP;
  a.ms += 5000;
  show();
  ok(!p.flappy().started && p.flappy().alive && !a.quick(), "it waits while something else is on the screen");
  a.screen = App::FLAPPY;
  a.finger(200, 400, true);
  a.finger(0, 0, false);
  for (int i = 0; i < 200; i++) {
    a.ms += 30;
    show();
  }
  ok(!p.flappy().alive, "without touches it is over");
  a.tap(240, 400);
  show();
  ok(p.flappy().alive && !p.flappy().started, "Play again");

  // A turn that is coming up
  a.nav.active = true;
  a.nav.steps.resize(1);
  a.nav.steps[0].turn = T_LEFT;
  a.nav.steps[0].atM = 300;
  static uint16_t with[480 * 800];
  for (auto s : {App::CHESS, App::CHECKERS, App::SNAKE, App::FLAPPY}) {
    a.screen = s;
    a.nav.active = false;
    a.draw(g);
    memcpy(with, px, sizeof with);
    a.nav.active = true;
    a.draw(g);
    wrong += !memcmp(with + 480 * 40, px + 480 * 40, 480 * 40 * 2);
    a.tap(240, 60);
    wrong += a.screen != App::MAP;
  }
  ok(!wrong, "directions are shown over every game, and a touch on them goes to the map");
  a.screen = App::CHESS;
  a.action();
  ok(a.screen == App::MAP, "the side button too");
  return bad != 0;
}
