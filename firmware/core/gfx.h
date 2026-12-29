// Software drawing into an RGB565 frame: antialiased fills, strokes and text. No dependencies.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
namespace nomad {
typedef uint32_t Color;                                                   // 0xRRGGBB
struct V2 { float x, y; };
struct Font { int size, ascent, line; const uint8_t *bits; struct G { uint32_t off; uint8_t w, h; int8_t x, y; uint8_t adv; }; const G *g; uint16_t atlasW; };   // ASCII 32..126, 4 bpp
struct Rect { int x, y, w, h; bool has(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; } };
class Gfx {
 public:
  uint16_t *px; int W, H; Rect clip;
  Gfx(uint16_t *p, int w, int h) : px(p), W(w), H(h), clip{0, 0, w, h} {}
  static uint16_t c565(Color c) { return ((c >> 8) & 0xF800) | ((c >> 5) & 0x7E0) | ((c >> 3) & 0x1F); }
  void setClip(Rect r) { int x0 = std::max(0, r.x), y0 = std::max(0, r.y); clip = {x0, y0, std::min(W, r.x + r.w) - x0, std::min(H, r.y + r.h) - y0}; }
  void noClip() { clip = {0, 0, W, H}; }
  inline void blend(int x, int y, uint16_t c, int a) {                    // a: 0..32
    uint16_t &d = px[y * W + x]; if (a >= 32) { d = c; return; } if (a <= 0) return;
    uint32_t b = (d | (uint32_t(d) << 16)) & 0x07E0F81F, f = (c | (uint32_t(c) << 16)) & 0x07E0F81F; b = (b + (((f - b) * a) >> 5)) & 0x07E0F81F; d = uint16_t(b | (b >> 16));
  }
  void rect(int x, int y, int w, int h, Color c, int a = 32) { int x0 = std::max(x, clip.x), y0 = std::max(y, clip.y), x1 = std::min(x + w, clip.x + clip.w), y1 = std::min(y + h, clip.y + clip.h); uint16_t k = c565(c); for (int j = y0; j < y1; j++) { if (a >= 32) std::fill(px + j * W + x0, px + j * W + std::max(x0, x1), k); else for (int i = x0; i < x1; i++) blend(i, j, k, a); } }
  void round(int x, int y, int w, int h, float r, Color c, int a = 32) {
    uint16_t k = c565(c); r = std::min(r, std::min(w, h) / 2.f);
    for (int j = std::max(y, clip.y); j < std::min(y + h, clip.y + clip.h); j++) { float dy = std::max(std::max(y + r - (j + .5f), (j + .5f) - (y + h - r)), 0.f);
      for (int i = std::max(x, clip.x); i < std::min(x + w, clip.x + clip.w); i++) { if (dy > 0) { float dx = std::max(std::max(x + r - (i + .5f), (i + .5f) - (x + w - r)), 0.f); if (dx > 0) { float d = r - sqrtf(dx * dx + dy * dy) + .5f; if (d < 1) { blend(i, j, k, int(std::max(0.f, d) * a)); continue; } } } blend(i, j, k, a); } }
  }
  // ---- glass. The pictures come from look.h; without them a card is one color.
  const uint16_t *pane = nullptr;                                          // what shows through a card, as large as the screen
  void picture(const uint16_t *p) { for (int j = clip.y; j < clip.y + clip.h; j++) memcpy(px + j * W + clip.x, p + j * W + clip.x, size_t(clip.w) * 2); }
  // How far a pixel is inside a rounded box, in pixels. Below zero is outside.
  static float inside(int i, int j, int x, int y, int w, int h, float r, int ends = 3) {
    const float l = i + .5f - x, t = j + .5f - y, m = std::min(l, w - l), n = std::min(ends & 1 ? t : 1e6f, ends & 2 ? h - t : 1e6f);
    return m < r && n < r ? r - sqrtf((r - m) * (r - m) + (r - n) * (r - n)) : std::min(m, n);
  }
  // Screens have 65,536 colors. This pattern hides the stripes that a soft change of color would show. 0 to 63.
  static int bayer(int x, int y) {
    static const uint8_t B[8][8] = {{0, 32, 8, 40, 2, 34, 10, 42}, {48, 16, 56, 24, 50, 18, 58, 26}, {12, 44, 4, 36, 14, 46, 6, 38}, {60, 28, 52, 20, 62, 30, 54, 22},
                                    {3, 35, 11, 43, 1, 33, 9, 41}, {51, 19, 59, 27, 49, 17, 57, 25}, {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21}};
    return B[y & 7][x & 7];
  }
  // Draws row j of a rounded box with a thin light line just inside its edge. Only the ends of a row need the exact distance.
  template <class From, class Middle> void paneRow(int j, int x, int y, int w, int h, float r, int ends, const From &from, const Middle &middle) {
    const int x0 = std::max(x, clip.x), x1 = std::min(x + w, clip.x + clip.w);
    const float dy = std::max(ends & 1 ? y + r - (j + .5f) : 0.f, ends & 2 ? (j + .5f) - (y + h - r) : 0.f);
    int skip = 0, side = 2;                                               // where the round corner starts and ends on this row
    if (dy > 0) {
      auto reach = [&](float q) { return r - sqrtf(std::max(0.f, q * q - dy * dy)); };
      skip = std::max(0, int(reach(r + .5f) - .5f));
      side = std::max(2, int(reach(r - 1.5f)) + 1);
    }
    side = std::min(side, w / 2);
    const int m0 = std::clamp(x + side, x0, x1), m1 = std::clamp(x + w - side, m0, x1);
    auto edge = [&](int i) {
      const float d = inside(i, j, x, y, w, h, r, ends);
      if (d > -.5f) {
        blend(i, j, from(i), d >= .5f ? 32 : int((d + .5f) * 32));
        blend(i, j, 0xFFFF, int(std::max(0.f, 1 - fabsf(d - .5f)) * 5));
      }
    };
    for (int i = std::max(x0, x + skip); i < m0; i++) {
      edge(i);
    }
    middle(m0, m1);
    for (int i = m1; i < std::min(x1, x + w - skip); i++) {
      edge(i);
    }
    if ((ends & 1 && j == y) || (ends & 2 && j == y + h - 1)) {
      for (int i = m0; i < m1; i++) {
        blend(i, j, 0xFFFF, j == y ? 6 : 3);
      }
    }
  }
  // A card of glass. `ends`: 1 has a rounded top, 2 a rounded bottom, 3 both, so that rows can be joined into one card.
  void glass(int x, int y, int w, int h, float r, Color plain, int ends = 3) {
    r = std::min(r, std::min(w, h) / 2.f);
    const uint16_t flat = c565(plain);
    for (int j = std::max(y, clip.y); j < std::min(y + h, clip.y + clip.h); j++) {
      const uint16_t *from = pane ? pane + j * W : nullptr;
      paneRow(j, x, y, w, h, r, ends, [&](int i) { return from ? from[i] : flat; }, [&](int a, int b) {
        if (from) {
          memcpy(px + j * W + a, from + a, size_t(b - a) * 2);
        } else {
          std::fill(px + j * W + a, px + j * W + b, flat);
        }
      });
    }
  }
  // The same over something that moves, such as the map: what is there already is blurred, then tinted. In whole numbers, because the board draws the map often.
  void frost(int x, int y, int w, int h, float r, Color tint, int strength) {
    constexpr int S = 4, R = 2;                                           // works on a picture a quarter of the size
    const int X0 = std::max(x, 0), Y0 = std::max(y, 0), X1 = std::min(x + w, W), Y1 = std::min(y + h, H);
    if (X1 - X0 < S || Y1 - Y0 < S) {
      return;
    }
    const int sw = (X1 - X0 + S - 1) / S, sh = (Y1 - Y0 + S - 1) / S, n = sw * sh;
    frost_.resize(size_t(n) * 6 + size_t(sw) * 3);
    int *a = frost_.data(), *b = a + n * 3, *line = b + n * 3;
    for (int j = 0; j < sh; j++) {
      for (int i = 0; i < sw; i++) {                                      // red, green and blue from 0 to 63 * 256
        const int p = X0 + i * S, q = Y0 + j * S, p2 = std::min(p + 2, X1 - 1), q2 = std::min(q + 2, Y1 - 1);
        int *o = a + (j * sw + i) * 3;
        o[0] = o[1] = o[2] = 0;
        for (uint16_t c : {px[q * W + p], px[q * W + p2], px[q2 * W + p], px[q2 * W + p2]}) {
          o[0] += (c >> 11) << 7;
          o[1] += (c >> 5 & 63) << 6;
          o[2] += (c & 31) << 7;
        }
      }
    }
    for (int pass = 0; pass < 4; pass++) {                                // along the rows, then down, twice. A running sum: the same work for any width
      const bool tall = pass & 1;
      const int lines = tall ? sw : sh, len = tall ? sh : sw, step = tall ? sw * 3 : 3, next = tall ? 3 : sw * 3;
      for (int l = 0; l < lines; l++) {
        for (int k = 0; k < 3; k++) {
          const int *in = a + l * next + k;
          int *out = b + l * next + k, sum = 0;
          for (int d = -R; d <= R; d++) {
            sum += in[std::clamp(d, 0, len - 1) * step];
          }
          for (int i = 0; i < len; i++) {
            out[i * step] = sum * 205 >> 10;                              // divided by 5
            sum += in[std::min(i + R + 1, len - 1) * step] - in[std::max(i - R, 0) * step];
          }
        }
      }
      std::swap(a, b);
    }
    const int T[3] = {int(tint >> 16 & 255) * 63 / 255 * 256, int(tint >> 8 & 255) * 63 / 255 * 256, int(tint & 255) * 63 / 255 * 256};
    r = std::min(r, std::min(w, h) / 2.f);
    for (int j = std::max(Y0, clip.y); j < std::min(Y1, clip.y + clip.h); j++) {
      const int v = std::max(0, (j - Y0) * 2 - 3), v0 = std::min(v / 8, sh - 1), v1 = std::min(v0 + 1, sh - 1), f = v % 8;
      const int *p = a + v0 * sw * 3, *q = a + v1 * sw * 3;
      for (int i = 0; i < sw * 3; i++) {
        const int c = (p[i] * (8 - f) + q[i] * f) >> 3;
        line[i] = c + ((T[i % 3] - c) * strength >> 5);
      }
      auto at = [&](int i) {
        const int u = std::max(0, (i - X0) * 2 - 3), u0 = std::min(u / 8, sw - 1), u1 = std::min(u0 + 1, sw - 1), f = u % 8, grain = bayer(i, j) * 4;
        const int *p = line + u0 * 3, *q = line + u1 * 3;
        const int red = (p[0] * (8 - f) + q[0] * f) >> 3, green = (p[1] * (8 - f) + q[1] * f) >> 3, blue = (p[2] * (8 - f) + q[2] * f) >> 3;
        return uint16_t(std::min(31, (red + grain * 2) >> 9) << 11 | std::min(63, (green + grain) >> 8) << 5 | std::min(31, (blue + grain * 2) >> 9));
      };
      paneRow(j, x, y, w, h, r, 3, at, [&](int from, int to) {
        for (int i = from; i < to; i++) {
          px[j * W + i] = at(i);
        }
      });
    }
  }
  void circle(float cx, float cy, float r, Color c, int a = 32) { uint16_t k = c565(c); for (int j = std::max<int>(clip.y, cy - r - 1); j <= std::min<int>(clip.y + clip.h - 1, cy + r + 1); j++) for (int i = std::max<int>(clip.x, cx - r - 1); i <= std::min<int>(clip.x + clip.w - 1, cx + r + 1); i++) { float dx = i + .5f - cx, dy = j + .5f - cy, d = r - sqrtf(dx * dx + dy * dy) + .5f; if (d > 0) blend(i, j, k, int(std::min(1.f, d) * a)); } }
  void ring(float cx, float cy, float r, float w, Color c, int a = 32) { uint16_t k = c565(c); float o = r + w / 2; for (int j = std::max<int>(clip.y, cy - o - 1); j <= std::min<int>(clip.y + clip.h - 1, cy + o + 1); j++) for (int i = std::max<int>(clip.x, cx - o - 1); i <= std::min<int>(clip.x + clip.w - 1, cx + o + 1); i++) { float dx = i + .5f - cx, dy = j + .5f - cy, d = w / 2 - fabsf(sqrtf(dx * dx + dy * dy) - r) + .5f; if (d > 0) blend(i, j, k, int(std::min(1.f, d) * a)); } }
  void line(V2 a, V2 b, float w, Color c, int alpha = 32) {               // round caps
    float r = w / 2, dx = b.x - a.x, dy = b.y - a.y, L2 = dx * dx + dy * dy; uint16_t k = c565(c);
    float cx0 = clip.x, cy0 = clip.y, cx1 = clip.x + clip.w, cy1 = clip.y + clip.h; if (std::max(a.x, b.x) + r + 1 < cx0 || std::min(a.x, b.x) - r - 1 > cx1 || std::max(a.y, b.y) + r + 1 < cy0 || std::min(a.y, b.y) - r - 1 > cy1) return;
    int y0 = std::max(cy0, floorf(std::min(a.y, b.y) - r - 1)), y1 = std::min(cy1 - 1, ceilf(std::max(a.y, b.y) + r + 1)); float inv = L2 > 0 ? 1 / L2 : 0, R = r + .5f, vert = fabsf(dy) > 1e-4f ? dx / dy : 0, ext = fabsf(dy) > 1e-4f ? R * sqrtf(L2) / fabsf(dy) : 1e9f; float lo = std::min(a.x, b.x) - R, hi = std::max(a.x, b.x) + R;
    for (int y = y0; y <= y1; y++) { float py = y + .5f, xl = lo, xh = hi; if (ext < 1e8f) { float xc = a.x + (py - a.y) * vert; xl = std::max(lo, xc - ext - 1); xh = std::min(hi, xc + ext + 1); }
      for (int x = std::max<int>(cx0, xl); x <= std::min<int>(cx1 - 1, xh + 1); x++) { float qx = x + .5f - a.x, qy = py - a.y, t = std::clamp((qx * dx + qy * dy) * inv, 0.f, 1.f), ex = qx - t * dx, ey = qy - t * dy, d2 = ex * ex + ey * ey; if (d2 >= R * R) continue; float d = R - sqrtf(d2); blend(x, y, k, d >= 1 ? alpha : int(d * alpha)); } }
  }
  void polygon(const std::vector<V2> &p, const std::vector<int> &ends, Color c, int alpha = 32) {     // even-odd, 4 sub-scanlines
    if (p.size() < 3) return; float my = 1e9, My = -1e9; for (auto &q : p) my = std::min(my, q.y), My = std::max(My, q.y); int y0 = std::max(clip.y, (int)floorf(my)), y1 = std::min(clip.y + clip.h - 1, (int)ceilf(My)); if (y0 > y1) return; uint16_t k = c565(c);
    int n = clip.w; cov_.assign(n + 2, 0); struct Ed { float x0, y0, x1, y1; }; static thread_local std::vector<Ed> ed; ed.clear(); int s = 0; for (int e : ends) { for (int i = s; i < e; i++) { V2 a = p[i], b = p[i + 1 < e ? i + 1 : s]; if (a.y == b.y) continue; if (a.y > b.y) std::swap(a, b); if (b.y < y0 || a.y > y1 + 1) continue; ed.push_back({a.x, a.y, b.x, b.y}); } s = e; }
    std::sort(ed.begin(), ed.end(), [](const Ed &a, const Ed &b) { return a.y0 < b.y0; }); std::vector<float> xs; std::vector<int> act; size_t ne = 0;
    for (int y = y0; y <= y1; y++) { std::fill(cov_.begin(), cov_.end(), 0.f); bool any = false; while (ne < ed.size() && ed[ne].y0 < y + 1) act.push_back(ne++); act.erase(std::remove_if(act.begin(), act.end(), [&](int i) { return ed[i].y1 <= y; }), act.end());
      for (int q = 0; q < 4; q++) { float sy = y + .125f + q * .25f; xs.clear(); for (int i : act) if (ed[i].y0 <= sy && ed[i].y1 > sy) xs.push_back(ed[i].x0 + (sy - ed[i].y0) * (ed[i].x1 - ed[i].x0) / (ed[i].y1 - ed[i].y0)); std::sort(xs.begin(), xs.end());
        for (size_t i = 0; i + 1 < xs.size(); i += 2) { float a = std::clamp(xs[i] - clip.x, 0.f, (float)n), b = std::clamp(xs[i + 1] - clip.x, 0.f, (float)n); if (b <= a) continue; any = true; int ia = a, ib = b; if (ia == ib) { cov_[ia] += (b - a) * .25f; cov_[ia + 1] -= (b - a) * .25f; } else { float fa = (ia + 1 - a) * .25f; cov_[ia] += fa; cov_[ia + 1] += .25f - fa; float fb = (b - ib) * .25f; cov_[ib] += fb - .25f; cov_[ib + 1] -= fb; } } }
      if (!any) continue; float acc = 0; for (int x = 0; x < n; x++) { acc += cov_[x]; if (acc > .02f) blend(clip.x + x, y, k, acc > .98f ? alpha : int(acc * alpha)); } }
  }
  static int width(const Font &f, const char *s) { int w = 0; for (; *s; s++) { unsigned c = (unsigned char)*s; if (c >= 32 && c < 127) w += f.g[c - 32].adv; } return w; }
  int text(int x, int y, const char *s, const Font &f, Color c, int a = 32) {                          // y is the top of the line
    uint16_t k = c565(c); for (; *s; s++) { unsigned ch = (unsigned char)*s; if (ch < 32 || ch > 126) continue; auto &g = f.g[ch - 32]; for (int j = 0; j < g.h; j++) { int py = y + g.y + j; if (py < clip.y || py >= clip.y + clip.h) continue; for (int i = 0; i < g.w; i++) { int xx = x + g.x + i; if (xx < clip.x || xx >= clip.x + clip.w) continue; int v = px4(f, g, i, j); if (v) blend(xx, py, k, (v * a * 9) >> 7); } } x += g.adv; } return x;
  }
  // The same font drawn k times as large, smoothed. For the clock on the home screen.
  static int widthBig(const Font &f, const char *s, float k) { return int(width(f, s) * k); }
  void textBig(int x, int y, const char *s, const Font &f, float k, Color c) {
    uint16_t col = c565(c);
    float left = x;
    for (; *s; s++) {
      unsigned ch = (unsigned char)*s;
      if (ch < 32 || ch > 126) {
        continue;
      }
      auto &g = f.g[ch - 32];
      auto at = [&](int i, int j) { return i < 0 || j < 0 || i >= g.w || j >= g.h ? 0 : px4(f, g, i, j); };
      int w = int((g.w + 1) * k), h = int((g.h + 1) * k), x0 = int(left + g.x * k), y0 = int(y + g.y * k);
      for (int j = -1; j < h; j++) {
        for (int i = -1; i < w; i++) {
          int px = x0 + i, py = y0 + j;
          if (!clip.has(px, py)) {
            continue;
          }
          float u = (i + .5f) / k - .5f, v = (j + .5f) / k - .5f;
          int a = floorf(u), b = floorf(v);
          float fu = u - a, fv = v - b;
          float m = (at(a, b) * (1 - fu) + at(a + 1, b) * fu) * (1 - fv) + (at(a, b + 1) * (1 - fu) + at(a + 1, b + 1) * fu) * fv;
          blend(px, py, col, int(m * 32 / 15));
        }
      }
      left += g.adv * k;
    }
  }
  int textFit(int x, int y, int maxW, const char *s, const Font &f, Color c) { char b[128]; snprintf_(b, s); if (width(f, b) > maxW) { int n = strlen(b); while (n > 1) { b[n - 1] = 0; n--; char t[132]; memcpy(t, b, n); memcpy(t + n, "...", 4); if (width(f, t) <= maxW) { memcpy(b, t, n + 4); break; } } } return text(x, y, b, f, c); }
  void textC(int cx, int y, const char *s, const Font &f, Color c) { text(cx - width(f, s) / 2, y, s, f, c); }
  void textOutline(int x, int y, const char *s, const Font &f, Color c, Color halo) { for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) if (dx || dy) text(x + dx, y + dy, s, f, halo, 22); text(x, y, s, f, c); }
  void textRot(float cx, float cy, float ang, const char *s, const Font &f, Color c, Color halo) {     // centred, radians
    int w = width(f, s) + 4, h = f.line + 4; if (w > 400) return; mask_.assign(size_t(w) * h, 0); int x = 2; for (const char *p = s; *p; p++) { unsigned ch = (unsigned char)*p; if (ch < 32 || ch > 126) continue; auto &g = f.g[ch - 32]; for (int j = 0; j < g.h; j++) for (int i = 0; i < g.w; i++) { int X = x + g.x + i, Y = 2 + g.y + j; if (X >= 0 && X < w && Y >= 0 && Y < h) mask_[Y * w + X] = std::max<uint8_t>(mask_[Y * w + X], px4(f, g, i, j) * 17); } x += g.adv; }
    float cs = cosf(ang), sn = sinf(ang), ex = (fabsf(cs) * w + fabsf(sn) * h) / 2 + 2, ey = (fabsf(sn) * w + fabsf(cs) * h) / 2 + 2; auto smp = [&](float u, float v) -> float { int i = floorf(u), j = floorf(v); if (i < 0 || j < 0 || i + 1 >= w || j + 1 >= h) return 0; float fu = u - i, fv = v - j; const uint8_t *m = &mask_[j * w + i]; return (m[0] * (1 - fu) + m[1] * fu) * (1 - fv) + (m[w] * (1 - fu) + m[w + 1] * fu) * fv; };
    uint16_t kc = c565(c), kh = c565(halo); for (int pass = 0; pass < 2; pass++) for (int j = std::max<int>(clip.y, cy - ey); j < std::min<int>(clip.y + clip.h, cy + ey); j++) for (int i = std::max<int>(clip.x, cx - ex); i < std::min<int>(clip.x + clip.w, cx + ex); i++) { float dx = i + .5f - cx, dy = j + .5f - cy, u = dx * cs + dy * sn + w / 2.f - .5f, v = -dx * sn + dy * cs + h / 2.f - .5f; float m; if (pass) m = smp(u, v); else m = std::max(std::max(smp(u - 1.2f, v), smp(u + 1.2f, v)), std::max(smp(u, v - 1.2f), smp(u, v + 1.2f))); if (m > 8) blend(i, j, pass ? kc : kh, int(m * (pass ? 32 : 28) / 255)); }
  }
 private:
  static void snprintf_(char *b, const char *s) { size_t n = strlen(s); if (n > 127) n = 127; memcpy(b, s, n); b[n] = 0; }
  static int px4(const Font &f, const Font::G &g, int i, int j) { uint32_t o = g.off + j * ((g.w + 1) / 2) + i / 2; return i & 1 ? f.bits[o] & 15 : f.bits[o] >> 4; }
  std::vector<float> cov_; std::vector<int> frost_; std::vector<uint8_t> mask_;
};
}  // namespace nomad
