// The one owner of NOMAD's Wi-Fi radio. AtlasLink, Settings and the Scanner ask it; nothing else scans or joins.
// It never waits: poll() is called often from the Wi-Fi task. Others post a request and look for its answer.
#pragma once
#include <algorithm>
#include <deque>
#include <mutex>
#include <string>
#include <vector>
#include "atlas_link.h"
namespace nomad {
enum class WifiKind : uint8_t { OPEN, PASSWORD, LOGIN };  // LOGIN needs a user name, which NOMAD can't do
struct WifiSeen {
  std::string ssid;
  int rssi = -100;
  WifiKind kind = WifiKind::PASSWORD;
  uint8_t bssid[6] = {};
  uint8_t channel = 0;
};
enum class WifiEnd : uint8_t { OK, WRONG_PASSWORD, NOT_FOUND, NO_ADDRESS, FAILED, REFUSED };
struct WifiState {                                      // what the radio says right now
  bool joined = false;                                  // the network accepted NOMAD
  bool address = false;                                 // and gave it an address
  std::string ssid;
  WifiEnd trouble = WifiEnd::OK;                        // why the last begin() failed, once that is known
};
struct WifiHal {
  std::function<bool(bool listenOnly)> startScan;       // listenOnly: send nothing, just wait for each network to announce itself
  std::function<int(std::vector<WifiSeen> &)> scanned;  // -1 still busy, -2 failed, 0 done
  std::function<void(const Net &)> begin;               // must forget the trouble of the join before it
  std::function<void()> leave;
  std::function<WifiState()> state;
  std::function<void(const std::string &)> save;        // holds passwords: never log it
};

class WifiManager {
 public:
  enum Who : uint8_t { AUTO, ATLAS, SCANNER, USER };    // later ones matter more
  explicit WifiManager(WifiHal hal) : h(std::move(hal)) {}

  // ---- requests, from any task. Each returns a number for done().
  uint32_t scan(Who who) { return post({SCAN, who, {}, 0, 0}); }
  uint32_t join(Who who, const Net &n, uint32_t timeoutMs) { return post({JOIN, who, n, timeoutMs, 0}); }
  // True once the request is finished. Each answer is given once.
  bool done(uint32_t id, WifiEnd *end = nullptr, std::vector<WifiSeen> *seen = nullptr) {
    std::lock_guard<std::mutex> g(lock_);
    for (size_t i = 0; i < answers_.size(); i++) {
      if (answers_[i].id == id) {
        if (end) {
          *end = answers_[i].end;
        }
        if (seen) {
          *seen = seen_;
        }
        answers_.erase(answers_.begin() + i);
        return true;
      }
    }
    return false;
  }
  void disconnect() {                                   // stays off until a network is picked, or Follow ATLAS
    std::lock_guard<std::mutex> g(lock_);
    cancelAll(WifiEnd::REFUSED);
    held_.clear();
    off_ = true;
    h.leave();
  }
  void followAtlas() {
    std::lock_guard<std::mutex> g(lock_);
    held_.clear();
    off_ = false;
    nextAuto_ = 0;
  }
  void forget(const std::string &ssid) {
    std::lock_guard<std::mutex> g(lock_);
    saved_.erase(std::remove_if(saved_.begin(), saved_.end(), [&](const Net &n) { return n.ssid == ssid; }), saved_.end());
    store();
    if (held_ == ssid) {
      held_.clear();
    }
    if (h.state().ssid == ssid) {
      h.leave();
    }
  }
  void forgetAll() {
    std::lock_guard<std::mutex> g(lock_);
    cancelAll(WifiEnd::REFUSED);
    saved_.clear();
    held_.clear();
    off_ = false;
    store();
    h.leave();
  }

  // ---- what is going on, from any task
  bool held() {                                         // the person picked this network, so ATLAS may not move NOMAD off it
    std::lock_guard<std::mutex> g(lock_);
    return !held_.empty();
  }
  bool off() {
    std::lock_guard<std::mutex> g(lock_);
    return off_;
  }
  bool knows(const std::string &ssid) {
    std::lock_guard<std::mutex> g(lock_);
    return find(ssid) != nullptr;
  }
  std::vector<std::string> savedNames() {
    std::lock_guard<std::mutex> g(lock_);
    std::vector<std::string> v;
    for (auto &n : saved_) {
      v.push_back(n.ssid);
    }
    return v;
  }
  Net savedNet(const std::string &ssid) {
    std::lock_guard<std::mutex> g(lock_);
    const Net *n = find(ssid);
    return n ? *n : Net{ssid, ""};
  }

  void load(const std::string &j) {
    std::lock_guard<std::mutex> g(lock_);
    saved_.clear();
    for (int i = 0; i < MAX_SAVED; i++) {
      std::string s = jsonGet(j, "s" + std::to_string(i));
      if (s.empty()) {
        break;
      }
      saved_.push_back({s, jsonGet(j, "p" + std::to_string(i))});
    }
  }

  // ---- the Wi-Fi task calls this about every 50 ms
  void poll(uint32_t ms) {
    std::lock_guard<std::mutex> g(lock_);
    ms_ = ms;
    WifiState st = h.state();
    watchHeld(st);
    if (busy_) {
      step(st);
      return;
    }
    if (!jobs_.empty()) {
      start(st);
      return;
    }
    if (!st.address && !off_ && !saved_.empty() && int32_t(ms - nextAuto_) >= 0) {
      autoJoin();
    }
  }

 private:
  static constexpr int MAX_SAVED = 12;
  enum What : uint8_t { SCAN, JOIN };
  struct Job {
    What what;
    Who who;
    Net net;
    uint32_t timeout;
    uint32_t id;
  };
  struct Answer {
    uint32_t id;
    WifiEnd end;
  };
  WifiHal h;
  std::mutex lock_;
  std::deque<Job> jobs_;
  std::vector<Answer> answers_;
  std::vector<WifiSeen> seen_;
  std::vector<Net> saved_;                              // most recently picked first
  std::string held_;
  Job job_{};
  bool busy_ = false, off_ = false, autoScanned_ = false;
  uint32_t ms_ = 0, began_ = 0, nextId_ = 1, nextAuto_ = 0, lostSince_ = 0;
  bool lost_ = false;

  const Net *find(const std::string &ssid) const {
    for (auto &n : saved_) {
      if (n.ssid == ssid) {
        return &n;
      }
    }
    return nullptr;
  }
  void store() {
    std::string o = "{";
    for (size_t i = 0; i < saved_.size(); i++) {
      std::string k = std::to_string(i);
      o += (i ? "," : "") + jsonStr("s" + k) + ":" + jsonStr(saved_[i].ssid) + "," + jsonStr("p" + k) + ":" + jsonStr(saved_[i].psk);
    }
    h.save(o + "}");
  }
  uint32_t post(Job j) {
    std::lock_guard<std::mutex> g(lock_);
    j.id = nextId_++;
    if (j.who == USER && busy_ && job_.what == JOIN && job_.who < USER) {
      finish(WifiEnd::REFUSED);                         // a person never waits for a join they didn't ask for
    }
    auto at = std::find_if(jobs_.begin(), jobs_.end(), [&](const Job &o) { return o.who < j.who; });
    jobs_.insert(at, j);
    return j.id;
  }
  void answer(uint32_t id, WifiEnd e) {
    answers_.push_back({id, e});
    if (answers_.size() > 16) {
      answers_.erase(answers_.begin());                 // nobody came for it
    }
  }
  void finish(WifiEnd e) {
    busy_ = false;
    if (job_.who != AUTO) {
      answer(job_.id, e);
    }
  }
  void cancelAll(WifiEnd e) {
    if (busy_) {
      finish(e);
    }
    for (auto &j : jobs_) {
      answer(j.id, e);
    }
    jobs_.clear();
  }
  // A hand-picked network is let go only when it stays away. Short drop-outs are joined again.
  void watchHeld(const WifiState &st) {
    if (held_.empty() || busy_) {
      return;
    }
    if (st.address && st.ssid == held_) {
      lost_ = false;
      return;
    }
    if (!lost_) {
      lost_ = true;
      lostSince_ = ms_;
      const Net *n = find(held_);
      if (n) {
        jobs_.push_back({JOIN, AUTO, *n, 15000, 0});
      }
      return;
    }
    if (ms_ - lostSince_ > 1000 && jobs_.empty()) {
      held_.clear();
      lost_ = false;
    }
  }
  void start(const WifiState &st) {
    job_ = jobs_.front();
    jobs_.pop_front();
    began_ = ms_;
    busy_ = true;
    if (job_.what == SCAN) {
      if (!h.startScan(job_.who == SCANNER)) {
        finish(WifiEnd::FAILED);
      }
      return;
    }
    if (job_.who == ATLAS && (off_ || (!held_.empty() && held_ != job_.net.ssid))) {
      finish(WifiEnd::REFUSED);
      return;
    }
    if (job_.who != USER && st.address && st.ssid == job_.net.ssid) {
      finish(WifiEnd::OK);                              // already there
      return;
    }
    if (job_.who == USER) {
      off_ = false;
      held_.clear();
      lost_ = false;
    }
    h.begin(job_.net);
  }
  void step(const WifiState &st) {
    if (job_.what == SCAN) {
      std::vector<WifiSeen> v;
      int r = h.scanned(v);
      if (r == -1 && ms_ - began_ < 15000) {
        return;
      }
      if (r != 0) {
        finish(WifiEnd::FAILED);
        return;
      }
      keepStrongest(v);
      finish(WifiEnd::OK);
      return;
    }
    if (st.address && st.ssid == job_.net.ssid) {
      if (job_.who == USER) {
        saved_.erase(std::remove_if(saved_.begin(), saved_.end(), [&](const Net &n) { return n.ssid == job_.net.ssid; }), saved_.end());
        saved_.insert(saved_.begin(), job_.net);
        if (saved_.size() > MAX_SAVED) {
          saved_.pop_back();
        }
        store();
        held_ = job_.net.ssid;
        lost_ = false;
      }
      finish(WifiEnd::OK);
      return;
    }
    if (st.trouble != WifiEnd::OK) {
      WifiEnd e = st.trouble;
      h.leave();
      finish(e);
      return;
    }
    if (ms_ - began_ >= job_.timeout) {
      h.leave();
      finish(st.joined ? WifiEnd::NO_ADDRESS : WifiEnd::FAILED);
    }
  }
  // One row per name, strongest first. The same network often has several stations.
  void keepStrongest(std::vector<WifiSeen> &v) {
    std::stable_sort(v.begin(), v.end(), [](const WifiSeen &a, const WifiSeen &b) { return a.rssi > b.rssi; });
    seen_.clear();
    for (auto &n : v) {
      bool dup = !n.ssid.empty() && std::any_of(seen_.begin(), seen_.end(), [&](const WifiSeen &o) { return o.ssid == n.ssid; });
      if (!dup) {
        seen_.push_back(n);
      }
    }
  }
  // Without ATLAS: look around, then try the strongest saved network. Hidden ones never show up in a scan, so they are tried when nothing else is there.
  void autoJoin() {
    if (!autoScanned_) {
      autoScanned_ = true;
      jobs_.push_back({SCAN, AUTO, {}, 0, 0});
      return;
    }
    autoScanned_ = false;
    nextAuto_ = ms_ + 60000;
    for (auto &s : seen_) {
      if (const Net *n = find(s.ssid)) {
        jobs_.push_back({JOIN, AUTO, *n, 15000, 0});
        return;
      }
    }
    hidden_ = saved_.empty() ? 0 : (hidden_ + 1) % saved_.size();
    jobs_.push_back({JOIN, AUTO, saved_[hidden_], 8000, 0});
  }
  size_t hidden_ = 0;
};
}  // namespace nomad
