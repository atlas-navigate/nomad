// Snake and Flappy. Both run by the clock, not by pictures drawn, so they are equally fast on every screen.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <functional>
namespace nomad {
class Snake {
 public:
  static constexpr int W = 19, H = 22;
  struct Cell { int8_t x, y; bool operator==(const Cell &o) const { return x == o.x && y == o.y; } };
  std::deque<Cell> body;                                // the head is in front
  Cell food{};
  int score = 0;
  bool alive = false, started = false;

  void begin(uint32_t seed) {
    seed_ = seed | 1;
    body = {{9, 12}, {9, 13}, {9, 14}};
    way_ = {0, -1};
    turns_.clear();
    score = 0;
    alive = true;
    started = false;
    at_ = 0;
    feed();
  }
  void turn(int dx, int dy) {                           // up to two turns are kept, so that a quick corner works
    const Cell last = turns_.empty() ? way_ : turns_.back();
    if (alive && !started) {
      started = true;
      if (dx + way_.x || dy + way_.y) {
        way_ = {int8_t(dx), int8_t(dy)};
      }
      return;
    }
    if (turns_.size() < 2 && dx * last.x + dy * last.y == 0) {
      turns_.push_back({int8_t(dx), int8_t(dy)});
    }
  }
  int pace() const { return std::max(85, 190 - score * 3); }                         // milliseconds for one step
  // True: something moved.
  bool tick(uint32_t ms) {
    if (!alive || !started) {
      at_ = 0;
      return false;
    }
    if (!at_ || ms - at_ > 1000) {                      // it just began, or something else kept NOMAD busy
      at_ = ms ? ms : 1;
      return false;
    }
    bool moved = false;
    while (alive && ms - at_ >= uint32_t(pace())) {
      at_ += pace();
      step();
      moved = true;
    }
    return moved;
  }

 private:
  Cell way_{0, -1};
  std::deque<Cell> turns_;
  uint32_t seed_ = 1, at_ = 0;
  int random(int n) {
    seed_ = seed_ * 1664525u + 1013904223u;
    return (seed_ >> 8) % n;
  }
  void feed() {
    int free = W * H - int(body.size());
    if (free <= 0) {                                    // the whole field is snake: won
      alive = false;
      return;
    }
    int k = random(free);
    for (int i = 0; i < W * H; i++) {
      const Cell c{int8_t(i % W), int8_t(i / W)};
      if (std::find(body.begin(), body.end(), c) == body.end() && k-- == 0) {
        food = c;
        return;
      }
    }
  }
  void step() {
    if (!turns_.empty()) {
      way_ = turns_.front();
      turns_.pop_front();
    }
    const Cell head{int8_t(body.front().x + way_.x), int8_t(body.front().y + way_.y)};
    const bool eats = head == food;
    if (!eats) {
      body.pop_back();                                  // the tail leaves first, so the head may follow it
    }
    if (head.x < 0 || head.y < 0 || head.x >= W || head.y >= H || std::find(body.begin(), body.end(), head) != body.end()) {
      alive = false;
      return;
    }
    body.push_front(head);
    if (eats) {
      score++;
      feed();
    }
  }
};

// Everything in pixels and seconds. The bird stays at BIRD_X and the world comes towards it.
class Flappy {
 public:
  static constexpr int TOP = 86, W = 480, H = 640, BIRD_X = 130, SIZE = 17, WALL = 74, APART = 250;                               // TOP: where it begins on the screen
  struct Wall { float x; int gap; bool passed; };       // gap: the middle of the opening
  std::deque<Wall> walls;
  float y = 0, speed = 0, far = 0;
  int score = 0;
  bool alive = false, started = false;

  void begin(uint32_t seed) {
    seed_ = seed | 1;
    walls.clear();
    y = H * .45f;
    speed = far = 0;
    score = 0;
    alive = true;
    started = false;
    at_ = 0;
  }
  int opening() const { return std::max(150, 205 - score); }
  void flap() {
    if (alive) {
      started = true;
      speed = -430;
    }
  }
  bool tick(uint32_t ms) {
    if (!alive || !started) {
      at_ = 0;
      return false;
    }
    if (!at_) {
      at_ = ms ? ms : 1;
      return false;
    }
    uint32_t gone = std::min<uint32_t>(ms - at_, 250);  // after a long pause the bird doesn't fall like a stone
    at_ = ms;
    for (; gone && alive; gone -= std::min<uint32_t>(gone, 8)) {
      step(std::min<uint32_t>(gone, 8) / 1000.f);       // small steps, so that nothing flies through a wall when pictures are slow
    }
    return true;
  }

 private:
  uint32_t seed_ = 1, at_ = 0;
  void step(float s) {
    speed = std::min(speed + 1350 * s, 640.f);
    y += speed * s;
    const float move = (150 + std::min(score, 40) * 1.5f) * s;
    far += move;
    for (auto &w : walls) {
      w.x -= move;
    }
    if (!walls.empty() && walls.front().x < -WALL) {
      walls.pop_front();
    }
    if (walls.empty() || walls.back().x < W - APART) {
      seed_ = seed_ * 1664525u + 1013904223u;
      const int room = opening() / 2 + 40;
      int gap = room + (seed_ >> 8) % (H - 2 * room);
      if (!walls.empty()) {                             // never so far from the last one that nobody could reach it
        gap = std::clamp(gap, walls.back().gap - 190, walls.back().gap + 190);
      }
      walls.push_back({walls.empty() ? W + 60.f : walls.back().x + APART, gap, false});
    }
    for (auto &w : walls) {
      const float nx = std::clamp(float(BIRD_X), w.x, w.x + WALL);                                                   // the nearest point of the wall
      for (int part : {0, 1}) {
        const float top = part ? w.gap + opening() / 2.f : -1000, bottom = part ? H + 1000 : w.gap - opening() / 2.f;
        const float ny = std::clamp(y, top, bottom);
        if (hypotf(nx - BIRD_X, ny - y) < SIZE - 2) {
          alive = false;
        }
      }
      if (!w.passed && w.x + WALL < BIRD_X) {
        w.passed = true;
        score++;
      }
    }
    if (y < SIZE) {
      y = SIZE;
      speed = std::max(speed, 0.f);
    }
    if (y > H - SIZE) {
      y = H - SIZE;
      alive = false;
    }
  }
};
}  // namespace nomad
