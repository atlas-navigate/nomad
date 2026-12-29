// The games: a page to pick one, two board games against NOMAD or a friend, Snake and Flappy. Part of App (app.h).
#pragma once
namespace nomad {
constexpr Color WHITE_PIECE = 0xFFFFFF, BLACK_PIECE = 0x15151E, RED_PIECE = 0xE8564F, LIGHT_SQUARE = 0x91A7C2, DARK_SQUARE = 0x4F6A8C, FLAP_WALL = 0x2E7D6B;
constexpr int BOARD_X = 12, BOARD_Y = 134, SQUARE = 57;

inline bool App::quick() const { return screen == FLAPPY && flappy_.alive && flappy_.started; }
inline void App::gameTick() {
  const bool here = lit && !lock.locked;
  if (screen != SNAKE || !here) {
    snake_.started = false;                             // it waits for the next swipe
  }
  if (screen != FLAPPY || !here) {
    flappy_.started = false;
  }
  dirty |= snake_.tick(ms) | flappy_.tick(ms);
  auto best = [this](uint16_t &kept, int score, bool alive, uint32_t &overAt) {
    if (!alive && !overAt) {
      overAt = std::max<uint32_t>(ms, 1);
      dirty = true;
      if (score > kept) {
        kept = std::min(score, 65535);
        if (onSettings) {
          onSettings();
        }
      }
    }
  };
  if (snake_.body.size()) {
    best(set.snakeBest, snake_.score, snake_.alive, overAt_);
  }
  if (flappy_.walls.size()) {
    best(set.flappyBest, flappy_.score, flappy_.alive, flapOverAt_);
  }

  if (mind_.state == Mind::DONE) {
    const uint32_t id = mind_.chess ? chess_.id : checkers_.id;
    const bool wanted = !mind_.drop && id == mind_.id;
    if (wanted && ms - askedAt_ < 500) {
      return;                                           // an answer in no time is hard to follow
    }
    if (wanted && mind_.chess) {
      chess_.play(mind_.cm);
    } else if (wanted) {
      checkers_.play(mind_.km);
    }
    mind_.state = Mind::FREE;
    dirty = true;
  }
  if (mind_.state == Mind::ASKED && mind_.id != (mind_.chess ? chess_.id : checkers_.id)) {
    mind_.drop = true;                                  // taken back, or a new game
  }
  const bool chess = screen == CHESS && chess_.computers(), checkers = screen == CHECKERS && checkers_.computers();
  if (mind_.state == Mind::FREE && here && (chess || checkers)) {
    mind_.chess = chess;
    mind_.id = chess ? chess_.id : checkers_.id;
    mind_.level = chess ? chess_.against : checkers_.against;
    mind_.past = chess ? chess_.past : checkers_.past;
    mind_.c = chess_.now;
    mind_.k = checkers_.now;
    mind_.seed = ms ^ mind_.id * 2654435761u;
    mind_.drop = false;
    askedAt_ = ms;
    mind_.state = Mind::ASKED;
    if (onThink) {
      onThink();
    } else {
      mind_.run();
    }
  }
}
// A turn that is coming up is shown over a game.
inline void App::turnBar(Gfx &g) {
  if (!nav.active || nav.nextStep >= nav.steps.size()) {
    return;
  }
  char far[20], what[160];
  const Step &s = nav.steps[nav.nextStep];
  distText(nav.toNextM(), far, 20);
  stepText(s, what, 160);
  g.round(8, 36, g.W - 16, 52, 18, NAV);
  arrow(g, s.turn, 18, 42, 40, TXT, s.exitNo);
  const int x = g.text(70, 48, far, F20, TXT);
  g.textFit(x + 14, 51, g.W - x - 40, s.road[0] ? s.road : what, F16, SOFTTXT);
  hit({0, 34, g.W, 56}, [this] { action(); });
}
inline void App::pieceArt(Gfx &g, int x, int y, int piece, bool chess) {
  if (chess) {
    static const char *LETTERS[] = {"", "P", "N", "B", "R", "Q", "K"};
    const char *l = LETTERS[abs(piece)];
    const int top = y - FCHESS.line / 2 + 6;
    const Color c = piece > 0 ? WHITE_PIECE : BLACK_PIECE, edge = piece > 0 ? BLACK_PIECE : 0xC9D3E0;
    for (auto &d : {V2{-1.f, 0.f}, V2{1.f, 0.f}, V2{0.f, -1.f}, V2{0.f, 1.f}}) {
      g.textC(x + int(d.x), top + int(d.y), l, FCHESS, edge);
    }
    g.textC(x, top, l, FCHESS, c);
    return;
  }
  const Color c = piece > 0 ? BLACK_PIECE : RED_PIECE;
  g.circle(x, y + 2, 23, 0x000000, 12);
  g.circle(x, y, 22, piece > 0 ? 0x8E95A8 : 0xFFD0CC);
  g.circle(x, y, 20.5f, c);
  g.ring(x, y, 14, 1.5f, piece > 0 ? 0x5A6072 : 0xFFB4AE);
  if (abs(piece) == Checkers::KING) {
    g.circle(x, y, 13, GOLD);
    g.textC(x, y - F16.line / 2, "K", F16, INK);
  }
}
inline void App::drawGames(Gfx &g) {
  scroll_ = 0;
  page(g, "Games");
  g.noClip();
  auto level = [](bool on, bool over, uint8_t against) { return std::string(!on ? "New game" : over ? "Finished" : against == A_FRIEND ? "Two players" : LEVELS[against].name); };
  struct { const char *name; std::string about; Screen to; } G[] = {
      {"Chess", level(chess_.on, chess_.end, chess_.against), CHESS},
      {"Checkers", level(checkers_.on, checkers_.end, checkers_.against), CHECKERS},
      {"Snake", set.snakeBest ? "Best: " + std::to_string(set.snakeBest) : "Swipe to steer", SNAKE},
      {"Flappy", set.flappyBest ? "Best: " + std::to_string(set.flappyBest) : "Touch to fly", FLAPPY}};
  for (int i = 0; i < 4; i++) {
    const int x = 12 + i % 2 * 232, y = 104 + i / 2 * 252, cx = x + 112, cy = y + 88;
    card(g, x, y, 224, 244, 24);
    switch (i) {
      case 0:
        g.round(cx - 57, cy - 57, 57, 57, 10, LIGHT_SQUARE);
        g.round(cx, cy, 57, 57, 10, LIGHT_SQUARE);
        g.round(cx, cy - 57, 57, 57, 10, DARK_SQUARE);
        g.round(cx - 57, cy, 57, 57, 10, DARK_SQUARE);
        pieceArt(g, cx - 28, cy - 28, Chess::KING, true);
        pieceArt(g, cx + 29, cy + 29, -Chess::KNIGHT, true);
        break;
      case 1:
        pieceArt(g, cx - 26, cy + 22, 1, false);
        pieceArt(g, cx + 26, cy + 22, -1, false);
        pieceArt(g, cx, cy - 26, -2, false);
        break;
      case 2:
        for (int k = 0; k < 5; k++) {
          static const int8_t AT[5][2] = {{-2, 1}, {-1, 1}, {-1, 0}, {0, 0}, {1, 0}};
          g.round(cx + AT[k][0] * 26 - 12, cy + AT[k][1] * 26 - 12, 24, 24, 8, k == 4 ? ACCENT : GREEN);
        }
        g.circle(cx + 56, cy - 26, 9, RED);
        break;
      default:
        g.round(cx + 34, cy - 58, 30, 50, 8, FLAP_WALL);
        g.round(cx + 34, cy + 32, 30, 30, 8, FLAP_WALL);
        birdArt(g, cx - 18, cy + 8, -.2f);
    }
    g.textC(cx, y + 166, G[i].name, F20, TXT);
    g.textC(cx, y + 198, G[i].about.c_str(), F13, DIM);
    hit({x, y, 224, 244}, [this, to = G[i].to] {
      const bool board = to == CHESS || to == CHECKERS, on = to == CHESS ? chess_.on && !chess_.end : checkers_.on && !checkers_.end;
      setupChess_ = to == CHESS;
      open(board && !on ? GAME_SETUP : to);
    });
  }
}
// Who plays, and how well.
inline void App::drawSetup(Gfx &g) {
  uint8_t &level = setupChess_ ? set.chessLevel : set.checkersLevel;
  page(g, setupChess_ ? "New game of chess" : "New game of checkers");
  heading(g, "Play against");
  for (int i = 0; i <= A_FRIEND; i++) {
    option(g, i == A_FRIEND ? "A friend, on this NOMAD" : LEVELS[i].name, i == A_FRIEND ? "You take turns on the same screen." : LEVELS[i].about, i == level, [this, i] {
      (setupChess_ ? set.chessLevel : set.checkersLevel) = i;
      if (onSettings) {
        onSettings();
      }
    });
  }
  if (level != A_FRIEND) {
    heading(g, "You play");
    toggle(g, setupChess_ ? "White, and begin" : "Black, and begin", !second_, [this] { second_ = !second_; }, second_ ? "NOMAD makes the first move." : "You make the first move.");
  }
  y_ += 8;
  bigButton(g, "Start", ACCENT, INK, [this] {
    if (setupChess_) {
      chess_.begin(set.chessLevel, second_);
    } else {
      checkers_.begin(set.checkersLevel, second_);
    }
    screen = setupChess_ ? CHESS : CHECKERS;            // in the place of this page, so that back leads to the games
    scroll_ = 0;
  });
  endPage(g);
}
template <class G>
inline void App::drawMatch(Gfx &g, Match<G> &m) {
  constexpr bool chess = std::is_same<G, Chess>::value;
  static const char *SIDES[2][2] = {{"Black", "Red"}, {"White", "Black"}};
  scroll_ = 0;
  header(g, chess ? "Chess" : "Checkers", true);
  turnBar(g);
  const bool alone = m.against != A_FRIEND;
  const std::string who = alone ? (m.now.side == m.me ? "You" : "NOMAD") : SIDES[chess][m.now.side], other = alone ? (m.now.side == m.me ? "NOMAD" : "You") : SIDES[chess][!m.now.side];
  std::string say;
  Color c = TXT;
  switch (m.end) {
    case Match<G>::GOING:
      say = m.computers() ? "NOMAD is thinking" : std::string(alone ? "Your turn" : who + "'s turn") + (m.now.check() ? ": check!" : m.now.forced() ? ": you must jump" : "");
      c = m.now.check() ? ORANGE : TXT;
      break;
    case Match<G>::WON:
      say = std::string(chess ? "Checkmate. " : "") + other + (other == "You" ? " win" : " wins");
      c = alone && m.now.side == m.me ? ORANGE : GREEN;
      break;
    case Match<G>::STUCK: say = "Stalemate: a draw"; break;
    case Match<G>::DRAW: say = "A draw"; break;
  }
  g.textC(g.W / 2, 100, say.c_str(), F20, c);

  std::vector<typename G::Move> all;
  if (m.mine()) {
    m.now.legal(all);
  }
  const int k = m.path.size();
  uint64_t next = 0, begins = 0, was = 0;
  for (auto &v : all) {
    begins |= 1ull << stepAt(v, 0);
    bool fits = k > 0;
    for (int i = 0; i < k; i++) {
      fits &= stepAt(v, i) == m.path[i];
    }
    if (fits) {
      next |= 1ull << stepAt(v, k) | 1ull << stepAt(v, steps(v) - 1);
    }
  }
  for (int i = 0; m.moved && i < steps(m.last); i++) {
    was |= 1ull << stepAt(m.last, i);
  }
  const bool turned = alone && m.me;
  for (int row = 0; row < 8; row++) {
    for (int col = 0; col < 8; col++) {
      const int q = turned ? row * 8 + 7 - col : (7 - row) * 8 + col, x = BOARD_X + col * SQUARE, y = BOARD_Y + row * SQUARE, cx = x + SQUARE / 2, cy = y + SQUARE / 2;
      const uint64_t bit = 1ull << q;
      const bool picked = std::find(m.path.begin(), m.path.end(), q) != m.path.end();
      Color c = Checkers::dark(q) ? DARK_SQUARE : LIGHT_SQUARE;
      c = picked ? mix(c, ACCENT, .55f) : was & bit ? mix(c, GOLD, .38f) : c;
      g.rect(x, y, SQUARE, SQUARE, c);
      if (chess && m.now.check() && m.now.b[q] == (m.now.side ? -Chess::KING : int(Chess::KING))) {
        g.rect(x, y, SQUARE, SQUARE, mix(c, RED, .6f));
      }
      if (m.now.b[q]) {
        pieceArt(g, cx, cy, m.now.b[q], chess);
      }
      if (next & bit) {
        if (m.now.b[q]) {
          g.ring(cx, cy, 25, 3, ACCENT);
        } else {
          g.circle(cx, cy, 9, INK);
          g.circle(cx, cy, 7.5f, ACCENT);
        }
      } else if (!k && m.now.forced() && begins & bit) {
        g.ring(cx, cy, 24, 3, ACCENT);                  // these can jump
      }
      hit({x, y, SQUARE, SQUARE}, [this, &m, q] { touchBoard(m, q); });
    }
  }
  int y = BOARD_Y + 8 * SQUARE + 8;
  g.textC(g.W / 2, y, alone ? (std::string("Against NOMAD: ") + LEVELS[m.against].name).c_str() : "Two players", F13, DIM);
  y += 26;
  const bool over = m.end != Match<G>::GOING;
  auto under = [&](int x, const char *t, bool on, bool strong, std::function<void()> f) {
    if (strong) {
      g.round(x, y, 224, 52, 26, ACCENT);
    } else {
      card(g, x, y, 224, 52, 26);
    }
    g.textC(x + 112, y + 15, t, F16, strong ? INK : on ? TXT : DIM);
    if (on) {
      hit({x, y, 224, 52}, std::move(f));
    }
  };
  under(12, "Take back", m.canTakeBack(), false, [&m] { m.takeBack(); });
  under(244, "New game", true, over, [this, over] {
    auto go = [this] {
      setupChess_ = screen == CHESS;
      screen = GAME_SETUP;
      scroll_ = 0;
    };
    if (over) {
      go();
    } else {
      confirm({"New game?", "The game you are playing is then gone.", "New game", false, go});
    }
  });
}
template <class G>
inline void App::touchBoard(Match<G> &m, int q) {
  if (!m.mine()) {
    return;
  }
  const char *say = nullptr;
  const auto done = m.touch(q, &say);
  if (say) {
    toast(say);
  }
  if (done.size() == 1) {
    m.play(done[0]);
  } else if (done.size() > 1) {
    if constexpr (std::is_same<G, Chess>::value) {      // a pawn at the other end
      Pick p{"Your pawn becomes a", "", {{"Queen", Chess::QUEEN}, {"Rook", Chess::ROOK}, {"Bishop", Chess::BISHOP}, {"Knight", Chess::KNIGHT}}, -1, [this, done, id = m.id](int v) {
        for (auto &one : done) {
          if (one.promote == v && chess_.id == id) {
            chess_.play(one);
            return;
          }
        }
      }};
      choose(p);
    }
  }
}

// ---------------------------------------------------------------- Snake
inline void App::overBox(Gfx &g, int y, const char *title, int score, int best, uint32_t overAt, std::function<void()> again) {
  g.round(60, y, 360, 200, 26, NAV);
  g.textC(g.W / 2, y + 22, title, F28, TXT);
  g.textC(g.W / 2, y + 66, (std::to_string(score) + (score == 1 ? " point" : " points") + (score && score >= best ? ", your best!" : ". Your best is " + std::to_string(best))).c_str(), F16, SOFTTXT);
  g.round(90, y + 116, 300, 58, 29, ACCENT);
  g.textC(g.W / 2, y + 131, "Play again", F20, INK);
  if (ms - overAt > 600) {                              // not by the last hectic touch
    hit({90, y + 116, 300, 58}, std::move(again));
  } else {
    dirty = true;
  }
}
inline void App::drawSnake(Gfx &g) {
  constexpr int CELL = 24, X = 12, Y = 100;
  if (snake_.body.empty()) {
    snake_.begin(ms * 2654435761u + now);
    overAt_ = 0;
  }
  scroll_ = 0;
  header(g, "Snake", true);
  const std::string score = std::to_string(snake_.score);
  g.text(g.W - 24 - Gfx::width(F28, score.c_str()), 48, score.c_str(), F28, ACCENT);
  turnBar(g);
  card(g, X, Y, Snake::W * CELL, Snake::H * CELL, 14);
  g.circle(X + snake_.food.x * CELL + CELL / 2, Y + snake_.food.y * CELL + CELL / 2, 9, RED);
  const int n = snake_.body.size();
  for (int i = n - 1; i >= 0; i--) {
    const auto &c = snake_.body[i];
    const int x = X + c.x * CELL, y = Y + c.y * CELL;
    const Color color = i ? mix(GREEN, mix(GREEN, BG, .55f), float(i) / n) : ACCENT;
    g.round(x + 1, y + 1, CELL - 2, CELL - 2, 7, color);
    if (i) {                                            // joined with the one in front
      const auto &f = snake_.body[i - 1];
      g.rect(std::min(x, X + f.x * CELL) + (c.x != f.x ? CELL / 2 : 1), std::min(y, Y + f.y * CELL) + (c.y != f.y ? CELL / 2 : 1), c.x != f.x ? CELL : CELL - 2, c.y != f.y ? CELL : CELL - 2, color);
    }
  }
  const auto &h = snake_.body.front();
  for (int side : {-1, 1}) {
    g.circle(X + h.x * CELL + CELL / 2 + side * 5, Y + h.y * CELL + CELL / 2 - 2, 2.6f, INK);
  }
  g.textC(g.W / 2, Y + Snake::H * CELL + 18, set.snakeBest ? ("Your best: " + std::to_string(set.snakeBest)).c_str() : "Eat the red dots. Don't touch the edge or yourself.", F16, DIM);
  if (!snake_.alive) {
    overBox(g, 260, Snake::W * Snake::H == n ? "You filled it all!" : "Game over", snake_.score, set.snakeBest, overAt_, [this] { snake_.body.clear(); });
  } else if (!snake_.started) {
    g.textC(g.W / 2, 200, "Swipe to start and to steer", F20, TXT);
  }
}

// ---------------------------------------------------------------- Flappy
inline void App::birdArt(Gfx &g, float x, float y, float tilt) {
  const float c = cosf(tilt), s = sinf(tilt);
  auto at = [&](float px, float py) { return V2{x + px * c - py * s, y + px * s + py * c}; };
  const V2 tail[] = {at(-13, -3), at(-27, -9), at(-24, 5)}, beak[] = {at(14, -5), at(27, 1), at(13, 6)};
  g.polygon({tail[0], tail[1], tail[2]}, {3}, 0xE0962A);
  g.polygon({beak[0], beak[1], beak[2]}, {3}, 0xFF7A3D);
  g.circle(x, y, 17, GOLD);
  const V2 belly = at(2, 7), wing = at(-6, 1), eye = at(7, -6);
  g.circle(belly.x, belly.y, 9, 0xFFE9B0);
  g.circle(wing.x, wing.y, 8, 0xE0962A);
  g.circle(eye.x, eye.y, 5, 0xFFFFFF);
  g.circle(eye.x + 1.5f, eye.y, 2.4f, INK);
}
inline void App::drawFlappy(Gfx &g) {
  if (flappy_.walls.empty() && !flappy_.alive) {
    flappy_.begin(ms * 2654435761u + now);
    flapOverAt_ = 0;
  }
  scroll_ = 0;
  g.picture(back_.wall.data());
  g.setClip({0, 34, g.W, bar_ - 34});
  const int half = flappy_.opening() / 2;
  for (auto &w : flappy_.walls) {
    const int x = int(w.x), top = Flappy::TOP + w.gap - half, low = Flappy::TOP + w.gap + half;
    for (int part : {0, 1}) {
      const int y = part ? low : 0, h = part ? bar_ + 30 - low : top - y;
      g.round(x, y, Flappy::WALL, h, 14, FLAP_WALL);
      g.rect(x + 10, y + (part ? 14 : 0), 7, h - 14, 0x59B09A);
      g.round(x - 5, part ? low : top - 24, Flappy::WALL + 10, 24, 9, 0x3E9A84);
    }
  }
  birdArt(g, Flappy::BIRD_X, Flappy::TOP + flappy_.y, std::clamp(flappy_.speed / 900, -.5f, .9f));
  g.noClip();
  icon(g, 9, 28, 66, TXT);
  hit({0, 36, 64, 56}, [this] { back(); });
  if (nav.active) {
    turnBar(g);
  }
  if (!flappy_.alive) {
    overBox(g, 260, "Game over", flappy_.score, set.flappyBest, flapOverAt_, [this] { flappy_.walls.clear(); });
    return;
  }
  g.textC(g.W / 2, nav.active ? 100 : 46, std::to_string(flappy_.score).c_str(), F44, TXT);
  if (!flappy_.started) {
    g.textC(g.W / 2, 190, "Touch the screen to fly", F20, TXT);
    if (set.flappyBest) {
      g.textC(g.W / 2, 226, ("Your best: " + std::to_string(set.flappyBest)).c_str(), F16, SOFTTXT);
    }
  }
}
}  // namespace nomad
