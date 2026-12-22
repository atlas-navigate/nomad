// ChaCha20-Poly1305 (RFC 8439). Espressif's ready-made ESP32-P4 library is built without it. Checked against the RFC's vectors and OpenSSL in sim/test_seal.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
namespace nomad {
namespace seal {
inline uint32_t rd(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }
inline void wr(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
inline void block(const uint8_t *key, uint32_t ctr, const uint8_t *nonce, uint8_t out[64]) {
  uint32_t s[16] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574}, x[16]; for (int i = 0; i < 8; i++) s[4 + i] = rd(key + 4 * i); s[12] = ctr; for (int i = 0; i < 3; i++) s[13 + i] = rd(nonce + 4 * i); memcpy(x, s, 64);
  auto rot = [](uint32_t v, int n) { return v << n | v >> (32 - n); }; auto q = [&](int a, int b, int c, int d) { x[a] += x[b]; x[d] = rot(x[d] ^ x[a], 16); x[c] += x[d]; x[b] = rot(x[b] ^ x[c], 12); x[a] += x[b]; x[d] = rot(x[d] ^ x[a], 8); x[c] += x[d]; x[b] = rot(x[b] ^ x[c], 7); };
  for (int i = 0; i < 10; i++) { q(0, 4, 8, 12); q(1, 5, 9, 13); q(2, 6, 10, 14); q(3, 7, 11, 15); q(0, 5, 10, 15); q(1, 6, 11, 12); q(2, 7, 8, 13); q(3, 4, 9, 14); } for (int i = 0; i < 16; i++) wr(out + 4 * i, x[i] + s[i]);
}
inline void stream(const uint8_t *key, const uint8_t *nonce, const uint8_t *in, uint8_t *out, size_t n) { uint8_t b[64]; for (size_t i = 0, c = 1; i < n; i += 64, c++) { block(key, uint32_t(c), nonce, b); for (size_t j = i; j < n && j < i + 64; j++) out[j] = in[j] ^ b[j - i]; } }
inline void poly(const uint8_t key[32], const std::string &m, uint8_t tag[16]) {                                          // five 26-bit limbs
  const uint32_t M = 0x3ffffff; uint32_t r0 = rd(key) & 0x3ffffff, r1 = rd(key + 3) >> 2 & 0x3ffff03, r2 = rd(key + 6) >> 4 & 0x3ffc0ff, r3 = rd(key + 9) >> 6 & 0x3f03fff, r4 = rd(key + 12) >> 8 & 0x00fffff, s1 = r1 * 5, s2 = r2 * 5, s3 = r3 * 5, s4 = r4 * 5, h0 = 0, h1 = 0, h2 = 0, h3 = 0, h4 = 0;
  for (size_t i = 0; i < m.size(); i += 16) {
    uint8_t b[17] = {0}; size_t n = std::min<size_t>(16, m.size() - i); memcpy(b, m.data() + i, n); b[n] = 1; h0 += rd(b) & M; h1 += rd(b + 3) >> 2 & M; h2 += rd(b + 6) >> 4 & M; h3 += rd(b + 9) >> 6; h4 += rd(b + 12) >> 8 | uint32_t(b[16]) << 24;
    typedef uint64_t U; U d0 = U(h0) * r0 + U(h1) * s4 + U(h2) * s3 + U(h3) * s2 + U(h4) * s1, d1 = U(h0) * r1 + U(h1) * r0 + U(h2) * s4 + U(h3) * s3 + U(h4) * s2, d2 = U(h0) * r2 + U(h1) * r1 + U(h2) * r0 + U(h3) * s4 + U(h4) * s3, d3 = U(h0) * r3 + U(h1) * r2 + U(h2) * r1 + U(h3) * r0 + U(h4) * s4, d4 = U(h0) * r4 + U(h1) * r3 + U(h2) * r2 + U(h3) * r1 + U(h4) * r0;
    d1 += d0 >> 26; h0 = d0 & M; d2 += d1 >> 26; h1 = d1 & M; d3 += d2 >> 26; h2 = d2 & M; d4 += d3 >> 26; h3 = d3 & M; h0 += uint32_t(d4 >> 26) * 5; h4 = d4 & M; h1 += h0 >> 26; h0 &= M;
  }
  uint32_t c = h1 >> 26; h1 &= M; h2 += c; c = h2 >> 26; h2 &= M; h3 += c; c = h3 >> 26; h3 &= M; h4 += c; c = h4 >> 26; h4 &= M; h0 += c * 5; c = h0 >> 26; h0 &= M; h1 += c;
  uint32_t g0 = h0 + 5, g1, g2, g3, g4; c = g0 >> 26; g0 &= M; g1 = h1 + c; c = g1 >> 26; g1 &= M; g2 = h2 + c; c = g2 >> 26; g2 &= M; g3 = h3 + c; c = g3 >> 26; g3 &= M; g4 = h4 + c - (1u << 26); uint32_t k = (g4 >> 31) - 1; h0 = (h0 & ~k) | (g0 & k); h1 = (h1 & ~k) | (g1 & k); h2 = (h2 & ~k) | (g2 & k); h3 = (h3 & ~k) | (g3 & k); h4 = (h4 & ~k) | (g4 & k);
  uint32_t w[4] = {h0 | h1 << 26, h1 >> 6 | h2 << 20, h2 >> 12 | h3 << 14, h3 >> 18 | h4 << 8}; uint64_t f = 0; for (int i = 0; i < 4; i++) { f += uint64_t(w[i]) + rd(key + 16 + 4 * i); wr(tag + 4 * i, uint32_t(f)); f >>= 32; }
}
inline void tagOf(const uint8_t *key, const uint8_t *nonce, const std::string &aad, const uint8_t *ct, size_t n, uint8_t tag[16]) { uint8_t b[64]; block(key, 0, nonce, b); std::string m = aad; m.resize((m.size() + 15) / 16 * 16); m.append((const char *)ct, n); m.resize((m.size() + 15) / 16 * 16); uint64_t L[2] = {aad.size(), n}; for (uint64_t v : L) for (int i = 0; i < 8; i++) m += char(v >> 8 * i); poly(b, m, tag); }
}  // namespace seal
// key 32 bytes, nonce 12 bytes; a sealed message is the text followed by its 16-byte tag
inline bool chachapoly(const std::string &key, const std::string &nonce, const std::string &aad, const std::string &in, std::string &out, bool sealing) {
  if (key.size() != 32 || nonce.size() != 12 || (!sealing && in.size() < 16)) return false; auto K = (const uint8_t *)key.data(), N = (const uint8_t *)nonce.data(), I = (const uint8_t *)in.data(); uint8_t t[16];
  if (sealing) { std::string o(in.size() + 16, 0); seal::stream(K, N, I, (uint8_t *)&o[0], in.size()); seal::tagOf(K, N, aad, (const uint8_t *)o.data(), in.size(), t); memcpy(&o[in.size()], t, 16); out = std::move(o); return true; }
  size_t n = in.size() - 16; seal::tagOf(K, N, aad, I, n, t); uint8_t bad = 0; for (int i = 0; i < 16; i++) bad |= t[i] ^ I[n + i]; if (bad) return false; std::string o(n, 0); seal::stream(K, N, I, (uint8_t *)&o[0], n); out = std::move(o); return true;
}
}  // namespace nomad
