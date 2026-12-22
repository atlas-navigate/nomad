// ChaCha20-Poly1305 against RFC 8439 section 2.8.2, and against OpenSSL both ways on random messages.
#include <openssl/evp.h>
#include <cstdio>
#include <random>
#include "../firmware/core/chachapoly.h"
using namespace nomad;
static std::string hex(const char *h) { std::string o; for (; *h && h[1]; h += 2) { unsigned v; sscanf(h, "%2x", &v); o += char(v); } return o; }
static bool ossl(const std::string &k, const std::string &n, const std::string &a, const std::string &in, std::string &out, bool enc) {
  EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new(); int l, ok; auto u = [](const std::string &s) { return (const unsigned char *)s.data(); }; EVP_CipherInit_ex(c, EVP_chacha20_poly1305(), nullptr, u(k), u(n), enc); EVP_CipherUpdate(c, nullptr, &l, u(a), a.size()); size_t m = enc ? in.size() : in.size() - 16; out.assign(m + 16, 0); EVP_CipherUpdate(c, (unsigned char *)&out[0], &l, u(in), m); if (!enc) EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_AEAD_SET_TAG, 16, (void *)(in.data() + m)); unsigned char t[16]; ok = EVP_CipherFinal_ex(c, t, &l); if (enc) EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_AEAD_GET_TAG, 16, &out[m]); else out.resize(m); EVP_CIPHER_CTX_free(c); return ok > 0;
}
int main() {
  std::string k = hex("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f"), n = hex("070000004041424344454647"), a = hex("50515253c0c1c2c3c4c5c6c7"), m = "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.", o, b; int bad = 0;
  chachapoly(k, n, a, m, o, true); bool r = o.substr(m.size()) == hex("1ae10b594f09e26a7e902ecbd0600691") && o.substr(0, 16) == hex("d31a8d34648e60db7b86afbc53ef7ec2"); printf("%s  RFC 8439 vector\n", r ? "ok  " : "FAIL"); bad += !r;
  std::mt19937 g(5); auto rnd = [&](size_t c) { std::string s(c, 0); for (auto &x : s) x = char(g()); return s; }; int good = 0, forged = 0; const int T = 20000; for (int i = 0; i < T; i++) { std::string K = rnd(32), N = rnd(12), A = rnd(g() % 40), M = rnd(g() % 300), x, y, z; chachapoly(K, N, A, M, x, true); ossl(K, N, A, M, y, true); bool ok = x == y && chachapoly(K, N, A, y, z, false) && z == M; good += ok; y[g() % y.size()] ^= 1 << (g() % 8); forged += chachapoly(K, N, A, y, z, false); }
  printf("%s  %d of %d random messages match OpenSSL; %d altered messages accepted\n", good == T && !forged ? "ok  " : "FAIL", good, T, forged); bad += good != T || forged; return bad;
}
