// ATLAS's own page on NOMAD's screen: one long-lived connection to nomad_view.py on ATLAS. Pictures come in, touches and typing go out.
// The messages are listed at the top of nomad_view.py. step() runs in its own task; everything else is called from loop().
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
namespace nomad {
struct ViewHal {
  std::function<bool(const std::string &ip, const std::string &pin)> open;              // TLS. true only when ATLAS has this key
  std::function<bool(const std::string &)> send;
  std::function<int(uint8_t *, size_t, uint32_t ms)> receive;                           // waits up to ms. 0: nothing yet, -1: closed
  std::function<void()> close;
  std::function<uint32_t()> ms;
  std::function<void(uint8_t *, size_t)> random;
};

// Takes WebSocket frames apart. The server's frames are not masked.
class WsReader {
 public:
  static constexpr size_t MOST = 600000;
  std::function<void(int kind, std::string &&)> got;    // kind: 1 text, 2 picture, 8 closed, 9 ping
  bool feed(const uint8_t *d, size_t n) {               // false: not a WebSocket any more
    in_.append(reinterpret_cast<const char *>(d), n);
    size_t at = 0;
    while (in_.size() - at >= 2) {
      const uint8_t *p = reinterpret_cast<const uint8_t *>(in_.data()) + at;
      const size_t have = in_.size() - at;
      const int op = p[0] & 15;
      size_t len = p[1] & 127, head = 2;
      if (p[0] & 0x70 || p[1] & 128) {
        return false;
      }
      if (len == 126) {
        head = 4;
        if (have < head) {
          break;
        }
        len = p[2] << 8 | p[3];
      } else if (len == 127) {
        head = 10;
        if (have < head) {
          break;
        }
        uint64_t l = 0;
        for (int i = 0; i < 8; i++) {
          l = l << 8 | p[2 + i];
        }
        if (l > MOST) {
          return false;
        }
        len = size_t(l);
      }
      if (len > MOST || whole_.size() + len > MOST) {
        return false;
      }
      if (have < head + len) {
        in_.reserve(at + head + len);
        break;
      }
      std::string body = in_.substr(at + head, len);
      at += head + len;
      if (op >= 8) {
        got(op, std::move(body));
        continue;
      }
      if (op) {
        kind_ = op;
        whole_.clear();
      }
      whole_ += body;
      if (p[0] & 128) {
        got(kind_, std::move(whole_));
        whole_.clear();
      }
    }
    in_.erase(0, at);
    return true;
  }
  void clear() {
    in_.clear();
    whole_.clear();
  }

 private:
  std::string in_, whole_;
  int kind_ = 0;
};
inline std::string wsFrame(int op, const std::string &body, const uint8_t mask[4]) {
  std::string o(1, char(0x80 | op));
  if (body.size() < 126) {
    o += char(0x80 | body.size());
  } else {
    o += char(0x80 | 126);
    o += char(body.size() >> 8);
    o += char(body.size());
  }
  o.append(reinterpret_cast<const char *>(mask), 4);
  for (size_t i = 0; i < body.size(); i++) {
    o += char(body[i] ^ mask[i & 3]);
  }
  return o;
}

class AtlasView {
 public:
  static constexpr int W = 480, H = 768;
  static constexpr uint32_t SILENCE = 1800;             // ATLAS sends something every half second
  static constexpr uint32_t KEEP = 55000;               // a hidden view stays connected this long, so coming back is quick
  typedef std::shared_ptr<const std::string> Picture;
  struct News {
    bool ready = false;                                 // connected, and the page is open
    int field = 0;                                      // 1: a text box is selected, 2: for a password
    std::string question, note, ended;                  // ended: why it stopped, once
    int refused = 0;                                    // the web server's answer when it was not 101
  };
  ViewHal h;
  explicit AtlasView(ViewHal hal) : h(std::move(hal)) {
    reader_.got = [this](int kind, std::string &&s) { heard(kind, std::move(s)); };
  }

  // ---- from loop()
  void target(const std::string &ip, const std::string &token, const std::string &pin) {                                // all empty: no ATLAS
    std::lock_guard<std::mutex> g(lock_);
    if (ip != ip_ || token != token_ || pin != pin_) {
      ip_ = ip;
      token_ = token;
      pin_ = pin;
      moved_ = true;
      news_.refused = 0;
    }
  }
  void show(bool on) {
    std::lock_guard<std::mutex> g(lock_);
    if (on == shown_) {
      return;
    }
    shown_ = on;
    hiddenAt_ = h.ms();
    retryAt_ = h.ms();
    if (news_.ready) {
      out_.push_back(on ? "s1" : "s0");
    }
    if (!on) {
      picture_.reset();
      fresh_ = false;
    }
  }
  void say(const std::string &m) {
    std::lock_guard<std::mutex> g(lock_);
    if (!news_.ready) {
      return;
    }
    if (m[0] == 'm' && !out_.empty() && out_.back()[0] == 'm') {
      out_.back() = m;                                  // only where the finger is now matters
    } else if (out_.size() < 200) {
      out_.push_back(m);
    }
  }
  News news() {                                         // question, note and ended are told once
    std::lock_guard<std::mutex> g(lock_);
    News n = news_;
    news_.question.clear();
    news_.note.clear();
    news_.ended.clear();
    return n;
  }
  Picture picture(bool *fresh = nullptr) {              // fresh: not taken before
    std::lock_guard<std::mutex> g(lock_);
    if (fresh) {
      *fresh = fresh_;
      fresh_ = false;
    }
    return picture_;
  }
  bool waiting() {
    std::lock_guard<std::mutex> g(lock_);
    return fresh_;
  }

  // ---- from its own task, again and again. Returns how long to wait before the next call.
  uint32_t step() {
    std::string ip, token, pin;
    bool want;
    {
      std::lock_guard<std::mutex> g(lock_);
      ip = ip_;
      token = token_;
      pin = pin_;
      want = !ip.empty() && !token.empty() && !pin.empty() && (shown_ || (open_ && h.ms() - hiddenAt_ < KEEP));
      if (moved_) {
        moved_ = false;
        want &= !open_;                                 // first let go of the old one
        retryAt_ = h.ms();
      }
    }
    if (!want) {
      shut(ip.empty() ? "ATLAS is out of reach" : "");
      return 50;
    }
    if (!open_) {
      if (int32_t(h.ms() - retryAt_) < 0) {
        return 50;
      }
      connect(ip, token, pin);
      return 0;
    }
    std::vector<std::string> out;
    {
      std::lock_guard<std::mutex> g(lock_);
      out.swap(out_);
    }
    std::string bytes;
    for (auto &m : out) {
      bytes += frame(1, m);
    }
    if (!bytes.empty() && !h.send(bytes)) {
      shut("The connection to ATLAS broke");
      return 0;
    }
    uint8_t b[4096];
    int n = h.receive(b, sizeof b, 10);
    if (n < 0 || (n > 0 && !reader_.feed(b, n))) {
      shut("The connection to ATLAS broke");
    } else if (n > 0) {
      heardAt_ = h.ms();
    } else if (h.ms() - heardAt_ > SILENCE) {
      shut("ATLAS is out of reach");
    }
    if (closing_) {
      shut(why_.empty() ? "ATLAS closed its page" : why_);
    }
    return 0;
  }

 private:
  std::mutex lock_;
  std::string ip_, token_, pin_;
  bool moved_ = false, shown_ = false, fresh_ = false;
  uint32_t hiddenAt_ = 0, retryAt_ = 0;
  News news_;
  Picture picture_;
  std::vector<std::string> out_;
  // only used by step()
  WsReader reader_;
  bool open_ = false, closing_ = false;
  std::string why_;
  uint32_t heardAt_ = 0;

  std::string frame(int op, const std::string &m) {
    uint8_t mask[4];
    h.random(mask, 4);
    return wsFrame(op, m, mask);
  }
  void connect(const std::string &ip, const std::string &token, const std::string &pin) {
    reader_.clear();
    closing_ = false;
    why_.clear();
    int status = 0;
    std::string answer;
    size_t end = std::string::npos;
    if (h.open(ip, pin)) {                              // the key is checked in there, before the token is sent
      static const char *B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
      uint8_t r[22];
      h.random(r, 22);
      std::string key;
      for (int i = 0; i < 21; i++) {
        key += B64[r[i] & 63];
      }
      key += B64[(r[21] & 3) << 4];                     // 16 bytes in base64
      key += "==";
      h.send("GET /nomad-view HTTP/1.1\r\nHost: " + ip + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " + key + "\r\nAuthorization: Bearer " + token + "\r\n\r\n");
      const uint32_t began = h.ms();
      uint8_t b[1024];
      while (h.ms() - began < 8000 && answer.size() < 8192 && end == std::string::npos) {
        int n = h.receive(b, sizeof b, 100);
        if (n < 0) {
          break;
        }
        answer.append(reinterpret_cast<char *>(b), n);
        end = answer.find("\r\n\r\n");
      }
      if (end != std::string::npos && answer.size() > 12) {
        status = atoi(answer.c_str() + 9);
      }
    }
    open_ = true;                                       // so that shut() closes it
    heardAt_ = h.ms();
    if (status != 101) {
      {
        std::lock_guard<std::mutex> g(lock_);
        news_.refused = status;
      }
      shut(status == 404 ? "This ATLAS can't show its page here. Update ATLAS first" : "ATLAS did not open its page");
      return;
    }
    {
      std::lock_guard<std::mutex> g(lock_);
      news_.refused = 0;
      out_.clear();
    }
    const std::string rest = answer.substr(end + 4);
    if (!reader_.feed(reinterpret_cast<const uint8_t *>(rest.data()), rest.size())) {
      closing_ = true;
    }
  }
  void shut(const char *why) { shut(std::string(why)); }
  void shut(const std::string &why) {
    if (!open_) {
      return;
    }
    open_ = false;
    h.close();
    reader_.clear();
    std::lock_guard<std::mutex> g(lock_);
    const int refused = news_.refused;
    news_ = News{};
    news_.refused = refused;
    news_.ended = shown_ ? why : "";
    out_.clear();
    picture_.reset();
    fresh_ = false;
    retryAt_ = h.ms() + 5000;
  }
  void heard(int kind, std::string &&s) {
    if (kind == 9) {
      h.send(frame(10, s.substr(0, 125)));
    } else if (kind == 8) {
      closing_ = true;
    } else if (kind == 2) {
      auto p = std::make_shared<const std::string>(std::move(s));
      std::lock_guard<std::mutex> g(lock_);
      if (shown_) {
        picture_ = p;
        fresh_ = true;
      }
    } else if (kind == 1 && !s.empty()) {
      std::lock_guard<std::mutex> g(lock_);
      const std::string rest = plain(s.substr(1));
      switch (s[0]) {
        case 'r':
          news_.ready = true;
          if (!shown_) {
            out_.push_back("s0");
          }
          break;
        case 'f': news_.field = rest == "1" ? 1 : rest == "2" ? 2 : 0; break;
        case 'q': news_.question = rest; break;
        case 'i': news_.note = rest; break;
        case 'x':
          why_ = rest;
          closing_ = true;
          break;
      }
    }
  }
  static std::string plain(const std::string &s) {      // the letters NOMAD's screen has
    std::string o;
    for (unsigned char c : s) {
      if (c >= 32 && c < 127) {
        o += char(c);
      } else if (c == '\n') {
        o += ' ';
      }
    }
    return o.substr(0, 300);
  }
};
}  // namespace nomad
