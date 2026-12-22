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
  std::vector<float> cov_; std::vector<uint8_t> mask_;
};
}  // namespace nomad
