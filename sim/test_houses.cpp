// House numbers from the two sources to the search: the Census files, the address database, the card file, and what people type.
#define HOUSEC_NO_MAIN
#include "../card-tools/housec.cpp"
#include "check.h"

// A county as the Census writes it: one record for each piece of a street.
struct Piece {
  const char *name, *lfrom, *lto, *rfrom, *rto, *parity;
  std::vector<Spot> line;                               // in degrees
};
template <class T> static void put(string &s, T v) { s.append((const char *)&v, sizeof v); }
static void county(const std::vector<Piece> &all, string &dbf, string &shp) {
  const std::pair<const char *, int> COLUMNS[] = {{"FULLNAME", 40}, {"LFROMHN", 12}, {"LTOHN", 12}, {"RFROMHN", 12}, {"RTOHN", 12}, {"PARITYL", 1}, {"PARITYR", 1}};
  int row = 1;
  for (auto &c : COLUMNS) {
    row += c.second;
  }
  dbf.assign(4, '\3');
  put<uint32_t>(dbf, all.size());
  put<uint16_t>(dbf, 32 + 32 * std::size(COLUMNS) + 1);
  put<uint16_t>(dbf, row);
  dbf.resize(32);
  for (auto &c : COLUMNS) {
    string f = c.first;
    f.resize(16);
    f += char(c.second);
    f.resize(32);
    dbf += f;
  }
  dbf += '\r';
  shp.assign(100, '\0');
  for (auto &p : all) {
    dbf += ' ';
    const char *cell[] = {p.name, p.lfrom, p.lto, p.rfrom, p.rto, p.parity, p.parity};
    for (size_t i = 0; i < std::size(COLUMNS); i++) {
      string s = cell[i];
      s.resize(COLUMNS[i].second, ' ');
      dbf += s;
    }
    string body;
    put<int32_t>(body, 3);
    body.resize(36);
    put<uint32_t>(body, 1);
    put<uint32_t>(body, p.line.size());
    put<uint32_t>(body, 0);
    for (auto &q : p.line) {
      put<double>(body, q.lon);
      put<double>(body, q.lat);
    }
    put<uint32_t>(shp, 0);
    put<uint32_t>(shp, __builtin_bswap32(body.size() / 2));
    shp += body;
  }
}
static bool broken(const std::function<void()> &f) {
  try {
    f();
  } catch (std::exception &) {
    return true;
  }
  return false;
}

int main() {
  // ---- what people type
  auto taken = [](const char *text, uint32_t number, const char *rest) {
    Words w = placeWords(text);
    const uint32_t n = takeHouseNumber(text, w);
    ok(n == number && joined(w) == rest, text);
  };
  taken("123 main st", 123, "main st");
  taken("  123b Main St", 123, "main st");
  taken("31-10 47th ave", 3110, "47th ave");
  taken("31 10 47th ave", 31, "10 47th ave");
  taken("main st", 0, "main st");
  taken("5th ave", 0, "5th ave");
  taken("123", 0, "123");
  taken("99999999999 main st", 0, "99999999999 main st");
  auto same = [](const char *a, const char *b) { ok(censusHash(a) == streetHash(placeWords(b)), b); };
  same("Wisconsin Ave NW", "Wisconsin Avenue Northwest");
  same("E St SE", "E Street Southeast");
  same("St Johns Rd", "Saint John's Road");
  same("Co Rd 5", "County Road 5");
  same("Dexter Crse", "Dexter Course");
  same("SOUTH WASHINGTON Street", "South Washington Street");
  ok(censusHash("E Main St") != censusHash("W Main St"), "East and West Main Street are two streets");
  same("US Hwy 191", "US 191");
  same("US Hwy 191", "U.S. Route 191");
  same("State Rte 20 Spur", "GA 20 Spur");
  same("State Hwy 20", "Highway 20");
  same("NC Hwy 54", "NC-54");
  same("Co Rd 11", "County Route 11");
  same("Co Rd 11", "CR 11");
  same("S State Rte 121", "South State Road 121");
  ok(censusHash("Co Rd 7") != streetHash(placeWords("CO 7")), "a county road is not a road of Colorado");
  ok(censusHash("US Hwy 20") != censusHash("State Hwy 20"), "US 20 is not State Route 20");
  for (const char *name : {"38th Street", "Forest Road 12", "NE 5th Street", "Road 7", "Main Street", "7", "Highway", ""}) {
    ok(plainRoad(placeWords(name)) == placeWords(name), name);
  }
  auto sides = [](const char *map, const char *list) {
    bool there = false;
    for (auto &w : otherSides(placeWords(map))) {
      there |= streetHash(w) == censusHash(list);
    }
    ok(there, map);
  };
  sides("East 38th Street South", "E 38th St");
  sides("West Overland Road", "Overland Rd");
  sides("Main Street", "N Main St");
  sides("Highway 16 North", "N State Hwy 16");

  // ---- the Census: a block north of 40, -100, one with a corner, numbers that go down, both kinds on one side, and names that are no numbers
  string dbf, shp;
  county({{"Main St", "100", "198", "101", "199", "", {{40, -100}, {40.002, -100}}},
          {"Main St", "200", "298", "", "", "", {{40.002, -100}, {40.004, -100}, {40.004, -99.997}}},
          {"Down Rd", "98", "2", "", "", "", {{40, -100}, {40.002, -100}}},
          {"Mixed Ln", "1", "20", "", "", "B", {{40, -100}, {40.002, -100}}},
          {"Grid Rd", "N64W100", "N64W198", "", "", "", {{40, -100}, {40.002, -100}}},
          {"47th Ave", "31-00", "31-98", "", "", "", {{40, -100}, {40.002, -100}}},
          {"Main St", "100", "198", "", "", "", {{41, -100}, {41.002, -100}}},
          {"Long Rd", "0", "99998", "", "", "", {{40, -100}, {40, -99}}}}, dbf, shp);
  // ---- the address database. 150 Main Street is at a place of its own, and 7 New Lane is in no other list
  FILE *nad = tmpfile();
  fputs("\xEF\xBB\xBFOID_,Add_Number,StNam_Full,Note,Longitude,Latitude\r\n"
        "1,150,MAIN Street,\"flat 1, \"\"left\"\"\",-100.0010,40.0011\r\n"
        "2,150,MAIN Street,flat 2,-100.0011,40.0011\r\n"
        "3,7,New Lane,,-100.0100,40.0100\r\n"
        "4,8,New Lane,,,\r\n"
        "5,9,New Lane,,-150.0,61.0\r\n"
        "6,,New Lane,,-100.0,40.0\r\n"
        "7,10,New", nad);
  rewind(nad);
  addPoints(nad);
  fclose(nad);
  ok(points == 3 && houses.size() == 2 && unusable == 4, "three usable lines, two houses");
  addCounty(dbf, shp);
  ok(oddNumbers == 1, "one side has no plain numbers");
  const string path = "/tmp/nomad-test-houses-" + std::to_string(getpid());
  writeHouses(path, "test");
  FILE *f = fopen(path.c_str(), "rb");
  remove(path.c_str());
  Houses h;
  ok(h.open([f](uint64_t o, void *d, size_t n) { memset(d, 0, n); return !fseeko(f, off_t(o), SEEK_SET) && fread(d, 1, n, f) > 0; }, 8), "the file opens");

  // ---- where the numbers are
  auto where = [&](const char *street, uint32_t n, double lat, double lon, double wantLat, double wantLon, double within) {
    int32_t y = 0, x = 0;
    const bool found = h.find(streetHash(placeWords(street)), n, int32_t(lround(lat * 1e6)), int32_t(lround(lon * 1e6)), y, x);
    const double off = meters({double(y), double(x)}, {wantLat * 1e6, wantLon * 1e6});
    char text[120];
    snprintf(text, sizeof text, within ? "%u %s: %.0f m off" : "%u %s is not there", n, street, found ? off : -1.);
    ok(within ? found && off <= within : !found, text);
  };
  where("main street", 100, 40, -100, 40.00013, -100, 3);                                // 15 m from the corner
  where("main street", 198, 40, -100, 40.00187, -100, 3);
  where("main street", 149, 40, -100, 40.001, -100, 5);
  where("main street", 150, 40, -100, 40.0011, -100.0010, 10);                           // the real place, of one of the flats, not the line
  where("main street", 200, 40, -100, 40.00213, -100, 3);
  where("main street", 298, 40, -100, 40.004, -99.99715, 5);                             // around the corner
  where("main street", 150, 41, -100, 41.00104, -100, 5);                                // the other town
  where("main street", 201, 40, -100, 0, 0, 0);                                          // no odd numbers there
  where("main street", 300, 40, -100, 0, 0, 0);
  where("main street", 100, 42, -100, 0, 0, 0);                                          // too far away
  where("down road", 98, 40, -100, 40.00013, -100, 3);
  where("down road", 2, 40, -100, 40.00187, -100, 3);
  where("mixed lane", 7, 40, -100, 40.00068, -100, 12);
  where("mixed lane", 8, 40, -100, 40.00076, -100, 12);
  where("47th avenue", 3150, 40, -100, 40.001, -100, 5);
  where("new lane", 7, 40, -100, 40.01, -100.01, 1);
  where("new lane", 10, 40, -100, 0, 0, 0);
  where("long road", 50000, 40, -99.5, 40, -99.5, 30);
  where("no such road", 1, 40, -100, 0, 0, 0);

  // ---- damaged files are refused, wherever they end
  int refused = 0;
  const size_t sizes[] = {0, 9, 33, 90, 260, dbf.size() - 20};
  for (size_t n : sizes) {
    refused += broken([&] { addCounty(dbf.substr(0, n), shp); });
    refused += broken([&] { addCounty(dbf, shp.substr(0, n < 260 ? n : shp.size() - 5)); });
  }
  ok(refused == 2 * int(std::size(sizes)), "files that are cut off are refused");
  ok(broken([] { unzip("PK\3\4 not a whole zip file, only its start", ".dbf"); }), "half a zip is refused");
  Houses none;
  ok(!none.open(nullptr, 8) && !none.ready(), "a card without house numbers");
  int32_t y, x;
  ok(!none.find(1, 1, 0, 0, y, x), "and nothing is found on it");
  return bad != 0;
}
