// Updates from GitHub against a pretend GitHub: what may be installed, and that nothing is written otherwise.
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <map>
#include <random>
#include "../firmware/core/update.h"
#include "check.h"
#include "openssl_update.h"
using namespace nomad;

struct Page {
  int status = 200;
  std::string body, next;
  size_t cut = SIZE_MAX;                                // the connection breaks after this many bytes
  bool saysSize = true;
};
struct Hub {
  std::map<std::string, Page> web;
  EVP_PKEY *key = makeKey();
  std::string flash;                                    // the spare program slot
  std::vector<std::string> done;                        // what happened, in order
  bool allowed = true, writes = true;
  int held = 0, blocks = 0, percent = 0, gets = 0;

  UpdateHal hal(const std::string &trusted) {
    UpdateHal h;
    h.get = [this](const std::string &url, std::string &next, const WebTake &take) {
      gets++;
      auto p = web.find(url);
      if (p == web.end()) {
        return 404;
      }
      Page &w = p->second;
      next = w.next;
      if (w.status != 200) {
        return w.status;
      }
      size_t end = std::min(w.cut, w.body.size());
      for (size_t at = 0; at < end; at += 4000) {
        if (!take((const uint8_t *)w.body.data() + at, std::min<size_t>(4000, end - at), w.saysSize ? w.body.size() : 0)) {
          return 0;
        }
      }
      return end < w.body.size() ? 0 : 200;
    };
    h.genuine = [trusted](const std::string &t, const std::string &s) { return isGenuine(trusted, t, s); };
    h.sha256 = sumOf;
    h.alloc = [this](size_t n) {
      blocks++;
      return malloc(n);
    };
    h.free = [this](void *p) {
      blocks -= p != nullptr;
      free(p);
    };
    h.allowed = [this] { return allowed; };
    h.writing = [this](bool on) {
      held += on ? 1 : -1;
      done.push_back(on ? "let go" : "take back");
    };
    h.write = [this](const uint8_t *d, size_t n, const std::function<void(int)> &p) {
      done.push_back("write");
      if (!writes) {
        return false;
      }
      flash.assign((const char *)d, n);
      p(50);
      return true;
    };
    h.tell = [this](const UpdateNews &n) { percent = std::max(percent, n.percent); };
    return h;
  }
  std::string list(const std::string &version, const std::string &a, const std::string &b) {
    auto one = [](const char *build, const std::string &d) {
      return std::string(",\"") + build + "_size\":" + std::to_string(d.size()) + ",\"" + build + "_sha256\":\"" + sumOf((const uint8_t *)d.data(), d.size()) + "\"";
    };
    return "{\"format\":1,\"version\":\"" + version + "\",\"notes\":\"Better \\\"nomad_size\\\": 7.\\nFaster.\"" + one("nomad", a) + one("nomad_old_chip", b) + "}";
  }
  // As GitHub does it: the address of the newest release leads to that release's own, which leads to the storage.
  void publish(const std::string &version, const std::string &a, const std::string &b) {
    web.clear();
    std::string l = list(version, a, b);
    put("latest/download", version, "nomad-update.json", l);
    put("latest/download", version, "nomad-update.json.sig", signedBy(key, l));
    put("", version, "update-nomad.bin", a);
    put("", version, "update-nomad_old_chip.bin", b);
  }
  void put(const std::string &latest, const std::string &version, const std::string &name, const std::string &body) {
    std::string own = std::string(RELEASES) + "/download/v" + version + "/" + name, store = "https://storage.example/" + version + "/" + name + "?" + std::string(900, 'x');
    if (!latest.empty()) {
      web[std::string(RELEASES) + "/" + latest + "/" + name] = {302, "", own};
    }
    web[own] = {302, "", store};
    web[store] = {200, body, ""};
  }
  Page &stored(const std::string &name) {
    for (auto &p : web) {
      if (p.first.rfind("https://storage.example/", 0) == 0 && p.first.find("/" + name + "?") != std::string::npos) {
        return p.second;
      }
    }
    abort();
  }
};

static std::string program(int seed, size_t n) {
  std::mt19937 r(seed);
  std::string d(n, 0);
  for (auto &c : d) {
    c = char(r());
  }
  d[0] = char(0xE9);
  d[12] = 18;
  d[13] = 0;
  return d;
}

int main() {
  ok(olderVersion("1.1.0", "1.1.1") && olderVersion("1.9.9", "1.10.0") && olderVersion("1.10.0", "2.0.0") && !olderVersion("1.1.0", "1.1.0") && !olderVersion("1.10.0", "1.9.0"), "versions are compared as numbers");
  ok(!olderVersion("1.1.0", "1.2") && !olderVersion("1.1.0", "9.9.9-beta") && !olderVersion("1.1.0", "") && !olderVersion("1.1.0", "2.0.0/../x"), "anything else is not a version");

  Hub hub;
  std::string trusted = publicPart(hub.key), a = program(1, 700000), b = program(2, 650000);
  auto fresh = [&] {
    hub.publish("1.2.0", a, b);
    hub.flash.clear();
    hub.done.clear();
    hub.allowed = hub.writes = true;
    hub.held = 0;
    hub.percent = 0;
  };
  const std::vector<std::string> WRITTEN = {"let go", "write"};

  fresh();
  Updater u(hub.hal(trusted), "1.1.0", "nomad");
  ok(u.look() && u.news.version == "1.2.0" && u.news.notes == "Better \"nomad_size\": 7.\nFaster." && u.news.looked, "a newer version is found, through GitHub's redirects");
  ok(hub.done.empty(), "looking alone installs nothing");
  ok(u.install() && u.news.step == UpdateNews::DONE && hub.flash == a && hub.done == WRITTEN, "it is written whole, and the radio's wire was let go first");
  ok(hub.percent == 100 && hub.blocks == 0, "with progress, and the memory is given back");
  fresh();
  Updater old(hub.hal(trusted), "1.1.0", "nomad_old_chip");
  ok(old.look() && old.install() && hub.flash == b, "the older chip gets its own program");

  auto refused = [&](const char *what, std::function<void()> spoil, bool found, bool heldNow = false) {
    fresh();
    Updater n(hub.hal(trusted), "1.1.0", "nomad");
    if (!found) {
      spoil();
    }
    bool saw = n.look() && !n.news.version.empty();
    if (found) {
      spoil();
    }
    bool did = n.install();
    ok(saw == found && !did && hub.flash.empty() && hub.held == 0 && hub.blocks == 0 && n.news.step == UpdateNews::IDLE && (n.news.problem.empty() == (!found && n.news.looked)) && (heldNow || hub.done.empty()), what);
  };
  refused("the same version is not offered", [&] { hub.publish("1.1.0", a, b); }, false);
  refused("an older version is not offered, although it is signed", [&] { hub.publish("1.0.9", a, b); }, false);
  refused("a list signed with another key is ignored", [&] { hub.stored("nomad-update.json.sig").body = signedBy(makeKey(), hub.stored("nomad-update.json").body); }, false);
  refused("a changed list is ignored", [&] { hub.stored("nomad-update.json").body[25]++; }, false);
  refused("no signature, no update", [&] { hub.stored("nomad-update.json.sig").body.clear(); }, false);
  refused("nothing is published yet", [&] { hub.web.clear(); }, false);
  refused("a list that never ends", [&] { hub.stored("nomad-update.json").body = std::string(1 << 20, ' '); }, false);
  refused("a redirect to an address without encryption", [&] { hub.web[std::string(RELEASES) + "/latest/download/nomad-update.json"].next = "http://storage.example/x"; }, false);
  refused("redirects in a circle", [&] { hub.web[std::string(RELEASES) + "/latest/download/nomad-update.json"].next = std::string(RELEASES) + "/latest/download/nomad-update.json"; }, false);
  refused("a program too big for its slot", [&] { hub.publish("1.2.0", program(3, 0x640001), b); }, false);
  refused("one changed byte in the program", [&] { hub.stored("update-nomad.bin").body[400000] ^= 1; }, true);
  refused("the other chip's program under the wrong name", [&] { hub.stored("update-nomad.bin").body = b; }, true);
  refused("a program with extra bytes at the end", [&] { hub.stored("update-nomad.bin").body += "x"; }, true);
  refused("a download that breaks off", [&] { hub.stored("update-nomad.bin").cut = 300000; }, true);
  refused("a server that doesn't say how big it is", [&] { hub.stored("update-nomad.bin").saysSize = false; }, true);
  refused("navigation started while it was downloading", [&] { hub.allowed = false; }, true);
  refused("a signed file that is not a program for this chip", [&] {
    std::string c = a;
    c[12] = 13;
    hub.publish("1.2.0", c, b);
  }, true);
  refused("the flash can't be written: the wire is taken back", [&] { hub.writes = false; }, true, true);
  ok(hub.done == std::vector<std::string>({"let go", "write", "take back"}), "in that order");

  fresh();
  Updater again(hub.hal(trusted), "1.1.0", "nomad");
  hub.stored("update-nomad.bin").cut = 300000;
  again.look();
  bool first = again.install();
  hub.stored("update-nomad.bin").cut = SIZE_MAX;
  ok(!first && again.news.version == "1.2.0" && again.install() && hub.flash == a, "after a broken download it can be tried again");

  UpdateClock c;
  ok(!c.due(false, false, 1000) && c.due(true, false, 2000) && !c.due(true, true, 3000), "it looks as soon as Wi-Fi is up");
  ok(!c.due(true, false, 2000 + 3599000) && c.due(true, false, 2000 + 3600000), "an hour later if that failed");
  ok(!c.due(true, true, 3602000 + 86399000u) && c.due(true, true, 3602000 + 86400000u), "a day later if it worked");
  return bad != 0;
}
