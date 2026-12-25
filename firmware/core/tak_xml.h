// Reads and writes the XML of ATAK's messages ("Cursor on Target"). Portable.
// Everything it reads comes from strangers on the network, so it never trusts a length, and what it does not understand it skips.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
namespace nomad {
inline std::string xmlText(const std::string &s) {      // for text and for attributes
  std::string o;
  for (unsigned char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      case '\'': o += "&apos;"; break;
      default: o += c < 32 && c != '\n' && c != '\t' ? ' ' : char(c);
    }
  }
  return o;
}
inline std::string xmlPlain(const std::string &s) {     // the other way
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    size_t end = s[i] == '&' ? s.find(';', i) : std::string::npos;
    if (end == std::string::npos || end - i > 10) {
      o += s[i];
      continue;
    }
    std::string name = s.substr(i + 1, end - i - 1);
    uint32_t u = 0;
    if (name == "amp") {
      u = '&';
    } else if (name == "lt") {
      u = '<';
    } else if (name == "gt") {
      u = '>';
    } else if (name == "quot") {
      u = '"';
    } else if (name == "apos") {
      u = '\'';
    } else if (name.size() > 1 && name[0] == '#') {
      u = name[1] == 'x' ? strtoul(name.c_str() + 2, nullptr, 16) : strtoul(name.c_str() + 1, nullptr, 10);
    }
    if (!u || u > 0x10FFFF) {
      o += s[i];
      continue;
    }
    if (u < 0x80) {
      o += char(u);
    } else if (u < 0x800) {
      o += char(0xC0 | u >> 6);
      o += char(0x80 | (u & 63));
    } else {
      if (u < 0x10000) {
        o += char(0xE0 | u >> 12);
      } else {
        o += char(0xF0 | u >> 18);
        o += char(0x80 | (u >> 12 & 63));
      }
      o += char(0x80 | (u >> 6 & 63));
      o += char(0x80 | (u & 63));
    }
    i = end;
  }
  return o;
}

struct XmlTag {
  std::string name;                                     // without the part before a colon
  std::vector<std::pair<std::string, std::string>> attrs;
  bool closes = false, alone = false;                   // </name>, <name/>
  std::string get(const char *k) const {
    for (auto &a : attrs) {
      if (a.first == k) {
        return a.second;
      }
    }
    return "";
  }
  bool has(const char *k) const {
    for (auto &a : attrs) {
      if (a.first == k) {
        return true;
      }
    }
    return false;
  }
};
class XmlIn {
 public:
  std::string before;                                   // the text in front of the last tag
  explicit XmlIn(const std::string &s) : s_(s) {}
  bool next(XmlTag &t) {
    before.clear();
    for (;;) {
      size_t at = s_.find('<', p_);
      if (at == std::string::npos) {
        return false;
      }
      before += xmlPlain(s_.substr(p_, at - p_));
      if (!s_.compare(at, 9, "<![CDATA[")) {
        size_t end = s_.find("]]>", at);
        if (end == std::string::npos) {
          return false;
        }
        before += s_.substr(at + 9, end - at - 9);
        p_ = end + 3;
        continue;
      }
      const char *stop = !s_.compare(at, 4, "<!--") ? "-->" : !s_.compare(at, 2, "<?") ? "?>" : !s_.compare(at, 2, "<!") ? ">" : nullptr;
      if (stop) {                                       // comments and the like. Entities from a DOCTYPE are never read
        size_t end = s_.find(stop, at);
        if (end == std::string::npos) {
          return false;
        }
        p_ = end + strlen(stop);
        continue;
      }
      return read(at + 1, t);
    }
  }

 private:
  const std::string &s_;
  size_t p_ = 0;
  static bool space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
  static std::string bare(const std::string &n) {
    size_t c = n.rfind(':');
    return c == std::string::npos ? n : n.substr(c + 1);
  }
  std::string word(size_t &i) {
    size_t from = i;
    while (i < s_.size() && !space(s_[i]) && !strchr("=/<>\"'", s_[i])) {
      i++;
    }
    return s_.substr(from, i - from);
  }
  bool read(size_t i, XmlTag &t) {
    t = {};
    if (i < s_.size() && s_[i] == '/') {
      t.closes = true;
      i++;
    }
    t.name = bare(word(i));
    while (i < s_.size()) {
      if (space(s_[i])) {
        i++;
      } else if (s_[i] == '>') {
        p_ = i + 1;
        return !t.name.empty();
      } else if (s_[i] == '/') {
        t.alone = true;
        i++;
      } else {
        std::string key = word(i);
        while (i < s_.size() && space(s_[i])) {
          i++;
        }
        if (key.empty() || i >= s_.size() || s_[i] != '=') {
          return false;
        }
        i++;
        while (i < s_.size() && space(s_[i])) {
          i++;
        }
        char q = i < s_.size() ? s_[i] : 0;
        size_t end = q == '"' || q == '\'' ? s_.find(q, i + 1) : std::string::npos;
        if (end == std::string::npos || t.attrs.size() >= 40) {
          return false;
        }
        t.attrs.push_back({key, xmlPlain(s_.substr(i + 1, end - i - 1))});
        i = end + 1;
      }
    }
    return false;
  }
};

// Cuts a stream into events. TAK sends them back to back, and "</event>" is the only mark between them.
class XmlCut {
 public:
  static constexpr size_t MOST = 65536;                 // a bigger event, such as a long drawing, is skipped
  template <class F>
  void feed(const char *d, size_t n, F event) {
    buf_.append(d, n);
    size_t at;
    while ((at = buf_.find("</event>", from_)) != std::string::npos) {
      size_t end = at + 8, begin = buf_.find("<event");
      if (!skip_ && begin < at) {
        event(buf_.substr(begin, end - begin));
      }
      skip_ = false;
      buf_.erase(0, end);
      from_ = 0;
    }
    from_ = buf_.size() > 7 ? buf_.size() - 7 : 0;
    if (buf_.size() > MOST) {
      skip_ = true;
      buf_.erase(0, from_);
      from_ = 0;
    }
  }
  void clear() {
    buf_.clear();
    from_ = 0;
    skip_ = false;
  }

 private:
  std::string buf_;
  size_t from_ = 0;
  bool skip_ = false;
};
}  // namespace nomad
