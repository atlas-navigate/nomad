// The passcode: nothing gets past the lock screen, tries are counted across restarts, and the passcode itself is never kept.
#include <openssl/evp.h>
#include <cstdio>
#include <random>
#include "../firmware/core/app.h"
#include "check.h"
bool nomad::gunzip(const uint8_t *, size_t, std::vector<uint8_t> &, size_t) { return false; }
using namespace nomad;

static LockSave disk;                                   // what NOMAD kept
static int saves = 0;
static bool full = false;
static std::mt19937 rnd(5);
static void wire(Lock &l) {
  l.rnd = [] { return uint32_t(rnd()); };
  l.hash = [](const std::string &c, const uint8_t *salt, uint8_t *out) { PKCS5_PBKDF2_HMAC(c.data(), int(c.size()), salt, 16, 10000, EVP_sha256(), 32, out); };
  l.onSave = [&l] {
    saves++;
    if (!full) {
      disk = l.save;
    }
    return !full;
  };
}

int main() {
  // ---- the passcode itself
  Lock l;
  wire(l);
  ok(l.open("", 0), "without a passcode nothing is asked");
  ok(Lock::weak("123") && Lock::weak("1111") && Lock::weak("1234") && Lock::weak("87654321") && !Lock::weak("2580") && !Lock::weak("90210345"), "short and obvious ones are refused");
  l.set("2580");
  const LockSave first = disk;
  l.set("2580");
  ok(memcmp(first.salt, disk.salt, 16) && memcmp(first.hash, disk.hash, 32), "the same passcode is never kept the same way twice");
  const std::string raw((const char *)&disk, sizeof disk);
  ok(raw.find("2580") == std::string::npos && raw.find(std::string("\x02\x05\x08\x00", 4)) == std::string::npos, "the passcode is not in what is kept");
  uint32_t ms = 1000;
  l.locked = true;
  ok(!l.open("2581", ms) && !l.open("", ms) && !l.open("25800", ms) && !l.open("258", ms) && l.locked && l.wait(ms) == 0 && l.left() == 1, "four wrong ones");
  ok(l.open("2580", ms) && !l.locked && l.left() == 5, "the right one opens it, and the count starts again");
  l.locked = true;
  for (int i = 0; i < 5; i++) {
    l.open("9999", ms);
  }
  ok(l.wait(ms) == 30 && !l.open("2580", ms + 29000) && l.locked, "after five wrong ones even the right one waits 30 seconds");
  ok(l.open("2580", ms + 30001), "and then opens it");
  l.locked = true;
  int waits[10], n = 0;
  for (int i = 0; i < 12; i++) {
    l.open("9999", ms);
    if (l.wait(ms)) {
      waits[n++] = l.wait(ms);
      ms += l.wait(ms) * 1000 + 1;
      l.wait(ms);
    }
  }
  ok(n == 8 && waits[0] == 30 && waits[1] == 60 && waits[2] == 300 && waits[3] == 900 && waits[7] == 900, "the waits grow: 30 seconds, 1, 5 and 15 minutes");
  Lock again;
  wire(again);
  again.load(disk);
  ok(again.locked && again.wait(0) == 900 && !again.open("2580", 899000) && again.open("2580", 900001), "switching off and on begins the wait again");

  // The battery is pulled in the middle of a check: the try counts.
  Lock pulled;
  wire(pulled);
  auto slow = pulled.hash;
  pulled.load(disk);
  LockSave during;
  pulled.hash = [&](const std::string &c, const uint8_t *s, uint8_t *o) {
    during = disk;
    slow(c, s, o);
  };
  pulled.open("4711", 0);
  ok(during.wrong == 1, "a try is counted before it is checked");
  full = true;
  Lock broken;
  wire(broken);
  ok(!broken.set("2580") && !broken.save.on, "when it can't be saved, there is no passcode");
  broken.load(disk);
  ok(broken.open("2580", 0), "and a full memory doesn't keep the owner out");
  full = false;

  // ---- the whole NOMAD behind the lock screen
  static uint16_t px[480 * 800], px2[480 * 800];
  Gfx g{px, 480, 800}, g2{px2, 480, 800};
  Router r;
  TileMap m;
  auto fill = [&](App &a, MeshClient &mesh, int which, std::string *sent) {
    mesh.write = [sent](const uint8_t *d, size_t k) { sent->append((const char *)d, k); };
    mesh.rnd = [] { return 7u; };
    mesh.me = 1;
    mesh.synced = true;
    a.now = 1797900000;
    a.ms = 500000;
    a.st.radioOk = true;
    MeshNode x;
    x.num = 2;
    x.longName = which ? "Alice" : "Somebody with a long name";
    x.hasPos = true;
    x.lat = 38.9 + which;
    x.lon = -77;
    mesh.nodes.push_back(x);
    MeshMsg in;
    in.from = 2;
    in.to = 1;
    in.text = which ? "Meet me at the bridge" : "No";
    in.unread = true;
    mesh.msgs.push_back(in);
    wire(a.lock);
    a.lock.load(disk);
    a.toast(which ? "Alice shares their location" : "Saved");
  };
  l.set("2580");
  std::string sentA, sentB;
  MeshClient ma, mb;
  App a(r, m, ma), b(r, m, mb);
  fill(a, ma, 0, &sentA);
  fill(b, mb, 1, &sentB);
  int differ = 0, screens = 0;
  for (int s = App::MAP; s <= App::CONFIRM; s++, screens++) {
    if (s == App::S_SECTION) {
      continue;                                         // needs the radio's settings
    }
    b.screen = App::Screen(s);
    b.draft = "half a message";
    a.draw(g);
    b.draw(g2);
    differ += memcmp(px, px2, sizeof px) != 0;
  }
  ok(screens > 35 && !differ, "whatever is open, written or announced: the lock screen looks the same");

  int resets = 0, slips = 0;
  b.onReset = [&] { resets++; };
  b.screen = App::CHAT;
  b.chatWith = 2;
  const View was = b.view;
  for (int i = 0; i < 30000; i++) {
    b.ms += rnd() % 300;
    if (i % 3 == 0) {
      b.draw(g2);
    }
    const int x = rnd() % 480, y = rnd() % 700;           // everything but "Forgot the passcode?"
    switch (rnd() % 8) {
      case 0: b.drag(int(rnd() % 400) - 200, int(rnd() % 400) - 200); break;
      case 1: b.longPress(x, y); break;
      case 2: b.pinch(1); break;
      case 3: b.action(); break;
      case 4: slips += b.finger(x, y, rnd() % 2); break;
      case 5: b.tick(); break;
      default: b.tap(x, y);
    }
    slips += !b.lock.locked || b.screen != App::CHAT || b.draft != "half a message" || b.view.lat != was.lat || b.view.zoom != was.zoom;
  }
  ok(!slips && !resets && sentB.empty() && mb.msgs.size() == 1 && mb.msgs[0].unread, "30,000 touches, drags, button presses and page touches change nothing behind it");

  // Typing it
  auto key = [&](App &p, char c) {                      // 1 2 3 / 4 5 6 / 7 8 9 / back 0 OK
    const int i = c == '0' ? 10 : c == 'k' ? 11 : c == '<' ? 9 : c - '1';
    p.tap(100 + i % 3 * 140, 338 + i / 3 * 94);
    p.draw(g);
  };
  b.ms += 1000000;
  b.draw(g);
  for (char c : std::string("<<<<<<<<2570<<80k")) {
    key(b, c);
  }
  ok(!b.lock.locked && b.screen == App::CHAT && b.draft == "half a message", "the right passcode opens it where it was");
  // A touch that was meant for the page before
  b.screen = App::HOME;
  b.draw(g);
  b.lockNow();
  b.tap(90, 520);
  ok(b.screen == App::HOME && b.lock.locked, "a touch right after locking reaches nothing");
  b.lock.open("2580", b.ms);

  // When it locks
  auto dark = [&](int minutes, int seconds) {
    b.lock.setAfter(minutes);
    b.lit = false;
    for (int i = 0; i < seconds * 10; i++) {
      b.ms += 100;
      b.tick();
    }
    b.lit = true;
    b.tick();
    const bool was = b.lock.locked;
    b.lock.open("2580", b.ms);
    return was;
  };
  ok(dark(0, 1) && !dark(1, 58) && dark(1, 62) && !dark(5, 290) && dark(5, 302) && !dark(15, 890) && dark(15, 902), "at once, or after 1, 5 or 15 minutes in the dark");
  b.ms += 10000000;
  b.tick();
  ok(!b.lock.locked, "never while the screen is on");

  // Forgotten
  b.lockNow();
  b.draw(g);
  b.tap(240, 736);
  b.draw(g);
  b.tap(240, 505);
  b.draw(g);
  b.tap(240, 505);                                      // twice at the same place
  b.draw(g);
  ok(!resets && b.lock.locked, "two quick touches erase nothing");
  b.tap(240, 736);
  b.draw(g);
  b.tap(240, 505);
  b.draw(g);
  b.tap(240, 665);
  ok(resets == 1, "forgotten: said twice, NOMAD is erased");
  return bad != 0;
}
