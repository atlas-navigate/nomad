// housec - turns house numbers into NOMAD's HOUSES file.
//   housec out.nmh "TIGER/Line 2026" county.zip [county.zip ...]         the Census Bureau's address ranges (ADDRFEAT), one zip for each county
//   unzip -p nad.zip 'TXT/*' | housec out.nmh "..." - county.zip ...     and the points of the National Address Database, as text
// The format, and how the phone reads it: firmware/core/houses.h
#include <zlib.h>
#include <atomic>
#include <cmath>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <tuple>
#include "../firmware/core/houses.h"
#include "big.h"
using namespace nomad;
using std::string;
using std::vector;

static Big<HouseBlock> blocks(DISK);
static std::atomic<uint64_t> sides{0}, oddNumbers{0}, noName{0};  // sides of a street with numbers; those that are not plain numbers; those without a street

// ---------------------------------------------------------------- the files. They come from the internet, so every length is checked.
template <class T> static T at(const string &d, size_t off) {
  if (off > d.size() || d.size() - off < sizeof(T)) {
    throw std::runtime_error("the file is cut off");
  }
  T t;
  memcpy(&t, d.data() + off, sizeof t);
  return t;
}
static uint32_t bigEndian(const string &d, size_t off) { return __builtin_bswap32(at<uint32_t>(d, off)); }
static string slice(const string &d, size_t off, size_t n) {
  if (off > d.size() || d.size() - off < n) {
    throw std::runtime_error("the file is cut off");
  }
  return d.substr(off, n);
}
[[maybe_unused]] static string wholeFile(const string &path) {
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) {
    throw std::runtime_error("it does not open");
  }
  string d;
  char some[65536];
  for (size_t n; (n = fread(some, 1, sizeof some, f)) > 0;) {
    d.append(some, n);
  }
  fclose(f);
  return d;
}
// The one file in a zip whose name ends like this, with its checksum checked.
static string unzip(const string &z, const string &ending) {
  size_t end = z.size() < 22 ? string::npos : z.rfind("PK\5\6");
  if (end == string::npos) {
    throw std::runtime_error("not a zip file, or only part of one");
  }
  size_t dir = at<uint32_t>(z, end + 16);
  for (int left = at<uint16_t>(z, end + 10); left; left--) {
    if (at<uint32_t>(z, dir) != 0x02014b50) {
      break;
    }
    const uint32_t method = at<uint16_t>(z, dir + 10), crc = at<uint32_t>(z, dir + 16), packed = at<uint32_t>(z, dir + 20), size = at<uint32_t>(z, dir + 24);
    const uint32_t nameLen = at<uint16_t>(z, dir + 28), skip = at<uint16_t>(z, dir + 30) + at<uint16_t>(z, dir + 32), local = at<uint32_t>(z, dir + 42);
    const string name = slice(z, dir + 46, nameLen);
    dir += 46 + nameLen + skip;
    if (name.size() < ending.size() || name.compare(name.size() - ending.size(), string::npos, ending)) {
      continue;
    }
    const string in = slice(z, size_t(local) + 30 + at<uint16_t>(z, size_t(local) + 26) + at<uint16_t>(z, size_t(local) + 28), packed);
    if (size > (1u << 30)) {
      throw std::runtime_error(name + " is too large");
    }
    string out(size, '\0');
    if (method == 0 && packed == size) {
      out = in;
    } else {
      z_stream s{};
      s.next_in = (Bytef *)in.data();
      s.avail_in = in.size();
      s.next_out = (Bytef *)&out[0];
      s.avail_out = size;
      if (method != 8 || inflateInit2(&s, -15) != Z_OK) {
        throw std::runtime_error(name + " does not unpack");
      }
      const int done = inflate(&s, Z_FINISH);
      inflateEnd(&s);
      if (done != Z_STREAM_END || s.total_out != size) {
        throw std::runtime_error(name + " does not unpack");
      }
    }
    if (crc32(0, (const Bytef *)out.data(), out.size()) != crc) {
      throw std::runtime_error(name + " is damaged");
    }
    return out;
  }
  throw std::runtime_error("no " + ending + " in it");
}

// ---------------------------------------------------------------- names
// The Census shortens more words than people do. These are written out first, then streetHash does the common ones.
static const std::map<string, string> &censusWords() {
  static const std::map<string, string> W = {
      {"aly", "alley"}, {"anx", "annex"}, {"arc", "arcade"}, {"bch", "beach"}, {"bg", "burg"}, {"blf", "bluff"}, {"blfs", "bluffs"}, {"bnd", "bend"}, {"br", "branch"}, {"brg", "bridge"}, {"brk", "brook"}, {"brks", "brooks"},
      {"btm", "bottom"}, {"byp", "bypass"}, {"byu", "bayou"}, {"clb", "club"}, {"clf", "cliff"}, {"clfs", "cliffs"}, {"cmn", "common"}, {"cmns", "commons"}, {"cor", "corner"}, {"cors", "corners"}, {"cp", "camp"}, {"cpe", "cape"},
      {"cres", "crescent"}, {"crk", "creek"}, {"crse", "course"}, {"crst", "crest"}, {"cswy", "causeway"}, {"ctr", "center"}, {"ctrs", "centers"}, {"cts", "courts"}, {"curv", "curve"}, {"cv", "cove"}, {"cvs", "coves"},
      {"cyn", "canyon"}, {"dl", "dale"}, {"dm", "dam"}, {"dv", "divide"}, {"drs", "drives"}, {"est", "estate"}, {"ests", "estates"}, {"ext", "extension"}, {"exd", "extended"}, {"fld", "field"}, {"flds", "fields"}, {"fls", "falls"},
      {"flt", "flat"}, {"flts", "flats"}, {"frd", "ford"}, {"frg", "forge"}, {"frk", "fork"}, {"frks", "forks"}, {"frst", "forest"}, {"fry", "ferry"}, {"gdn", "garden"}, {"gdns", "gardens"}, {"gln", "glen"}, {"grn", "green"},
      {"grv", "grove"}, {"gtwy", "gateway"}, {"hbr", "harbor"}, {"hl", "hill"}, {"hls", "hills"}, {"holw", "hollow"}, {"hts", "heights"}, {"hvn", "haven"}, {"inlt", "inlet"}, {"is", "island"}, {"iss", "islands"}, {"jct", "junction"},
      {"knl", "knoll"}, {"knls", "knolls"}, {"ky", "key"}, {"lck", "lock"}, {"ldg", "lodge"}, {"lgt", "light"}, {"lk", "lake"}, {"lks", "lakes"}, {"lndg", "landing"}, {"mdw", "meadow"}, {"mdws", "meadows"}, {"ml", "mill"},
      {"mls", "mills"}, {"mnr", "manor"}, {"mnrs", "manors"}, {"msn", "mission"}, {"mtn", "mountain"}, {"mtwy", "motorway"}, {"nck", "neck"}, {"opas", "overpass"}, {"orch", "orchard"}, {"pne", "pine"}, {"pnes", "pines"},
      {"pln", "plain"}, {"plns", "plains"}, {"plz", "plaza"}, {"prt", "port"}, {"pr", "prairie"}, {"psge", "passage"}, {"pt", "point"}, {"pts", "points"}, {"radl", "radial"}, {"rdg", "ridge"}, {"rdgs", "ridges"}, {"rds", "roads"},
      {"riv", "river"}, {"rnch", "ranch"}, {"rst", "rest"}, {"rte", "route"}, {"shl", "shoal"}, {"shr", "shore"}, {"shrs", "shores"}, {"skwy", "skyway"}, {"smt", "summit"}, {"spg", "spring"}, {"spgs", "springs"}, {"sta", "station"},
      {"stra", "stravenue"}, {"strm", "stream"}, {"sts", "streets"}, {"tpke", "turnpike"}, {"trak", "track"}, {"trce", "trace"}, {"trfy", "trafficway"}, {"trwy", "throughway"}, {"tunl", "tunnel"}, {"un", "union"}, {"upas", "underpass"},
      {"via", "viaduct"}, {"vis", "vista"}, {"vl", "ville"}, {"vlg", "village"}, {"vly", "valley"}, {"vw", "view"}, {"vws", "views"}, {"wls", "wells"}, {"xing", "crossing"}, {"xrd", "crossroad"}};
  return W;
}
static uint32_t censusHash(const string &name) {
  Words w = placeWords(name.c_str());
  for (size_t i = 0; i < w.size(); i++) {
    if (i == 0 && w.size() > 1 && w[0] == "co") {
      w[0] = "county";                                  // "Co Rd 5"
    } else if (i == 0 && w.size() > 2 && w[0] == "twp") {
      w[0] = "township";
    } else if (i) {
      auto it = censusWords().find(w[i]);
      if (it != censusWords().end()) {
        w[i] = it->second;
      }
    }
  }
  return streetHash(w);
}

// ---------------------------------------------------------------- blocks
struct Spot { double lat, lon; };                       // 1e-6 degrees
static double meters(Spot a, Spot b) { return hypot(b.lat - a.lat, (b.lon - a.lon) * cos(a.lat * 1e-6 * M_PI / 180)) * 0.1113195; }

// The points of a line that matter: without the others it is nowhere more than `off` meters away.
static void keepBends(const vector<Spot> &p, size_t a, size_t b, double off, vector<size_t> &keep) {
  double most = off;
  size_t bend = 0;
  const double squeeze = cos(p[a].lat * 1e-6 * M_PI / 180), dy = p[b].lat - p[a].lat, dx = (p[b].lon - p[a].lon) * squeeze, len2 = dx * dx + dy * dy;
  for (size_t i = a + 1; i < b; i++) {
    const double y = p[i].lat - p[a].lat, x = (p[i].lon - p[a].lon) * squeeze, t = len2 > 0 ? std::clamp((x * dx + y * dy) / len2, 0.0, 1.0) : 0;
    const double d = hypot(x - t * dx, y - t * dy) * 0.1113195;
    if (d > most) {
      most = d;
      bend = i;
    }
  }
  if (bend) {
    keepBends(p, a, bend, off, keep);
    keepBends(p, bend, b, off, keep);
  } else {
    keep.push_back(b);
  }
}
// The numbers from..to along a line, as straight pieces. They stay a little away from the corners, so that the way to the first
// house of a block ends in its own street and not in the side street.
static void addSide(vector<HouseBlock> &out, uint32_t street, const vector<Spot> &line, uint32_t from, uint32_t to, bool both) {
  vector<size_t> keep{0};
  keepBends(line, 0, line.size() - 1, 12, keep);
  vector<double> way{0};
  for (size_t i = 1; i < keep.size(); i++) {
    way.push_back(way.back() + meters(line[keep[i - 1]], line[keep[i]]));
  }
  const double len = way.back(), corner = std::min(15.0, len * .2), used = len - 2 * corner;
  const int step = both || from % 2 != to % 2 ? 1 : 2;
  const int64_t houses = std::abs(int64_t(to) - from) / step, sign = to >= from ? step : -step;
  int64_t next = 0;                                     // the first house that has no piece yet
  auto spot = [&](double d, size_t i) {
    const Spot a = line[keep[i - 1]], b = line[keep[i]];
    const double t = way[i] > way[i - 1] ? (d - way[i - 1]) / (way[i] - way[i - 1]) : 0;
    return Spot{a.lat + t * (b.lat - a.lat), a.lon + t * (b.lon - a.lon)};
  };
  auto place = [&](int64_t k) { return corner + (houses ? used * k / houses : used / 2); };
  for (size_t i = 1; i < keep.size() && next <= houses; i++) {
    int64_t last = houses;
    if (i + 1 < keep.size()) {
      last = houses ? std::min<int64_t>(houses, int64_t(floor((way[i] - corner) / std::max(used, .001) * houses))) : (place(0) <= way[i] ? 0 : -1);
    }
    while (next <= last) {
      const Spot a = spot(place(next), i);
      int64_t end = last;
      Spot b = spot(place(end), i);
      while (end > next && (fabs(b.lat - a.lat) > 320000 || fabs(b.lon - a.lon) > 320000)) {
        end = next + (end - next) / 2;                  // more than dlat and dlon can hold
        b = spot(place(end), i);
      }
      HouseBlock h{street, int32_t(lround(a.lat)), int32_t(lround(a.lon)), int16_t(lround((b.lat - a.lat) / 10)), int16_t(lround((b.lon - a.lon) / 10)), uint32_t(from + sign * next), uint32_t(from + sign * end)};
      if (step == 1) {
        h.from |= HouseBlock::BOTH;
      }
      out.push_back(h);
      next = end + 1;
    }
  }
}
// "101", and "31-10" as Queens writes it: that is 3110. Not "N64W123".
static bool plainNumber(const string &s, uint32_t &n) {
  const size_t dash = s.find('-');
  string digits = s;
  if (dash != string::npos) {
    if (s.size() - dash != 3) {
      return false;
    }
    digits.erase(dash, 1);
  }
  if (!allDigits(digits) || digits.size() > 9) {
    return false;
  }
  n = strtoul(digits.c_str(), nullptr, 10);
  return true;
}
static void addCounty(const string &dbf, const string &shp) {
  vector<HouseBlock> mine;
  const uint32_t rows = at<uint32_t>(dbf, 4), head = at<uint16_t>(dbf, 8), rowLen = at<uint16_t>(dbf, 10);
  std::map<string, std::pair<uint32_t, uint32_t>> field;
  uint32_t in = 1;
  for (size_t o = 32; at<char>(dbf, o) != 13; o += 32) {
    const uint8_t n = at<uint8_t>(dbf, o + 16);
    field[slice(dbf, o, 11).c_str()] = {in, n};
    in += n;
  }
  for (const char *name : {"FULLNAME", "LFROMHN", "LTOHN", "RFROMHN", "RTOHN", "PARITYL", "PARITYR"}) {
    if (!field.count(name)) {
      throw std::runtime_error(string("no column ") + name);
    }
  }
  size_t shape = 100;
  for (uint32_t r = 0; r < rows; r++) {
    const size_t row = head + size_t(r) * rowLen;
    auto text = [&](const char *name) {
      const auto &f = field[name];
      string s = slice(dbf, row + f.first, f.second);
      while (!s.empty() && (s.back() == ' ' || !s.back())) {
        s.pop_back();
      }
      return s;
    };
    const size_t body = shape + 8, bytes = size_t(bigEndian(shp, shape + 4)) * 2;
    shape = body + bytes;
    if (at<int32_t>(shp, body) != 3) {
      continue;                                         // no line
    }
    const uint32_t parts = at<uint32_t>(shp, body + 36), points = at<uint32_t>(shp, body + 40);
    if (points < 2 || parts != 1 || points > bytes / 16) {
      continue;
    }
    vector<Spot> line(points);
    for (uint32_t i = 0; i < points; i++) {
      const size_t o = body + 48 + size_t(i) * 16;
      line[i] = {at<double>(shp, o + 8) * 1e6, at<double>(shp, o) * 1e6};
      if (!(fabs(line[i].lat) <= 90e6 && fabs(line[i].lon) <= 180e6)) {
        throw std::runtime_error("a point is not on the earth");
      }
    }
    const string name = text("FULLNAME");
    for (const char side : {'L', 'R'}) {
      const string from = text(side == 'L' ? "LFROMHN" : "RFROMHN"), to = text(side == 'L' ? "LTOHN" : "RTOHN");
      if (from.empty() || to.empty()) {
        continue;
      }
      uint32_t a, b;
      sides++;
      if (name.empty()) {
        noName++;
      } else if (!plainNumber(from, a) || !plainNumber(to, b)) {
        oddNumbers++;
      } else {
        addSide(mine, censusHash(name), line, a, b, text(side == 'L' ? "PARITYL" : "PARITYR") == "B");
      }
    }
  }
  static std::mutex one;
  std::lock_guard<std::mutex> lock(one);
  blocks.append(mine.data(), mine.size());
}

// ---------------------------------------------------------------- the National Address Database: one line of text for each address
static Big<HouseBlock> houses(DISK);
static uint64_t points = 0, unusable = 0;
// Splits a line of CSV in place: "a ""b"", c" is one cell. 42 GB of text go through here, so nothing is copied.
static void cells(char *line, vector<const char *> &c) {
  c.clear();
  c.push_back(line);
  char *to = line;
  bool quoted = false;
  for (const char *p = line; *p && *p != '\n' && *p != '\r'; p++) {
    if (*p == '"') {
      if (quoted && p[1] == '"') {
        *to++ = *p++;
      } else {
        quoted = !quoted;
      }
    } else if (*p == ',' && !quoted) {
      *to++ = 0;
      c.push_back(to);
    } else {
      *to++ = *p;
    }
  }
  *to = 0;
}
static void addPoints(FILE *in) {
  char *buf = nullptr;
  size_t room = 0;
  ssize_t n = getline(&buf, &room, in);
  if (n <= 0) {
    throw std::runtime_error("no address points");
  }
  vector<const char *> c;
  cells(buf + (strncmp(buf, "\xEF\xBB\xBF", 3) ? 0 : 3), c);
  const vector<string> names(c.begin(), c.end());
  auto column = [&](const char *name) {
    const size_t i = std::find(names.begin(), names.end(), name) - names.begin();
    if (i == names.size()) {
      throw std::runtime_error(string("the address points have no column ") + name);
    }
    return i;
  };
  const size_t number = column("Add_Number"), street = column("StNam_Full"), lon = column("Longitude"), lat = column("Latitude");
  string last;                                          // neighbours in the file are neighbours in the street
  uint32_t lastHash = 0;
  while (getline(&buf, &room, in) > 0) {
    cells(buf, c);
    const bool whole = c.size() == names.size();
    const double y = whole ? atof(c[lat]) : 0, x = whole ? atof(c[lon]) : 0;
    uint32_t k = 0;
    if (!(y > 24 && y < 50 && x > -126 && x < -66) || !*c[street] || !plainNumber(c[number], k) || !k) {
      unusable++;                                       // also Alaska, Hawaii and the territories
      continue;
    }
    if (last != c[street]) {
      last = c[street];
      lastHash = censusHash(last);
    }
    points++;
    houses.push_back({lastHash, int32_t(lround(y * 1e6)), int32_t(lround(x * 1e6)), 0, 0, k, k});
  }
  free(buf);
  if (ferror(in)) {
    throw std::runtime_error("the address points could not be read");
  }
  // Flats in one house have the same number. One point is enough.
  std::sort(houses.begin(), houses.end(), [](const HouseBlock &a, const HouseBlock &b) { return std::tie(a.street, a.from, a.lat, a.lon) < std::tie(b.street, b.from, b.lat, b.lon); });
  size_t kept = 0;
  for (size_t i = 0; i < houses.size(); i++) {
    const HouseBlock &b = houses[i];
    bool same = false;
    for (size_t j = kept; j-- > 0 && houses[j].street == b.street && houses[j].from == b.from && b.lat - houses[j].lat < 1000;) {
      same |= abs(houses[j].lon - b.lon) < 1000;        // within about 100 m
    }
    if (!same) {
      houses[kept++] = b;
    }
  }
  houses.resize(kept);
  fprintf(stderr, "%llu address points, %zu different houses. %llu lines are not usable\n", (unsigned long long)points, kept, (unsigned long long)unusable);
}

static void writeHouses(const string &path, const string &source) {
  blocks.append(houses.data(), houses.size());
  houses.release();
  std::sort(blocks.begin(), blocks.end(), [](const HouseBlock &a, const HouseBlock &b) { return a.street != b.street ? a.street < b.street : std::tie(a.lat, a.lon, a.from, a.to, a.dlat, a.dlon) < std::tie(b.lat, b.lon, b.from, b.to, b.dlat, b.dlon); });
  if (blocks.size() > 0xFFFFFFFFu) {
    throw std::runtime_error("too many blocks");
  }
  vector<uint32_t> first(HOUSE_BUCKETS + 1);
  for (const HouseBlock &b : blocks) {
    first[(b.street >> 16) + 1]++;
  }
  for (size_t i = 1; i < first.size(); i++) {
    first[i] += first[i - 1];
  }
  HousesHeader H{};
  H.magic = HOUSES_MAGIC;
  H.version = 1;
  H.first = {PAGE, first.size()};
  H.blocks = {PAGE + (first.size() * 4 + PAGE - 1) / PAGE * PAGE, blocks.size()};
  snprintf(H.source, sizeof H.source, "%s", source.c_str());
  FILE *f = fopen(path.c_str(), "wb");
  if (!f) {
    throw std::runtime_error("cannot write " + path);
  }
  bool good = fwrite(&H, sizeof H, 1, f) == 1;
  good = good && !fseeko(f, off_t(H.first.off), SEEK_SET) && fwrite(first.data(), 4, first.size(), f) == first.size();
  good = good && !fseeko(f, off_t(H.blocks.off), SEEK_SET) && fwrite(blocks.begin(), sizeof(HouseBlock), blocks.size(), f) == blocks.size();
  if (fclose(f) || !good) {
    throw std::runtime_error("the disk is full");
  }
}

#ifndef HOUSEC_NO_MAIN
int main(int argc, char **argv) {
  if (argc < 4) {
    fprintf(stderr, "usage: housec out.nmh \"source\" county.zip [county.zip ...]\n");
    return 2;
  }
  const string out = argv[1];
  const size_t slash = out.rfind('/');
  bigDir = slash == string::npos ? "." : out.substr(0, slash + 1);
  const bool withPoints = !strcmp(argv[3], "-");
  const int first = withPoints ? 4 : 3, counties = argc - first;
  std::atomic<int> next{first}, failed{0};
  auto work = [&] {
    for (int i; (i = next++) < argc && !failed;) {
      try {
        const string z = wholeFile(argv[i]);
        addCounty(unzip(z, ".dbf"), unzip(z, ".shp"));
      } catch (std::exception &e) {
        fprintf(stderr, "error: %s: %s\n", argv[i], e.what());
        failed = 1;
      }
    }
  };
  censusWords();
  vector<std::thread> workers;
  for (unsigned k = std::clamp(std::thread::hardware_concurrency(), 2u, 9u) - 1; k; k--) {
    workers.emplace_back(work);
  }
  if (withPoints) {
    try {
      addPoints(stdin);
    } catch (std::exception &e) {
      fprintf(stderr, "error: %s\n", e.what());
      failed = 1;
    }
  }
  for (auto &w : workers) {
    w.join();
  }
  if (failed) {
    return 1;
  }
  try {
    writeHouses(out, argv[2]);
  } catch (std::exception &e) {
    fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }
  fprintf(stderr, "wrote %s: %zu blocks, %.1f MB, from %d counties. %llu sides of streets have numbers; %llu of them are not plain numbers and %llu have no street name\n", out.c_str(), blocks.size(), blocks.size() * sizeof(HouseBlock) / 1e6, counties,
          (unsigned long long)sides.load(), (unsigned long long)oddNumbers.load(), (unsigned long long)noName.load());
  return 0;
}
#endif
