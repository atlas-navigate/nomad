// Every settings page: big enough to touch, and nothing breaks under thousands of random taps. No map card is in.
#include <cstdio>
#include <random>
#include "sim_pages.h"
#include "check.h"
namespace nomad {
bool gunzip(const uint8_t *, size_t, std::vector<uint8_t> &, size_t) { return false; }
}
using namespace nomad;

int main(int argc, char **argv) {
  static uint16_t px[480 * 800];
  Gfx g{px, 480, 800};
  Router r;
  TileMap m;
  MeshClient mesh;
  std::mt19937 rnd(argc > 1 ? atoi(argv[1]) : 1);
  std::string sent;
  mesh.write = [&](const uint8_t *d, size_t n) { sent.assign((const char *)d, n); };
  mesh.rnd = [&] { return uint32_t(rnd()); };
  mesh.me = 0x11223344;
  App a(r, m, mesh);
  a.now = 1797900000;
  a.ms = 5000;
  a.st.radioOk = true;

  int pages = 0, small = 0;
  Pages p{a, nullptr, g};
  p.shot = [&](const char *name) {
    a.draw(g);
    pages++;
    std::string s = p.tooSmall();
    if (!s.empty()) {
      small++;
      printf("      %s: %s\n", name, s.c_str());
    }
  };
  p.atEnd = [&] {
    // Each channel is its own conversation, and an answer goes to the channel that is open.
    p.readOut(22);
    MeshMsg in;
    in.from = 0x55;
    in.to = BROADCAST;
    in.channel = 1;
    in.text = "On the second channel";
    in.unread = true;
    mesh.msgs.push_back(in);
    a.screen = App::CHAT;
    a.chatWith = BROADCAST;
    a.chatChannel = 0;
    a.draw(g);
    ok(mesh.msgs.back().unread, "a message on channel 2 is not shown, or marked read, in channel 1");
    a.chatChannel = 1;
    a.draw(g);
    ok(!mesh.msgs.back().unread, "it is read once channel 2 is open");
    a.draft = "Answer";
    a.draw(g);
    a.tap(430, 800 - 30);
    ok(mesh.msgs.back().text == "Answer" && mesh.msgs.back().channel == 1 && mesh.msgs.back().to == BROADCAST, "the answer goes to channel 2");

    // Random taps, drags and typing, while the radio goes off, comes back and reads out again.
    int seen[64] = {}, kinds = 0;
    for (int i = 0; i < 60000; i++) {
      int what = rnd() % 100;
      a.ms += rnd() % 400;
      if (what < 80) {
        a.tap(rnd() % 480, 40 + rnd() % 760);
      } else if (what < 95) {
        a.drag(0, int(rnd() % 900) - 450);
      } else if (what == 95) {
        a.radio->power(false, a.ms);
        a.st.radioOk = false;
      } else if (what == 96) {
        a.st.radioOk = true;
        a.radio->power(true, a.ms);
        p.readOut(rnd() % 2 ? 22 : 27);
      } else if (what == 97) {
        a.go({38900000, -77030000}, "Somewhere");
      } else if (what == 98) {
        a.action();
      }
      a.wifi->poll(a.ms);
      a.tick();
      if (i % 3 == 0 || a.dirty) {
        a.draw(g);
      }
      seen[a.screen]++;
      if (i % 500 == 0) {
        a.screen = App::HOME;
      }
    }
    for (int s : seen) {
      kinds += s > 0;
    }
    printf("      %d different screens reached\n", kinds);
    ok(kinds >= 22, "random taps reached nearly every screen without a crash");
  };
  p.run();
  printf("      %d pages checked\n", pages);
  ok(small == 0, "everything that can be tapped is at least 48 pixels");
  return bad != 0;
}
