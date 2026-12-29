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

    // Sharing: everything stops with one button, and a group is private and exact.
    mesh.nodes.push_back({});
    mesh.nodes.back().num = 0x77;
    mesh.nodes.back().key = std::string(32, 'k');
    a.friends.start(0x77, FOR_EVER);
    a.tak.me.share = true;
    auto shown = [&] {
      int n = 0;
      for (int c = 0; c < 8; c++) {
        n += a.radio->channelRole(c) != ROLE_OFF && a.radio->precision(c);
      }
      return n;
    };
    const int before = shown();
    a.radio->power(false, a.ms);
    a.st.radioOk = false;
    a.screen = App::S_SHARE;
    a.stopSharing();
    ok(before == 2 && shown() == 2 && a.screen == App::S_SHARE && p.toastText().find("Turn on the mesh radio") == 0, "with the radio off it says that the channels are left");
    a.st.radioOk = true;
    a.radio->power(true, a.ms);
    p.readOut(22);
    a.makeGroup();
    const int group = a.friendsGroup();
    ok(group > 0 && a.radio->precision(group) == 32 && a.radio->value(SLOT_CHANNEL + group, CH_FIELDS[CH_KEY]).s.size() == 32 && a.radio->channelRole(group) == ROLE_SECONDARY, "a Friends group: a random key of 256 bits, and the exact position");
    a.radio->power(false, a.ms);
    a.radio->power(true, a.ms);
    p.readOut(22);
    a.friends.start(0x77, FOR_EVER);
    a.tak.me.share = true;
    a.stopSharing();
    ok(!shown() && !a.friends.sharing() && !a.tak.me.share && a.screen == App::S_SAVE, "stop sharing with everyone: friends, channels and ATAK");

    // Random taps, drags and typing, while the radio goes off, comes back and reads out again.
    int seen[64] = {}, kinds = 0;
    for (int i = 0; i < 60000; i++) {
      int what = rnd() % 100;
      a.ms += rnd() % 400;
      if (a.lock.locked && rnd() % 100 == 0) {           // somebody who knows it
        a.lock.save = {};
        a.lock.locked = false;
      }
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
    ok(kinds >= 27, "random taps reached nearly every screen without a crash");
  };
  p.run();
  printf("      %d pages checked\n", pages);
  ok(small == 0, "everything that can be tapped is at least 48 pixels");
  return bad != 0;
}
