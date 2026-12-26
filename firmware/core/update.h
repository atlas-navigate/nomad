// New versions of NOMAD, from the releases on GitHub. Portable: the main program gives it the web, the flash and the signature check (UpdateHal).
// A release has a signed list (nomad-update.json) with the size and SHA-256 of the program for each chip version. Nothing is written before all of it is checked.
#pragma once
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include "atlas_link.h"
#define NOMAD_VERSION "1.1.1"
namespace nomad {
constexpr const char *RELEASES = "https://github.com/atlas-navigate/nomad/releases";

// Three numbers, such as 1.10.2, and nothing else.
inline bool versionParts(const std::string &v, int out[3]) {
  int used = 0;
  return v.size() < 16 && v.find_first_not_of("0123456789.") == std::string::npos && sscanf(v.c_str(), "%d.%d.%d%n", out, out + 1, out + 2, &used) == 3 && used == int(v.size());
}
inline bool olderVersion(const std::string &has, const std::string &wants) {
  int a[3], b[3];
  return versionParts(has, a) && versionParts(wants, b) && std::lexicographical_compare(a, a + 3, b, b + 3);
}

// ---------------------------------------------------------------- the web
using WebTake = std::function<bool(const uint8_t *data, size_t n, size_t total)>;       // false: no more of it. total is 0 when the server doesn't say
// One request. Returns the HTTP status, or 0 when it did not work or stopped halfway. `take` gets the body of a 200 only; `next` is where a redirect goes.
using WebGet = std::function<int(const std::string &url, std::string &next, const WebTake &take)>;

inline int webFollow(const WebGet &get, std::string url, const WebTake &take) {          // GitHub sends every download on to another address, twice
  for (int hop = 0; hop < 6; hop++) {
    if (url.rfind("https://", 0) != 0) {
      return 0;
    }
    std::string next;
    int status = get(url, next, take);
    if (status < 300 || status > 308 || next.empty()) {
      return status;
    }
    url = next;
  }
  return 0;
}
inline int webText(const WebGet &get, const std::string &url, size_t most, std::string &out) {
  out.clear();
  return webFollow(get, url, [&](const uint8_t *d, size_t n, size_t) {
    if (out.size() + n > most) {
      return false;
    }
    out.append((const char *)d, n);
    return true;
  });
}
// A file into memory from `alloc`. The caller frees `data`, also after a failure.
struct WebFile {
  uint8_t *data = nullptr;
  size_t size = 0, have = 0;
};
inline bool webFile(const WebGet &get, const std::string &url, size_t least, size_t most, const std::function<void *(size_t)> &alloc, const std::function<void(int)> &percent, WebFile &f) {
  int status = webFollow(get, url, [&](const uint8_t *d, size_t n, size_t total) {
    if (!f.data) {
      if (total < least || total > most || !(f.data = (uint8_t *)alloc(total))) {
        return false;
      }
      f.size = total;
    }
    if (f.have + n > f.size) {
      return false;
    }
    memcpy(f.data + f.have, d, n);
    f.have += n;
    percent(int(f.have * 100LL / f.size));
    return true;
  });
  return status == 200 && f.data && f.have == f.size;
}

// ---------------------------------------------------------------- the update
struct UpdateNews {
  enum Step : uint8_t { IDLE, LOOKING, LOADING, WRITING, DONE } step = IDLE;             // DONE: it starts at the next restart
  int percent = 0;
  bool looked = false;                                  // the last look got an answer
  std::string version, notes, problem;                  // version: the newer one that can be installed, or empty
  bool running() const { return step == LOADING || step == WRITING || step == DONE; }
};
struct UpdateHal {
  WebGet get;
  std::function<bool(const std::string &text, const std::string &signature)> genuine;    // signed with NOMAD's release key
  std::function<std::string(const uint8_t *, size_t)> sha256;                            // as 64 hex digits
  std::function<void *(size_t)> alloc;
  std::function<void(void *)> free;
  std::function<bool()> allowed;                                                         // still a good moment to write (App::updateBlocked)
  std::function<void(bool)> writing;                                                     // true just before the flash is written, false after a failure
  std::function<bool(const uint8_t *, size_t, const std::function<void(int)> &)> write;  // into the program slot that is not running
  std::function<void(const UpdateNews &)> tell;
};
class Updater {                                         // look() and install() wait for the network: call them from a task of their own
 public:
  UpdateNews news;
  Updater(UpdateHal h, std::string has, std::string build) : h_(std::move(h)), has_(std::move(has)), build_(std::move(build)) {}

  bool look() {
    news.problem.clear();
    step(UpdateNews::LOOKING);
    news.looked = false;
    news.version.clear();
    news.notes.clear();
    std::string list, sign;
    int status = webText(h_.get, std::string(RELEASES) + "/latest/download/nomad-update.json", 8192, list);
    if (status == 200) {
      status = webText(h_.get, std::string(RELEASES) + "/latest/download/nomad-update.json.sig", 256, sign);
    }
    if (status == 404) {
      return fail("No published version was found.");
    }
    if (status != 200) {
      return fail("GitHub could not be reached. Check that this Wi-Fi has internet.");
    }
    if (!h_.genuine(list, sign)) {
      return fail("The answer was not signed by the makers of NOMAD, so it was ignored.");
    }
    int parts[3];
    std::string version = jsonGet(list, "version");
    size_ = strtoul(jsonGet(list, build_ + "_size").c_str(), nullptr, 10);
    sha_ = jsonGet(list, build_ + "_sha256");
    if (jsonGet(list, "format") != "1" || !versionParts(version, parts) || size_ < LEAST || size_ > MOST || sha_.size() != 64) {
      return fail("The newest version can't be installed over Wi-Fi. See the NOMAD page on GitHub.");
    }
    if (olderVersion(has_, version)) {
      news.version = version;
      news.notes = jsonGet(list, "notes").substr(0, 1500);
    }
    news.looked = true;
    step(UpdateNews::IDLE);
    return true;
  }

  bool install() {
    if (news.version.empty()) {
      return false;
    }
    news.problem.clear();
    step(UpdateNews::LOADING);
    WebFile f;
    bool got = webFile(h_.get, std::string(RELEASES) + "/download/v" + news.version + "/update-" + build_ + ".bin", size_, size_, h_.alloc, [this](int p) { percent(p); }, f);
    const char *wrong = nullptr;
    if (!got) {
      wrong = "The download stopped. Check the Wi-Fi and try again.";
    } else if (h_.sha256(f.data, f.size) != sha_ || f.data[0] != 0xE9 || f.data[12] != 18 || f.data[13] != 0) {          // 18: a program for the ESP32-P4
      wrong = "The download was damaged, so it was thrown away. Try again.";
    } else if (!h_.allowed()) {
      wrong = "NOMAD was busy when the download ended. Try again later.";
    } else {
      step(UpdateNews::WRITING);
      h_.writing(true);
      if (!h_.write(f.data, f.size, [this](int p) { percent(p); })) {
        h_.writing(false);
        wrong = "The new version could not be written. NOMAD keeps this one.";
      }
    }
    h_.free(f.data);
    if (wrong) {
      return fail(wrong);
    }
    step(UpdateNews::DONE);
    return true;
  }

 private:
  static constexpr size_t LEAST = 500000, MOST = 0x640000;                               // MOST: a program slot (default_16MB.csv)
  UpdateHal h_;
  std::string has_, build_, sha_;
  size_t size_ = 0;
  void step(UpdateNews::Step s) {
    news.step = s;
    news.percent = 0;
    h_.tell(news);
  }
  void percent(int p) {
    if (p != news.percent) {
      news.percent = p;
      h_.tell(news);
    }
  }
  bool fail(const char *why) {
    news.problem = why;
    step(UpdateNews::IDLE);
    return false;
  }
};

// When to look by itself: as soon as Wi-Fi is up, then once a day. After a failure, such as Wi-Fi without internet, once an hour.
struct UpdateClock {
  bool due(bool wifiUp, bool lastWorked, uint32_t ms) {
    if (!wifiUp || (asked_ && ms - at_ < (lastWorked ? 24u : 1u) * 3600000u)) {
      return false;
    }
    asked(ms);
    return true;
  }
  void asked(uint32_t ms) {
    asked_ = true;
    at_ = ms;
  }

 private:
  bool asked_ = false;
  uint32_t at_ = 0;
};
}  // namespace nomad
