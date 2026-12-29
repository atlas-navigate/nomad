// How NOMAD looks: four backgrounds, six highlight colors, and the pictures behind the glass. Portable.
// The pictures are made once, when the look is chosen. A glass card is then only a piece copied from one of them, which costs less than filling it with a color.
#pragma once
#include <vector>
#include "gfx.h"
namespace nomad {
struct Look {
  const char *name;
  Color sky[4];                                         // from the top to the horizon
  Color sun, haze;                                      // two soft lights in the sky
  Color hills[4];                                       // from far to near
  Color bg, card, line, txt, dim, nav;                  // solid colors in the same family: dark ground, card, thin line, text, quiet text, direction card
};
constexpr Look LOOKS[] = {
    {"Dusk", {0x1D1A4A, 0x3A2B6C, 0x6E4486, 0xB06A8C}, 0xFFB3A6, 0x2C8FC6, {0x5E3D78, 0x452F66, 0x2F2450, 0x1A1534}, 0x15112A, 0x2A2344, 0x453C66, 0xF7F5FF, 0xBDB5D6, 0x2B2160},
    {"Midnight", {0x0B1220, 0x11203A, 0x1B3557, 0x2F5878}, 0x7FC4E8, 0x3A5BD0, {0x1E3A57, 0x172C45, 0x112135, 0x0B1623}, 0x0D141D, 0x1B2836, 0x34465A, 0xF2F6FA, 0xA9B8C7, 0x0C3A57},
    {"Forest", {0x0C1F24, 0x14393A, 0x265548, 0x4C7A5C}, 0xC2C08C, 0x2FA39A, {0x2C5F4E, 0x20493E, 0x16342E, 0x0D211F}, 0x0C1917, 0x1A302B, 0x35514A, 0xF2F8F4, 0xAFC4BA, 0x114237},
    {"Graphite", {0x16171B, 0x24262C, 0x373A41, 0x4E525B}, 0xA4AAB6, 0x77808F, {0x3B3E46, 0x2D3037, 0x212329, 0x16171B}, 0x121316, 0x26282E, 0x44474F, 0xF6F6F8, 0xB9BCC4, 0x2C3340},
};
constexpr int LOOK_COUNT = sizeof(LOOKS) / sizeof(LOOKS[0]);
struct Accent { const char *name; Color c; };
constexpr Accent ACCENTS[] = {{"Cyan", 0x2CE5EE}, {"Orange", 0xFF9248}, {"Green", 0x5CE0A4}, {"Pink", 0xFF9CC2}, {"Gold", 0xFFCB45}, {"Blue", 0x7DBBFF}};
constexpr int ACCENT_COUNT = sizeof(ACCENTS) / sizeof(ACCENTS[0]);

inline Color mix(Color a, Color b, float t) {           // t = 0 gives a, 1 gives b
  Color o = 0;
  for (int s = 0; s < 24; s += 8) {
    float x = a >> s & 255, y = b >> s & 255;
    o |= Color(std::clamp(x + (y - x) * t + .5f, 0.f, 255.f)) << s;
  }
  return o;
}

class Backdrop {
 public:
  static constexpr int W = 480, H = 800;
  std::vector<uint16_t> wall, calm, glass;              // home and lock screen; every other page; what shows through a card
  int made = -1;
  void make(int look) {
    if (look == made) {
      return;
    }
    made = look;
    const Look &l = LOOKS[look];
    for (auto v : {&wall, &calm, &glass}) {
      v->resize(size_t(W) * H);
    }
    small_.assign(size_t(SW) * SH * 3, 0);
    paint(l);
    for (int i = 0; i < 3; i++) {
      blur();
    }
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < W; x++) {
        float c[3];
        smooth(x, y, c);
        float dark[3], pane[3];
        for (int k = 0; k < 3; k++) {
          const float base = l.bg >> (16 - 8 * k) & 255, card = l.card >> (16 - 8 * k) & 255;
          dark[k] = base + (c[k] - base) * .20f;
          pane[k] = card + (c[k] - card) * .20f;
        }
        calm[y * W + x] = dither(dark, x, y);
        glass[y * W + x] = dither(pane, x, y);
      }
    }
    small_.clear();
    small_.shrink_to_fit();
  }

 private:
  static constexpr int SW = W / 8, SH = H / 8;
  std::vector<float> small_;                            // the picture at an eighth of its size, to blur it cheaply

  static uint16_t dither(const float *c, int x, int y) {
    const float d = (Gfx::bayer(x, y) + .5f) / 64;
    const int r = std::min(31, int(c[0] * (31 / 255.f) + d)), g = std::min(63, int(c[1] * (63 / 255.f) + d)), b = std::min(31, int(c[2] * (31 / 255.f) + d));
    return uint16_t(r << 11 | g << 5 | b);
  }
  static void add(float *c, Color to, float t) {
    for (int k = 0; k < 3; k++) {
      c[k] += ((to >> (16 - 8 * k) & 255) - c[k]) * t;
    }
  }
  void paint(const Look &l) {
    static const float AT[4] = {0, .34f, .56f, .74f};   // where the sky's colors sit
    std::vector<float> top(4 * W);                      // the ridge of each hill, for every column
    for (int k = 0; k < 4; k++) {
      static const float BASE[4] = {560, 612, 672, 738}, HIGH[4] = {20, 26, 24, 18}, LONG[4] = {210, 170, 240, 190}, FROM[4] = {.4f, 2.1f, 4.0f, 1.2f};
      for (int x = 0; x < W; x++) {
        top[k * W + x] = BASE[k] + HIGH[k] * sinf(x / LONG[k] + FROM[k]) + HIGH[k] * .45f * sinf(x / (LONG[k] * .43f) + FROM[k] * 2);
      }
    }
    for (int y = 0; y < H; y++) {
      const float f = float(y) / H;
      int i = 0;
      while (i < 2 && f > AT[i + 1]) {
        i++;
      }
      const Color sky = mix(l.sky[i], l.sky[i + 1], std::clamp((f - AT[i]) / (AT[i + 1] - AT[i]), 0.f, 1.f));
      for (int x = 0; x < W; x++) {
        float c[3] = {float(sky >> 16), float(sky >> 8 & 255), float(sky & 255)};
        auto light = [&](float cx, float cy, float rx, float ry, Color to, float most) {
          const float dx = (x - cx) / rx, dy = (y - cy) / ry, d = dx * dx + dy * dy;
          if (d < 1) {
            add(c, to, most * (1 - d) * (1 - d));
          }
        };
        light(60, 330, 340, 280, l.haze, .30f);
        light(340, 540, 330, 230, l.sun, .42f);
        light(340, 536, 90, 70, l.sun, .38f);
        for (int k = 0; k < 4; k++) {
          const float in = std::clamp(y - top[k * W + x] + .5f, 0.f, 1.f);
          if (in > 0) {
            add(c, mix(l.hills[k], l.bg, std::clamp((y - top[k * W + x]) / 260, 0.f, .55f)), in);
          }
        }
        wall[y * W + x] = dither(c, x, y);
        for (int k = 0; k < 3; k++) {
          small_[((y / 8) * SW + x / 8) * 3 + k] += c[k] / 64;
        }
      }
    }
  }
  void blur() {
    static constexpr int R = 3;
    std::vector<float> o(small_.size());
    for (int pass = 0; pass < 2; pass++) {
      for (int y = 0; y < SH; y++) {
        for (int x = 0; x < SW; x++) {
          for (int k = 0; k < 3; k++) {
            float s = 0;
            for (int d = -R; d <= R; d++) {
              const int a = pass ? x : std::clamp(x + d, 0, SW - 1), b = pass ? std::clamp(y + d, 0, SH - 1) : y;
              s += small_[(b * SW + a) * 3 + k];
            }
            o[(y * SW + x) * 3 + k] = s / (2 * R + 1);
          }
        }
      }
      small_.swap(o);
    }
  }
  void smooth(int x, int y, float *c) const {           // the small picture, back at full size
    const float u = std::clamp((x + .5f) / 8 - .5f, 0.f, SW - 1.001f), v = std::clamp((y + .5f) / 8 - .5f, 0.f, SH - 1.001f);
    const int a = u, b = v;
    const float fu = u - a, fv = v - b;
    const float *p = &small_[(b * SW + a) * 3], *q = p + SW * 3;
    for (int k = 0; k < 3; k++) {
      c[k] = (p[k] * (1 - fu) + p[k + 3] * fu) * (1 - fv) + (q[k] * (1 - fu) + q[k + 3] * fu) * fv;
    }
  }
};
}  // namespace nomad
