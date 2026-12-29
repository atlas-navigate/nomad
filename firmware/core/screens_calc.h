// The calculator. The arithmetic is in calc.h. Part of App (app.h).
#pragma once
namespace nomad {
inline void App::calcKey(char k) {
  auto isOp = [](char c) { return c == '+' || c == '-' || c == '*' || c == '/'; };
  auto digit = [](char c) { return c >= '0' && c <= '9'; };
  char last = sum_.empty() ? 0 : sum_.back();
  sumError_.clear();
  if (k == 'C') {
    sum_.clear();
    summed_ = false;
    return;
  }
  if (k == '<') {
    if (!sum_.empty()) {
      sum_.pop_back();
    }
    summed_ = false;
    return;
  }
  if (k == '=') {
    Dec out;
    if (sum_.empty() || summed_) {
      return;
    }
    if (const char *no = Calc::work(sum_, answer_, out)) {
      sumError_ = no;
      return;
    }
    sums_.insert(sums_.begin(), {sum_, answer_, out});
    if (sums_.size() > 20) {
      sums_.pop_back();
    }
    answer_ = out;
    sum_ = "A";
    summed_ = true;
    return;
  }
  if (k == '~') {                                       // changes the sign of the last number or bracket
    size_t i = sum_.size();
    while (i && sum_[i - 1] == '%') {
      i--;
    }
    if (i && sum_[i - 1] == ')') {
      int depth = 0;
      do {
        i--;
        depth += sum_[i] == ')' ? 1 : sum_[i] == '(' ? -1 : 0;
      } while (i && depth);
    } else if (i && sum_[i - 1] == 'A') {
      i--;
    } else {
      while (i && (digit(sum_[i - 1]) || sum_[i - 1] == '.')) {
        i--;
      }
    }
    bool sign = i && sum_[i - 1] == '-' && (i == 1 || isOp(sum_[i - 2]) || sum_[i - 2] == '(');
    if (sign) {
      sum_.erase(i - 1, 1);
    } else {
      sum_.insert(i, "-");
    }
    summed_ = false;
    return;
  }
  if (summed_ && (digit(k) || k == '.' || k == '(')) {  // a new sum
    sum_.clear();
    last = 0;
  }
  summed_ = false;
  if (sum_.size() >= 100) {
    sumError_ = "That is as long as a sum can be";
    return;
  }
  if (digit(k) || k == '.') {
    size_t i = sum_.size();
    int digits = 0;
    bool point = false;
    while (i && (digit(sum_[i - 1]) || sum_[i - 1] == '.')) {
      i--;
      digits += sum_[i] != '.';
      point |= sum_[i] == '.';
    }
    if ((k == '.' && point) || digits >= 15) {
      return;
    }
    if (k == '.' && !digits) {
      sum_ += '0';
    } else if (digit(k) && digits == 1 && !point && last == '0') {
      sum_.pop_back();                                  // no numbers like 05
    }
    sum_ += k;
  } else if (isOp(k)) {
    if (k == '-' && (!last || last == '(' || last == '*' || last == '/')) {
      sum_ += k;
      return;
    }
    while (!sum_.empty() && isOp(sum_.back())) {        // the last one pressed counts
      sum_.pop_back();
    }
    if (!sum_.empty() && sum_.back() != '(') {
      sum_ += k;
    }
  } else if (k == '(') {
    sum_ += k;
  } else if (last && last != '(' && !isOp(last)) {      // ) or %
    int open = 0;
    for (char c : sum_) {
      open += c == '(' ? 1 : c == ')' ? -1 : 0;
    }
    if (k == '%' || open > 0) {
      sum_ += k;
    }
  }
}

// One line of a sum. The fonts have no times and divide signs, so all four are drawn. Without g it only measures.
inline int App::calcLine(Gfx *g, int x, int y, const std::string &t, const Dec &a, const Font &f, Color c) {
  for (size_t i = 0; i < t.size(); i++) {
    char k = t[i], before = i ? t[i - 1] : 0;
    bool op = k == '*' || k == '/' || k == '+' || (k == '-' && before && before != '(' && before != '+' && before != '-' && before != '*' && before != '/');
    if (!op) {
      std::string s = k == 'A' ? Calc::show(a) : std::string(1, k);
      if (g) {
        g->text(x, y, s.c_str(), f, c);
      }
      x += Gfx::width(f, s.c_str());
      continue;
    }
    float r = f.size * .23f, w = std::max(2.f, f.size * .09f), cx = x + f.size * .5f, cy = y + f.ascent - f.size * .36f;
    if (g && k == '*') {
      g->line({cx - r * .8f, cy - r * .8f}, {cx + r * .8f, cy + r * .8f}, w, ACCENT);
      g->line({cx - r * .8f, cy + r * .8f}, {cx + r * .8f, cy - r * .8f}, w, ACCENT);
    } else if (g) {
      g->line({cx - r, cy}, {cx + r, cy}, w, ACCENT);
      if (k == '+') {
        g->line({cx, cy - r}, {cx, cy + r}, w, ACCENT);
      } else if (k == '/') {
        g->circle(cx, cy - r * .9f, w * .75f, ACCENT);
        g->circle(cx, cy + r * .9f, w * .75f, ACCENT);
      }
    }
    x += f.size;
  }
  return x;
}
// Several lines, against the right side. When it doesn't fit, the end stays in view.
inline void App::calcText(Gfx &g, int right, int y, int maxW, int lines, const std::string &t, const Dec &a, const Font &f, Color c) {
  std::vector<std::string> v(1);
  for (size_t i = 0; i < t.size();) {
    size_t e = i + 1;                                   // a number stays in one piece
    while (e < t.size() && (isdigit((unsigned char)t[e]) || t[e] == '.') && (isdigit((unsigned char)t[e - 1]) || t[e - 1] == '.')) {
      e++;
    }
    std::string piece = t.substr(i, e - i);
    if (!v.back().empty() && calcLine(nullptr, 0, 0, v.back() + piece, a, f, c) > maxW) {
      if (strchr("+-*/", piece[0])) {
        v.back() += piece;                              // the sign stays at the end of its line
        piece.clear();
      }
      v.push_back("");
    }
    v.back() += piece;
    i = e;
  }
  int from = std::max(0, int(v.size()) - lines);
  for (size_t i = from; i < v.size(); i++) {
    calcLine(&g, right - calcLine(nullptr, 0, 0, v[i], a, f, c), y, v[i], a, f, c);
    y += f.line;
  }
}
inline void App::drawCalc(Gfx &g) {
  header(g, "Calculator", true);
  if (!sums_.empty()) {
    g.textC(g.W - 60, 58, "History", F16, ACCENT);
    hit({g.W - 120, 40, 120, 56}, [this] { open(CALC_PAST); });
  }
  std::string big;
  Color color = TXT;
  if (summed_) {
    calcText(g, g.W - 24, 104, g.W - 48, 3, sums_[0].text, sums_[0].before, F28, DIM);
    big = Calc::show(answer_);
  } else {
    calcText(g, g.W - 24, 104, g.W - 48, 3, sum_, answer_, F28, TXT);
    Dec out;
    bool worth = sum_.find_first_of("+*/%(") != std::string::npos || sum_.find('-', 1) != std::string::npos;
    if (worth && !Calc::work(sum_, answer_, out)) {     // the answer so far
      big = Calc::show(out);
      color = DIM;
    } else if (sum_.empty()) {
      big = "0";
      color = DIM;
    }
  }
  if (!sumError_.empty()) {
    g.text(g.W - 24 - Gfx::width(F20, sumError_.c_str()), 238, sumError_.c_str(), F20, RED);
  } else if (!big.empty()) {
    const Font &f = Gfx::width(F44, big.c_str()) <= g.W - 48 ? F44 : F28;
    g.text(g.W - 24 - Gfx::width(f, big.c_str()), 280 - f.line, big.c_str(), f, color);
  }
  static const char *KEYS[] = {"C()<", "789/", "456*", "123-", "0.%+", "~==="};
  const int top = 300, h = (bar_ - top) / 6;
  for (int r = 0; r < 6; r++) {
    for (int c = 0; c < 4; c++) {
      char k = KEYS[r][c];
      if (k == '=' && c > 1) {
        continue;
      }
      int x = c * 120, w = k == '=' ? 360 : 120, y = top + r * h;
      bool op = strchr("/*-+", k), number = isdigit((unsigned char)k) || k == '.';
      if (k == '=') {
        g.round(x + 4, y + 3, w - 8, h - 6, 20, ACCENT);
      } else {
        card(g, x + 4, y + 3, w - 8, h - 6, 20);
        if (!number) {
          g.round(x + 4, y + 3, w - 8, h - 6, 20, 0xFFFFFF, 2);
        }
      }
      float cx = x + w / 2, cy = y + h / 2;
      if (op) {
        std::string s = std::string("1") + k;           // after a number, so that minus is drawn long
        int wide = calcLine(nullptr, 0, 0, s, answer_, F28, TXT), one = Gfx::width(F28, "1");
        g.setClip({x + 8, y + 3, w - 16, h - 6});
        Rect all = {int(cx) - (wide - one) / 2, y + 3, wide - one, h - 6};
        g.setClip(all);
        calcLine(&g, all.x - one, int(cy) - F28.line / 2, s, answer_, F28, TXT);
        g.noClip();
      } else if (k == '<') {
        icon(g, 9, cx, cy, TXT);
      } else if (k == '~') {
        g.textC(cx, cy - F20.line / 2, "+ / -", F20, TXT);
      } else {
        char b[2] = {k, 0};
        g.textC(cx, cy - F28.line / 2, b, F28, k == '=' ? INK : k == 'C' ? RED : TXT);
      }
      hit({x, y, w, h}, [this, k] { calcKey(k); });
    }
  }
}
inline void App::drawCalcPast(Gfx &g) {
  page(g, "History");
  for (size_t i = 0; i < sums_.size(); i++) {
    const Sum &s = sums_[i];
    card(g, 12, y_, g.W - 24, 78);
    calcText(g, g.W - 30, y_ + 12, g.W - 60, 1, s.text, s.before, F16, DIM);
    std::string v = Calc::show(s.answer);
    g.text(g.W - 30 - Gfx::width(F20, v.c_str()), y_ + 40, v.c_str(), F20, TXT);
    pageHit({12, y_, g.W - 24, 78}, [this, i] {         // goes on with this answer
      answer_ = sums_[i].answer;
      sum_ = "A";
      summed_ = false;
      back();
    });
    y_ += 86;
  }
  if (sums_.empty()) {
    note(g, "Nothing yet.");
  } else {
    bigButton(g, "Clear history", LINE, RED, [this] {
      sums_.clear();
      sum_.clear();
      sumError_.clear();
      summed_ = false;
      back();
    });
  }
  endPage(g);
}
}  // namespace nomad
