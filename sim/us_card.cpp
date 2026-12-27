// Proofs on the finished US card image, through NOMAD's own card code: every state, and the map itself.
//   us_card states <card.img>                  a city, a street and a route in each of the 48 states and D.C.
//   us_card search <card.img>                  what people type: towns with their state, streets with their town, house numbers, short forms
//   us_card addresses <card.img> <n> <a.osm.pbf> ...   every n-th address of these extracts against the house numbers
//   us_card map    <card.img> <folder>         50 places drawn at four zooms, no missing tiles. Look at the pictures.
#include <zlib.h>
#include <cstdio>
#include <map>
#include <set>
#include "../card-tools/pbf.h"
#include "../firmware/core/tilemap.h"
#include "check.h"
namespace nomad {
bool gunzip(const uint8_t *in, size_t n, std::vector<uint8_t> &o, size_t most) {
  z_stream s{};
  inflateInit2(&s, 47);
  o.resize(std::min(most, n * 8 + 1024));
  s.next_in = const_cast<Bytef *>(in);
  s.avail_in = n;
  int r;
  do {
    if (s.total_out >= o.size()) {
      if (o.size() >= most) {
        break;
      }
      o.resize(std::min(most, o.size() * 2));
    }
    s.next_out = o.data() + s.total_out;
    s.avail_out = o.size() - s.total_out;
    r = inflate(&s, Z_NO_FLUSH);
  } while (r == Z_OK);
  o.resize(s.total_out);
  inflateEnd(&s);
  return r == Z_STREAM_END;
}
}
using namespace nomad;

struct State {
  const char *code, *a;
  double alat, alon;
  const char *b;
  double blat, blon;
};
static const State STATES[] = {
    {"AL", "Birmingham", 33.519, -86.810, "Montgomery", 32.377, -86.300},
    {"AZ", "Phoenix", 33.448, -112.074, "Tucson", 32.222, -110.975},
    {"AR", "Little Rock", 34.746, -92.290, "Fayetteville", 36.063, -94.157},
    {"CA", "Sacramento", 38.582, -121.494, "Fresno", 36.738, -119.787},
    {"CO", "Denver", 39.739, -104.990, "Pueblo", 38.254, -104.609},
    {"CT", "Hartford", 41.764, -72.685, "New Haven", 41.308, -72.928},
    {"DE", "Wilmington", 39.746, -75.547, "Dover", 39.158, -75.524},
    {"DC", "Washington", 38.895, -77.036, "Anacostia", 38.863, -76.984},
    {"FL", "Orlando", 28.538, -81.379, "Tallahassee", 30.438, -84.281},
    {"GA", "Atlanta", 33.749, -84.388, "Savannah", 32.081, -81.091},
    {"ID", "Boise", 43.615, -116.202, "Idaho Falls", 43.492, -112.034},
    {"IL", "Springfield", 39.782, -89.650, "Peoria", 40.694, -89.589},
    {"IN", "Indianapolis", 39.768, -86.158, "Fort Wayne", 41.079, -85.139},
    {"IA", "Des Moines", 41.588, -93.620, "Cedar Rapids", 41.978, -91.666},
    {"KS", "Wichita", 37.687, -97.330, "Topeka", 39.047, -95.676},
    {"KY", "Lexington", 38.040, -84.503, "Bowling Green", 36.990, -86.444},
    {"LA", "Baton Rouge", 30.451, -91.187, "Shreveport", 32.525, -93.750},
    {"ME", "Portland", 43.659, -70.257, "Bangor", 44.801, -68.778},
    {"MD", "Baltimore", 39.290, -76.612, "Frederick", 39.414, -77.411},
    {"MA", "Boston", 42.360, -71.058, "Worcester", 42.263, -71.802},
    {"MI", "Lansing", 42.733, -84.556, "Grand Rapids", 42.963, -85.668},
    {"MN", "Minneapolis", 44.978, -93.265, "Duluth", 46.787, -92.100},
    {"MS", "Jackson", 32.299, -90.185, "Tupelo", 34.258, -88.703},
    {"MO", "Columbia", 38.952, -92.334, "Springfield", 37.209, -93.292},
    {"MT", "Billings", 45.783, -108.501, "Missoula", 46.872, -113.994},
    {"NE", "Lincoln", 40.814, -96.703, "Grand Island", 40.925, -98.342},
    {"NV", "Las Vegas", 36.170, -115.140, "Reno", 39.529, -119.814},
    {"NH", "Concord", 43.207, -71.538, "Manchester", 42.996, -71.455},
    {"NJ", "Newark", 40.736, -74.172, "Atlantic City", 39.364, -74.423},
    {"NM", "Albuquerque", 35.084, -106.650, "Santa Fe", 35.687, -105.938},
    {"NY", "Albany", 42.653, -73.757, "Syracuse", 43.048, -76.147},
    {"NC", "Raleigh", 35.779, -78.638, "Charlotte", 35.227, -80.843},
    {"ND", "Bismarck", 46.808, -100.784, "Fargo", 46.877, -96.790},
    {"OH", "Columbus", 39.961, -82.999, "Cleveland", 41.499, -81.694},
    {"OK", "Oklahoma City", 35.468, -97.516, "Tulsa", 36.154, -95.993},
    {"OR", "Salem", 44.943, -123.035, "Bend", 44.058, -121.315},
    {"PA", "Harrisburg", 40.273, -76.887, "Pittsburgh", 40.441, -79.996},
    {"RI", "Providence", 41.824, -71.413, "Newport", 41.490, -71.313},
    {"SC", "Columbia", 34.000, -81.035, "Charleston", 32.777, -79.931},
    {"SD", "Sioux Falls", 43.545, -96.731, "Rapid City", 44.081, -103.231},
    {"TN", "Nashville", 36.163, -86.782, "Knoxville", 35.961, -83.921},
    {"TX", "Austin", 30.267, -97.743, "Houston", 29.760, -95.370},
    {"UT", "Salt Lake City", 40.761, -111.891, "Provo", 40.234, -111.659},
    {"VT", "Burlington", 44.476, -73.212, "Montpelier", 44.260, -72.575},
    {"VA", "Richmond", 37.541, -77.436, "Roanoke", 37.271, -79.941},
    {"WA", "Spokane", 47.659, -117.426, "Seattle", 47.606, -122.332},
    {"WV", "Charleston", 38.350, -81.633, "Morgantown", 39.630, -79.956},
    {"WI", "Madison", 43.073, -89.401, "Green Bay", 44.513, -88.013},
    {"WY", "Cheyenne", 41.140, -104.820, "Casper", 42.850, -106.325},
};
static Point pt(double lat, double lon) { return {int32_t(lat * 1e6), int32_t(lon * 1e6)}; }

static int states(Router &r) {
  // Every Main Street in the country, by reading all places one after another: the truth the search is compared with.
  std::vector<Point> mains;
  for (uint32_t i = 0; i < r.H.places.count; i++) {
    PlaceRec p = r.store.get<PlaceRec>(r.H.places.off + 16ull * i);
    char t[12] = {};
    for (int k = 0; k < 11; k++) {
      t[k] = r.store.get<char>(r.H.placeText.off + p.text + k);
      if (!t[k]) {
        break;
      }
    }
    if (!strncmp(t, "main street", 11) || !strcmp(t, "main st")) {
      mains.push_back({p.lat, p.lon});
    }
  }
  printf("      %llu places on the card, %zu of them a Main Street\n", (unsigned long long)r.H.places.count, mains.size());
  std::set<std::string> done;
  for (auto &s : STATES) {
    Point a = pt(s.alat, s.alon), b = pt(s.blat, s.blon);
    Router::Place out[8];
    std::string what;
    auto city = [&](const char *name, Point at) {
      int n = r.search(name, at, out, 8);
      for (int i = 0; i < std::min(n, 3); i++) {
        if (out[i].kind == P_CITY && out[i].km < 15 && !strncmp(out[i].label, name, strlen(name))) {
          return true;
        }
      }
      what += std::string(" city ") + name + " not found;";
      return false;
    };
    bool good = city(s.a, a);
    good &= city(s.b, b);
    double nearest = 1e9;
    for (auto &m : mains) {
      nearest = std::min(nearest, distM(a, m) / 1000);
    }
    double found = 1e9;
    int n = r.search("main street", a, out, 8);
    for (int i = 0; i < n; i++) {
      found = std::min(found, double(out[i].km));
    }
    if (found > nearest + 1) {
      good = false;
      char t[90];
      snprintf(t, sizeof t, " nearest Main Street is %.0f km away, the search says %.0f;", nearest, found);
      what += t;
    }
    Snap from, to;
    uint32_t ms = NONE;
    if (r.snap(a, -1, from) && r.snap(b, -1, to)) {
      ms = r.route(from, to);
    }
    double straight = distM(a, b) / 1000;
    if (ms == NONE || ms / 3.6e6 > straight / 35 + .5 || ms / 3.6e6 < straight / 130) {
      good = false;
      what += " route is not sensible;";
    }
    printf("%s  %s: %s, Main Street %.1f km, %s to %s %.1f h for %.0f km straight%s\n", good ? "ok  " : "FAIL", s.code, s.a, found, s.a, s.b, ms / 3.6e6, straight, what.c_str());
    bad += !good;
    done.insert(s.code);
  }
  ok(done.size() == 49, "48 states and D.C.");
  return bad != 0;
}

// ---------------------------------------------------------------- what people type
struct Typed {
  const char *text;
  double lat, lon, km;                                  // the first result must be this close to here
  const char *label;                                    // and its name must start with this
};
static const Typed TYPED[] = {
    {"main street seattle", 47.606, -122.332, 40, "Main Street"},
    {"Main St, Seattle, WA", 47.606, -122.332, 40, "Main Street"},
    {"starbucks seattle", 47.606, -122.332, 5, "Starbucks"},
    {"springfield il", 39.782, -89.650, 15, "Springfield"},
    {"Springfield, Illinois", 39.782, -89.650, 15, "Springfield"},
    {"springfield mo", 37.209, -93.292, 15, "Springfield"},
    {"portland oregon", 45.52, -122.67, 15, "Portland"},
    {"portland maine", 43.659, -70.257, 15, "Portland"},
    {"washington dc", 38.895, -77.036, 15, "Washington"},
    {"Washington, D.C.", 38.895, -77.036, 15, "Washington"},
    {"washington pa", 40.174, -80.246, 15, "Washington"},
    {"kansas city ks", 39.114, -94.627, 15, "Kansas City"},
    {"new york", 40.713, -74.006, 15, "New York"},
    {"new york new york", 40.713, -74.006, 15, "New York"},
    {"salt lake city", 40.761, -111.891, 15, "Salt Lake City"},
    {"salt lake city utah", 40.761, -111.891, 15, "Salt Lake City"},
    {"st louis mo", 38.627, -90.199, 15, "Saint Louis"},
    {"st paul mn", 44.950, -93.090, 15, "Saint Paul"},
    {"ft worth tx", 32.755, -97.331, 15, "Fort Worth"},
    {"mt vernon ny", 40.913, -73.837, 15, "Mount Vernon"},
    {"west virginia", 38.6, -80.6, 5000, ""},
    {"1600 pennsylvania ave nw washington dc", 38.899, -77.035, 8, "Pennsylvania Avenue Northwest"},
    {"1600 Pennsylvania Ave NW, Washington, DC 20500", 38.899, -77.035, 8, "Pennsylvania Avenue Northwest"},
    {"sunset blvd los angeles", 34.09, -118.33, 40, "Sunset Boulevard"},
    {"123 main street salt lake city", 40.7666, -111.891, 40, "South Main Street"},    // the map says Main Street, the addresses are on South Main Street
    {"123 south main street salt lake city", 40.7666, -111.891, 40, "South Main Street"},
    {"main st st louis", 38.627, -90.199, 40, "Main Street"},
    {"main street springfield il", 39.782, -89.650, 40, "Main Street"},
    {"pennsylvania ave washington dc", 38.899, -77.035, 12, "Pennsylvania Avenue"},
    {"peachtree street atlanta", 33.77, -84.385, 15, "Peachtree Street"},
    {"north little rock ar", 34.77, -92.267, 15, "North Little Rock"},
    {"hartford ct", 41.764, -72.685, 15, "Hartford"},
    {"space needle", 47.62, -122.35, 5000, "Space Needle"},
    {"k st nw washington", 38.902, -77.03, 10, "K Street Northwest"},
    {"e st nw washington dc", 38.896, -77.02, 10, "E Street Northwest"},
    {"31-10 thomson ave long island city", 40.744, -73.935, 8, "Thomson Avenue"},
    {"peachtree st ne atlanta", 33.77, -84.385, 15, "Peachtree Street Northeast"},
};
static int typed(Router &r) {
  const Point home = pt(39.04, -95.68);                 // Topeka: in the middle, so that "near me" does not help
  uint32_t most = 0, slices = 0;
  uint64_t all = 0;
  int keys = 0;
  // As the phone does it: a search after every letter. The reads of find() are the ones that the person waits for.
  auto type = [&](const std::string &text, Router::Place *out) {
    int n = 0;
    for (size_t i = 2; i <= text.size(); i++) {
      const uint32_t was = r.store.reads;
      r.find(text.substr(0, i).c_str(), home);
      const uint32_t took = r.store.reads - was;
      most = std::max(most, took);
      all += took;
      keys++;
      uint32_t now = 1;
      while (r.findMore(8192, 7)) {
        now++;
      }
      slices = std::max(slices, now);
      n = r.found(out);
    }
    return n;
  };
  Router::Place out[8];
  for (auto &t : TYPED) {
    const int n = type(t.text, out);
    const double km = n ? distM(out[0].at, pt(t.lat, t.lon)) / 1000 : 0;
    const char *name = n && out[0].house ? strchr(out[0].label, ' ') + 1 : out[0].label;          // "1600 Pennsylvania Avenue": the name comes after the number
    const bool good = n && km <= (out[0].house ? 1 : t.km) && !strncmp(name, t.label, strlen(t.label));
    printf("%s  \"%s\": %s, %.0f km off%s\n", good ? "ok  " : "FAIL", t.text, n ? out[0].label : "nothing", km, r.houseNumber && !out[0].house ? " (without the house number)" : "");
    bad += !good;
  }
  int wrong = 0;
  for (auto &s : STATES) {
    for (int k = 0; k < 2; k++) {
      const char *name = k ? s.b : s.a;
      const int n = type(std::string(name) + ", " + s.code, out);
      const double km = n ? distM(out[0].at, k ? pt(s.blat, s.blon) : pt(s.alat, s.alon)) / 1000 : 1e9;
      if (km > 15 || strncmp(out[0].label, name, strlen(name))) {
        printf("      %s, %s: %s, %.0f km off\n", name, s.code, n ? out[0].label : "nothing", km);
        wrong++;
      }
    }
  }
  ok(!wrong, "98 cities, each typed with its state");
  printf("      %d key presses: %.0f card reads each on average, %u at most; the list needs up to %u steps\n", keys, double(all) / keys, most, slices);
  return bad != 0;
}

// ---------------------------------------------------------------- house numbers, against houses that OpenStreetMap knows
// Types every n-th address of the extracts, with its town and state, and measures how far the first result is from the real house.
static int addresses(Router &r, int argc, char **argv) {
  const int every = atoi(argv[0]);
  int all = 0, noStreet = 0, noNumber = 0, km1 = 0;
  std::vector<double> off;
  std::map<std::string, std::pair<int, std::vector<double>>> states;                     // how many, and how far off those with their number are
  uint32_t reads = 0;
  for (int i = 1; i < argc; i++) {
    pbf::Handler h;
    int seen = 0;
    h.node = [&](int64_t, double la, double lo, const pbf::Tags &t) {
      const std::string number(t["addr:housenumber"]), street(t["addr:street"]), city(t["addr:city"]), state(t["addr:state"]);
      if (number.empty() || street.empty() || city.empty() || number.find_first_not_of("0123456789") != std::string::npos || seen++ % every) {
        return;
      }
      const std::string text = number + " " + street + ", " + city + (state.empty() ? "" : ", " + state);
      Router::Place out[7];
      r.find(text.c_str(), pt(la + .3, lo));             // from 33 km away
      while (r.findMore(8192, 7)) {
      }
      const uint32_t was = r.houses.store.reads;
      const int n = r.found(out);
      reads = std::max(reads, r.houses.store.reads - was);
      all++;
      const bool house = n && out[0].house;
      states[state.size() == 2 ? state : "other"].first++;
      if (house) {
        states[state.size() == 2 ? state : "other"].second.push_back(distM(out[0].at, pt(la, lo)));
      }
      if (!n) {
        noStreet++;
      } else if (!out[0].house) {
        noNumber++;
      } else {
        off.push_back(distM(out[0].at, pt(la, lo)));
        km1 += off.back() > 1000;
      }
      if (getenv("SHOW") && (!n || !out[0].house || off.back() > 1000)) {
        printf("      %s: %s%s, %.0f m off\n", text.c_str(), n ? out[0].label : "nothing", n && !out[0].house ? " (no number)" : "", n ? distM(out[0].at, pt(la, lo)) : 0);
      }
    };
    pbf::read(argv[i], h);
  }
  std::sort(off.begin(), off.end());
  for (auto &s : states) {
    std::vector<double> &d = s.second.second;
    std::sort(d.begin(), d.end());
    if (s.second.first >= 50) {
      printf("      %s: %d addresses, %.0f%% with their number, half within %.0f m\n", s.first.c_str(), s.second.first, 100. * d.size() / s.second.first, d.empty() ? 0 : d[d.size() / 2]);
    }
  }
  if (off.empty()) {
    puts("FAIL  no addresses");
    return 1;
  }
  auto part = [&](double q) { return off[size_t((off.size() - 1) * q)]; };
  printf("      %d addresses: %.1f%% found with their number, %.1f%% only the street, %.1f%% nothing\n", all, 100. * off.size() / all, 100. * noNumber / all, 100. * noStreet / all);
  printf("      of those with a number: half within %.0f m, 90%% within %.0f m, 95%% within %.0f m; %.1f%% more than 1 km off. At most %u card reads for one list\n", part(.5), part(.9), part(.95), 100. * km1 / off.size(), reads);
  ok(off.size() > all * .75 && part(.5) < 100, "most addresses are found, and half of them within 100 m");
  return bad != 0;
}

struct Spot {
  const char *name;
  double lat, lon;
};
static const Spot SPOTS[] = {
    // state borders first
    {"Four Corners AZ-CO-NM-UT", 36.9990, -109.0452}, {"Bristol TN-VA", 36.5951, -82.1887}, {"Kansas City KS-MO", 39.1141, -94.6275}, {"Texarkana AR-TX", 33.4251, -94.0430}, {"Lake Tahoe CA-NV", 38.9580, -119.9425},
    {"Hoover Dam AZ-NV", 36.0161, -114.7377}, {"Cincinnati OH-KY", 39.0940, -84.5120}, {"St Louis MO-IL", 38.6270, -90.1850}, {"Portland OR-WA", 45.6170, -122.6750}, {"Fargo ND-MN", 46.8770, -96.7850},
    {"Omaha NE-IA", 41.2590, -95.9230}, {"Memphis TN-AR", 35.1520, -90.0620}, {"Delmar DE-MD", 38.4560, -75.5770}, {"Harpers Ferry WV-VA-MD", 39.3225, -77.7290}, {"Port Jervis NY-NJ-PA", 41.3570, -74.6950},
    {"State Line ID-WA", 47.7050, -117.0400}, {"West Yellowstone MT-WY", 44.6570, -111.0990}, {"Lemmon ND-SD", 45.9430, -102.1590}, {"White River Junction VT-NH", 43.6490, -72.3100}, {"Kittery ME-NH", 43.0830, -70.7600},
    // the rest of the country
    {"New York", 40.7580, -73.9855}, {"Los Angeles", 34.0522, -118.2437}, {"Chicago", 41.8827, -87.6233}, {"Houston", 29.7604, -95.3698}, {"Washington DC", 38.8895, -77.0353},
    {"San Francisco", 37.7955, -122.3937}, {"Seattle", 47.6062, -122.3321}, {"Miami", 25.7743, -80.1937}, {"Key West", 24.5551, -81.7800}, {"Boston", 42.3601, -71.0589},
    {"San Diego", 32.7157, -117.1611}, {"El Paso", 31.7587, -106.4869}, {"Brownsville", 25.9017, -97.4975}, {"New Orleans", 29.9511, -90.0715}, {"Denver", 39.7392, -104.9903},
    {"Salt Lake City", 40.7608, -111.8910}, {"Minneapolis", 44.9778, -93.2650}, {"Detroit", 42.3314, -83.0458}, {"Buffalo", 42.8864, -78.8784}, {"Eastport ME", 44.9060, -66.9900},
    {"Madawaska ME", 47.3550, -68.3300}, {"Northwest Angle MN", 49.3200, -95.0600}, {"Glacier Park MT", 48.6960, -113.7180}, {"Cape Flattery WA", 48.3840, -124.7140}, {"Death Valley CA", 36.4620, -116.8670},
    {"Grand Canyon AZ", 36.0570, -112.1430}, {"Outer Banks NC", 35.2510, -75.5290}, {"Everglades FL", 25.3170, -80.9340}, {"Big Bend TX", 29.2700, -103.3000}, {"Sand Hills NE", 42.2000, -101.5000},
};
static int drawAll(TileMap &m, const char *folder) {
  static uint16_t px[480 * 800];
  Gfx g(px, 480, 800);
  int missing = 0, checked = 0;
  size_t biggest = 0;
  for (auto &s : SPOTS) {
    int k = 0;
    for (double zoom : {7.0, 10.0, 13.0, 16.0}) {
      View v;
      v.lat = s.lat;
      v.lon = s.lon;
      v.zoom = zoom;
      m.draw(g, v, k % 2 ? DAY : NIGHT, nullptr, k % 2);
      std::set<uint16_t> colors(px, px + 480 * 800);
      if (colors.size() < 2) {
        printf("      nothing but land or water: %s at zoom %.0f\n", s.name, zoom);           // look at these
      }
      // Every tile this picture needs, inside the area that was cut out.
      const int z = std::min(int(floor(zoom + .35)), m.pm.maxZ), n = 1 << z;
      double la0, lo0, la1, lo1, x0, y0, x1, y1;
      TileMap::unproject(v, 0, 0, la0, lo0);
      TileMap::unproject(v, 480, 800, la1, lo1);
      TileMap::world(std::min(la0, 49.5), std::max(lo0, -125.5), x0, y0);
      TileMap::world(std::max(la1, 24.0), std::min(lo1, -66.5), x1, y1);
      for (int y = y0 * n; y <= int(y1 * n); y++) {
        for (int x = x0 * n; x <= int(x1 * n); x++) {
          std::vector<uint8_t> raw;
          checked++;
          if (!m.pm.tile(z, x, y, raw)) {
            missing++;
            printf("      missing tile %d/%d/%d: %s\n", z, x, y, s.name);
          }
          biggest = std::max(biggest, raw.size());
        }
      }
      char path[300];
      snprintf(path, sizeof path, "%s/us_%02d_%d.ppm", folder, int(&s - SPOTS), k++);
      FILE *f = fopen(path, "wb");
      if (!f) {
        puts("The picture could not be saved");
        return 1;
      }
      fprintf(f, "P6 480 800 255\n");
      for (uint16_t q : px) {
        uint8_t b[3] = {uint8_t((q >> 11) * 255 / 31), uint8_t(((q >> 5) & 63) * 255 / 63), uint8_t((q & 31) * 255 / 31)};
        fwrite(b, 1, 3, f);
      }
      fclose(f);
    }
  }
  printf("      %zu places, %d tiles checked, the biggest unpacks to %zu KB\n", std::size(SPOTS), checked, biggest / 1024);
  ok(!missing, "no missing tiles");
  return bad != 0;
}

int main(int argc, char **argv) {
  if (argc < 3) {
    puts("us_card states <card.img> | search <card.img> | addresses <card.img> <n> <a.osm.pbf> ... | map <card.img> <folder>");
    return 2;
  }
  FILE *f = fopen(argv[2], "rb");
  if (!f) {
    puts("The card image did not open");
    return 1;
  }
  ReadAt card = [f](uint64_t off, void *d, size_t n) { return !fseeko(f, (1 << 20) + off_t(off), SEEK_SET) && fread(d, 1, n, f) > 0; };
  if (strcmp(argv[1], "map")) {
    static Router r;
    ReadAt roads = cardFile(card, "roads");
    if (!roads || !r.open(roads, 1536, malloc)) {
      puts("The roads did not open");
      return 1;
    }
    if (!r.houses.open(cardFile(card, "houses"), 64)) {
      puts("This card has no house numbers");
    }
    if (!strcmp(argv[1], "addresses")) {
      return argc < 5 ? 2 : addresses(r, argc - 3, argv + 3);
    }
    return strcmp(argv[1], "states") ? typed(r) : states(r);
  }
  static TileMap m;
  ReadAt map = cardFile(card, "map");
  if (!map || !m.pm.open(map, 256) || argc < 4) {
    puts("The map did not open");
    return 1;
  }
  return drawAll(m, argv[3]);
}
