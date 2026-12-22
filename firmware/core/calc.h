// The calculator's arithmetic. Decimal, 18 digits, so 0.1 + 0.2 is exactly 0.3. A real parser with normal precedence.
#pragma once
#include <cstdint>
#include <string>
#include <utility>
namespace nomad {
// m * 10^e, with m below 10^18.
struct Dec {
  bool neg = false;
  uint64_t m = 0;
  int e = 0;
};
class Calc {
 public:
  static constexpr uint64_t TOP = 1000000000000000000ull;                               // 10^18
  // Works out what was typed: digits . + - * / % ( ) and A, the last answer. Returns nullptr, or why not in plain words.
  static const char *work(const std::string &text, const Dec &answer, Dec &out) {
    Calc c(text, answer);
    if (text.empty()) {
      return "Nothing to work out";
    }
    out = c.sum(0);
    if (!c.wrong_ && c.at_ < text.size()) {
      c.wrong_ = "Check the parentheses";
    }
    return c.wrong_;
  }
  // 12 digits, with commas. Very large and very small numbers as 1.5e20.
  static std::string show(const Dec &v, bool commas = true) {
    Dec d = v;
    while (d.m >= 1000000000000ull) {
      drop(d, d.m >= 10000000000000ull ? 0 : 5);
    }
    d = tidy(d);
    if (!d.m) {
      return "0";
    }
    std::string s = std::to_string(d.m), o;
    int point = int(s.size()) + d.e;                    // where the decimal point goes in s
    if (point > 15 || point < -5) {
      o = s.substr(0, 1);
      if (s.size() > 1) {
        o += "." + s.substr(1);
      }
      return (d.neg ? "-" : "") + o + "e" + std::to_string(point - 1);
    }
    if (point <= 0) {
      return std::string(d.neg ? "-" : "") + "0." + std::string(-point, '0') + s;
    }
    if (int(s.size()) < point) {
      s += std::string(point - s.size(), '0');
    }
    for (int i = 0; i < point; i++) {
      if (commas && i && (point - i) % 3 == 0) {
        o += ',';
      }
      o += s[i];
    }
    if (int(s.size()) > point) {
      o += "." + s.substr(point);
    }
    return (d.neg ? "-" : "") + o;
  }

 private:
  Calc(const std::string &t, const Dec &a) : t_(t), answer_(a) {}
  const std::string &t_;
  Dec answer_;
  size_t at_ = 0;
  const char *wrong_ = nullptr;
  bool percent_ = false;                                // the last product was one plain percentage, such as the 10% in 200 + 10%

  char peek() const { return at_ < t_.size() ? t_[at_] : 0; }
  Dec fail(const char *why) {
    if (!wrong_) {
      wrong_ = why;
    }
    return {};
  }
  // Removes the last digit. `half` is what is added first: 5 rounds, 0 cuts.
  static void drop(Dec &d, int half) {
    d.m = (d.m + half) / 10;
    d.e++;
  }
  static Dec tidy(Dec d) {
    while (d.m && d.m % 10 == 0) {
      d.m /= 10;
      d.e++;
    }
    if (!d.m) {
      return {};
    }
    return d;
  }
  Dec checked(Dec d) {
    d = tidy(d);
    if (!d.m || d.e < -120) {
      return {};
    }
    if (d.e > 100) {
      return fail("That number is too large");
    }
    return d;
  }
  Dec add(Dec a, Dec b) {
    if (!a.m) {
      return b;
    }
    if (!b.m) {
      return a;
    }
    if (a.e < b.e) {
      std::swap(a, b);
    }
    while (a.e > b.e && a.m < TOP) {                    // b has the finer digits: bring a to them while it fits
      a.m *= 10;
      a.e--;
    }
    int gap = a.e - b.e;
    while (gap-- > 0) {
      drop(b, gap ? 0 : 5);
    }
    Dec r;
    r.e = a.e;
    if (a.neg == b.neg) {
      r.m = a.m + b.m;                                  // at most 1.1 * 10^19: fits
      r.neg = a.neg;
    } else {
      r.neg = a.m >= b.m ? a.neg : b.neg;
      r.m = a.m >= b.m ? a.m - b.m : b.m - a.m;
    }
    while (r.m >= TOP) {
      drop(r, r.m >= TOP * 10 ? 0 : 5);
    }
    return checked(r);
  }
  Dec multiply(const Dec &a, const Dec &b) {
    const uint64_t K = 1000000000;                      // two halves of nine digits each
    uint64_t ah = a.m / K, al = a.m % K, bh = b.m / K, bl = b.m % K;
    uint64_t low = al * bl, mid = ah * bl + al * bh + low / K, high = ah * bh + mid / K;
    uint64_t rest = mid % K * K + low % K;              // the product is high * 10^18 + rest
    Dec r;
    r.neg = a.neg != b.neg;
    r.e = a.e + b.e;
    int down = 0;
    while (high) {                                      // move digits of `high` in from the left
      uint64_t digit = high % 10;
      high /= 10;
      down++;
      rest = rest / 10 + (high || rest % 10 < 5 ? 0 : 1) + digit * (TOP / 10);
    }
    r.m = rest;
    r.e += down;
    while (r.m >= TOP) {
      drop(r, 5);
    }
    return checked(r);
  }
  Dec divide(const Dec &a, const Dec &b) {
    if (!b.m) {
      return fail("Can't divide by zero");
    }
    Dec r;
    r.neg = a.neg != b.neg;
    r.e = a.e - b.e;
    r.m = a.m / b.m;
    uint64_t left = a.m % b.m;
    while (left && r.m < TOP / 10) {                    // long division, one digit at a time
      left *= 10;
      r.m = r.m * 10 + left / b.m;
      left %= b.m;
      r.e--;
    }
    if (left >= b.m - left) {
      r.m++;
    }
    return checked(r);
  }

  Dec sum(int depth) {
    Dec v = product(depth);
    while (!wrong_ && (peek() == '+' || peek() == '-')) {
      bool minus = t_[at_++] == '-';
      Dec b = product(depth);
      if (percent_) {                                   // 200 + 10% is 220, as on other phones
        b = multiply(v, b);
      }
      b.neg = b.neg != minus;
      v = add(v, b);
    }
    percent_ = false;
    return v;
  }
  Dec product(int depth) {
    Dec v = factor(depth);
    bool one = percent_;
    while (!wrong_) {
      char c = peek();
      bool next = c == '(' || c == '.' || c == 'A' || (c >= '0' && c <= '9');           // 2(3+1) multiplies
      if (c != '*' && c != '/' && !next) {
        break;
      }
      at_ += !next;
      Dec b = factor(depth);
      v = c == '/' ? divide(v, b) : multiply(v, b);
      one = false;
    }
    percent_ = one;
    return v;
  }
  Dec factor(int depth) {
    percent_ = false;
    bool minus = false;
    while (peek() == '-') {
      minus = !minus;
      at_++;
    }
    Dec v;
    if (peek() == '(') {
      if (depth >= 20) {
        return fail("Too many parentheses");
      }
      at_++;
      v = sum(depth + 1);
      if (peek() == ')') {
        at_++;
      } else if (at_ < t_.size()) {
        return fail("Check the parentheses");
      }                                                 // the last ones may be left open
    } else if (peek() == 'A') {
      at_++;
      v = answer_;
    } else {
      v = number();
    }
    bool percent = false;
    while (peek() == '%') {
      at_++;
      if (v.m) {
        v.e -= 2;
      }
      percent = true;
    }
    v.neg = v.m && v.neg != minus;
    percent_ = percent;
    return v;
  }
  Dec number() {
    Dec v;
    int digits = 0;
    bool point = false;
    for (; at_ < t_.size(); at_++) {
      char c = t_[at_];
      if (c == '.') {
        if (point) {
          return fail("Two decimal points in one number");
        }
        point = true;
      } else if (c >= '0' && c <= '9') {
        digits++;
        if (v.m < TOP / 10) {
          v.m = v.m * 10 + (c - '0');
          v.e -= point;
        } else {
          v.e += !point;
        }
      } else {
        break;
      }
    }
    if (!digits) {
      return fail(at_ >= t_.size() ? "Not finished yet" : "Something is missing");
    }
    return checked(v);
  }
};
}  // namespace nomad
