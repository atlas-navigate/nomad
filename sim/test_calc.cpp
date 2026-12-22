// The calculator's arithmetic: known answers, mistakes, and thousands of random sums against another method.
#include <cmath>
#include <random>
#include "../firmware/core/calc.h"
#include "check.h"
using namespace nomad;
static std::string calc(const std::string &t, Dec a = {}) {
  Dec r;
  const char *no = Calc::work(t, a, r);
  return no ? no : Calc::show(r);
}
static std::mt19937 rnd(7);
// A random sum as text, and its value worked out alongside by the C++ compiler's own numbers.
static std::string make(int depth, long double &v, int &level) {
  int kind = depth ? rnd() % 6 : 0;
  if (kind == 0) {
    int whole = rnd() % 1000, part = rnd() % 100;
    v = whole + part / 100.0L;
    level = 3;
    char b[16];
    snprintf(b, 16, "%d.%02d", whole, part);
    return b;
  }
  long double x, y;
  int lx, ly;
  std::string a = make(depth - 1, x, lx), b = make(depth - 1, y, ly);
  if (kind == 5) {
    v = -x;
    level = 3;
    return "-" + (lx < 3 || a[0] == '-' ? "(" + a + ")" : a);
  }
  int mine = kind <= 2 ? 1 : 2;
  if (kind == 4 && std::fabs(y) < 1e-6L) {
    kind = 3;
  }
  if (lx < mine) {
    a = "(" + a + ")";
  }
  if (ly <= mine) {
    b = "(" + b + ")";
  }
  level = mine;
  v = kind == 1 ? x + y : kind == 2 ? x - y : kind == 3 ? x * y : x / y;
  return a + "+-*/"[kind - 1] + b;
}
int main() {
  struct { const char *in, *out; } CASES[] = {
      {"0.1+0.2", "0.3"}, {"1/3*3", "1"}, {"2+3*4", "14"}, {"(2+3)*4", "20"}, {"10-4-3", "3"}, {"100/10/2", "5"}, {"-5+3", "-2"}, {"3*-2", "-6"}, {"5--3", "8"}, {"-(2+3)", "-5"},
      {"50%", "0.5"}, {"200+10%", "220"}, {"200-10%", "180"}, {"200*10%", "20"}, {"100+10%*2", "100.2"}, {"100+(10%)", "100.1"}, {"2(3+1)", "8"}, {"(1+1)(2+2)", "8"}, {"(2+3", "5"},
      {"1/0", "Can't divide by zero"}, {"5/(3-3)", "Can't divide by zero"}, {"0/5", "0"}, {"5+", "Not finished yet"}, {"5+)", "Something is missing"}, {"1)", "Check the parentheses"}, {"1.2.3", "Two decimal points in one number"},
      {"999999999999+1", "1,000,000,000,000"}, {"123456.789*1000", "123,456,789"}, {"2/3", "0.666666666667"}, {"1.10", "1.1"}, {".5+.5", "1"}, {"1-0.9", "0.1"}, {"4.35*100", "435"}, {"1.005*1000", "1,005"},
      {"999999999999999999*999999999999999999", "1e36"}, {"100000000000000000*10", "1e18"}, {"1/1000000000", "1e-9"}, {"0.1*0.1*0.1", "0.001"}, {"1000000-0.000001", "999,999.999999"}, {"0-0", "0"}, {"-0", "0"}, {"", "Nothing to work out"}};
  int wrong = 0;
  for (auto &c : CASES) {
    std::string got = calc(c.in);
    if (got != c.out) {
      printf("      %s gave %s, not %s\n", c.in, got.c_str(), c.out);
      wrong++;
    }
  }
  ok(!wrong, "known sums, percentages and mistakes");
  Dec third;
  Calc::work("1/3", {}, third);
  ok(calc("A*3", third) == "1", "going on from an answer keeps all its digits");
  ok(calc(std::string(60, '(') + "1") == "Too many parentheses", "60 parentheses are refused, not a crash");
  std::string big = "9";
  for (int i = 0; i < 12; i++) {
    big += "*999999999999";
  }
  ok(calc(big) == "That number is too large", "too large a number is said so");

  int off = 0;
  for (int i = 0; i < 200000; i++) {
    long double v;
    int level;
    std::string t = make(1 + rnd() % 4, v, level);
    Dec r;
    const char *no = Calc::work(t, {}, r);
    long double got = (r.neg ? -1 : 1) * (long double)r.m * powl(10, r.e);
    if (no || std::fabs(got - v) > 1e-9L * std::max(1.0L, std::fabs(v))) {
      if (off++ < 5) {
        printf("      %s = %.15Lg, got %.15Lg %s\n", t.c_str(), v, got, no ? no : "");
      }
    }
  }
  printf("      200000 random sums, %d wrong\n", off);
  ok(!off, "random sums");
  // Any mix of keys gives an answer or a reason.
  for (int i = 0; i < 300000; i++) {
    std::string t;
    for (int n = rnd() % 30; n-- > 0;) {
      t += "0123456789.+-*/%()A"[rnd() % 19];
    }
    calc(t, third);
  }
  ok(true, "random keys never crash");
  return bad != 0;
}
