// NOMAD's real app and its real ATLAS connection on a PC, over real TLS. test_view.py gives commands on standard input, one a line.
//   view_host <ip> <port> <pin> <token>
#include <arpa/inet.h>
#include <csignal>
#include <cstdio>
#include <jpeglib.h>
#include <netinet/tcp.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>
#include "../firmware/core/app.h"
bool nomad::gunzip(const uint8_t *, size_t, std::vector<uint8_t> &, size_t) { return false; }
using namespace nomad;
static uint32_t now() { return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
static int port;
static SSL_CTX *ctx;
static SSL *ssl;
static int sock = -1;
static std::string b64url(const uint8_t *d, int n) {
  char o[64];
  int l = EVP_EncodeBlock(reinterpret_cast<uint8_t *>(o), d, n);
  std::string s(o, l);
  for (auto &c : s) {
    c = c == '+' ? '-' : c == '/' ? '_' : c;
  }
  while (!s.empty() && s.back() == '=') {
    s.pop_back();
  }
  return s;
}
static void hangUp() {
  if (ssl) {
    SSL_free(ssl);
  }
  if (sock >= 0) {
    ::close(sock);
  }
  ssl = nullptr;
  sock = -1;
}
static bool dial(const std::string &ip, const std::string &pin) {
  hangUp();
  sock = socket(AF_INET, SOCK_STREAM, 0);
  int one = 1;
  setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  inet_pton(AF_INET, ip.c_str(), &a.sin_addr);
  if (connect(sock, reinterpret_cast<sockaddr *>(&a), sizeof a)) {
    return false;
  }
  ssl = SSL_new(ctx);
  SSL_set_fd(ssl, sock);
  if (SSL_connect(ssl) != 1) {
    return false;
  }
  X509 *c = SSL_get1_peer_certificate(ssl);
  uint8_t *der = nullptr, sum[32];
  int n = i2d_X509_PUBKEY(X509_get_X509_PUBKEY(c), &der);
  EVP_Digest(der, n, sum, nullptr, EVP_sha256(), nullptr);
  OPENSSL_free(der);
  X509_free(c);
  return b64url(sum, 32) == pin;
}
static int unpack(const std::string &j, uint16_t *out, int most) {                      // returns the rows, 0 when it is broken
  jpeg_decompress_struct d;
  jpeg_error_mgr e;
  d.err = jpeg_std_error(&e);
  jpeg_create_decompress(&d);
  jpeg_mem_src(&d, reinterpret_cast<const uint8_t *>(j.data()), j.size());
  jpeg_read_header(&d, TRUE);
  if (d.image_width != 480 || int(d.image_height) > most || d.image_height % 16 || d.progressive_mode) {
    jpeg_destroy_decompress(&d);
    return 0;
  }
  jpeg_start_decompress(&d);
  uint8_t row[480 * 3], *p = row;
  while (d.output_scanline < d.output_height) {
    uint16_t *o = out + d.output_scanline * 480;
    jpeg_read_scanlines(&d, &p, 1);
    for (int x = 0; x < 480; x++) {
      o[x] = (row[x * 3] & 0xF8) << 8 | (row[x * 3 + 1] & 0xFC) << 3 | row[x * 3 + 2] >> 3;
    }
  }
  int h = d.output_height;
  jpeg_finish_decompress(&d);
  jpeg_destroy_decompress(&d);
  return h;
}
int main(int, char **v) {
  port = atoi(v[2]);
  signal(SIGPIPE, SIG_IGN);
  ctx = SSL_CTX_new(TLS_client_method());
  ViewHal h;
  h.open = dial;
  h.close = hangUp;
  h.ms = now;
  h.random = [](uint8_t *p, size_t n) { RAND_bytes(p, n); };
  h.send = [](const std::string &s) { return SSL_write(ssl, s.data(), s.size()) == int(s.size()); };
  h.receive = [](uint8_t *b, size_t n, uint32_t ms) {
    if (!SSL_pending(ssl)) {
      pollfd p{sock, POLLIN, 0};
      if (poll(&p, 1, ms) <= 0) {
        return 0;
      }
    }
    int k = SSL_read(ssl, b, n);
    return k > 0 ? k : SSL_get_error(ssl, k) == SSL_ERROR_WANT_READ ? 0 : -1;
  };
  static AtlasView view(h);
  static std::atomic<bool> quit{false};
  std::thread task([] {
    while (!quit) {
      if (uint32_t w = view.step()) {
        usleep(w * 1000);
      }
    }
    hangUp();
  });
  Router router;
  TileMap map;
  MeshClient mesh;
  App app(router, map, mesh);
  app.view_ = &view;
  app.screen = App::HOME;
  std::vector<uint16_t> fb(480 * 800);
  int pictures = 0, x = 0, y = 0;
  uint32_t lastPicture = 0, touchAt = 0, lag = 0, drawn = 0;
  std::string line, in;
  while (!quit) {
    pollfd p{0, POLLIN, 0};
    if (poll(&p, 1, 2) > 0) {
      char b[1024];
      ssize_t n = read(0, b, sizeof b);
      if (n <= 0) {
        break;
      }
      in.append(b, n);
    }
    app.ms = now();
    for (size_t e; (e = in.find('\n')) != std::string::npos;) {
      line = in.substr(0, e);
      in.erase(0, e + 1);
      std::string a = line.substr(0, line.find(' ')), r = line.size() > a.size() ? line.substr(a.size() + 1) : "";
      if (a == "down" || a == "move") {
        sscanf(r.c_str(), "%d %d", &x, &y);
        if (a == "down") {
          touchAt = now();
          lag = 0;
        }
        app.finger(x, y, true);
      } else if (a == "up") {
        if (!app.finger(0, 0, false)) {
          app.tap(x, y);
        }
      } else if (a == "online") {
        app.st.atlas = r == "1" ? AtlasLink::ONLINE : AtlasLink::SEARCHING;
      } else if (a == "target") {
        view.target(r == "1" ? v[1] : "", v[4], v[3]);
      } else if (a == "screen") {
        app.screen = App::Screen(atoi(r.c_str()));
        app.dirty = true;
      } else if (a == "action") {
        app.action();
      } else if (a == "told") {
        app.set.atlasTold = r == "1";
      } else if (a == "lit") {
        app.lit = r == "1";
      } else if (a == "shot") {
        FILE *f = fopen(r.c_str(), "wb");
        fprintf(f, "P6 480 800 255\n");
        for (uint16_t c : fb) {
          uint8_t q[3] = {uint8_t((c >> 11) * 255 / 31), uint8_t((c >> 5 & 63) * 255 / 63), uint8_t((c & 31) * 255 / 31)};
          fwrite(q, 3, 1, f);
        }
        fclose(f);
      } else if (a == "quit") {
        quit = true;
      }
      auto pic = view.picture();
      std::cout << "{\"screen\":" << int(app.screen) << ",\"pictures\":" << pictures << ",\"last\":" << (lastPicture ? int(now() - lastPicture) : -1) << ",\"lag\":" << lag << ",\"rows\":" << app.viewPainted << ",\"home\":" << int(App::HOME) << ",\"view\":" << int(App::VIEW) << ",\"calc\":" << int(App::CALC) << ",\"map\":" << int(App::MAP) << "}" << std::endl;
    }
    app.tick();
    if (app.dirty && now() - drawn > (app.screen == App::VIEW ? 30 : 60)) {             // as in main.cpp
      drawn = now();
      bool fresh = false;
      app.viewPainted = 0;
      if (app.screen == App::VIEW) {
        if (auto pic = view.picture(&fresh)) {
          app.viewPainted = unpack(*pic, fb.data() + 480 * VIEW_TOP, AtlasView::H);
        }
      }
      Gfx g(fb.data(), 480, 800);
      app.draw(g);
      if (fresh) {
        view.say("a");
        pictures++;
        lastPicture = now();
        if (touchAt && !lag) {
          lag = now() - touchAt;
        }
      }
    }
  }
  quit = true;
  task.join();
}
