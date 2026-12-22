// NOMAD's own route between random pairs of cities on a card, one JSON line each, for comparing with another router.
//   route_pairs <card.img> <south> <west> <north> <east> <how many> [least km] [most km]
#include <cstdio>
#include <random>
#include <string>
#include "../firmware/core/router.h"
using namespace nomad;

int main(int argc, char **argv) {
  if (argc < 7) {
    puts("route_pairs <card.img> <south> <west> <north> <east> <how many> [least km] [most km]");
    return 2;
  }
  FILE *f = fopen(argv[1], "rb");
  if (!f) {
    return 1;
  }
  ReadAt card = [f](uint64_t off, void *d, size_t n) { return !fseeko(f, (1 << 20) + off_t(off), SEEK_SET) && fread(d, 1, n, f) > 0; };
  static Router r;
  if (!r.open(cardFile(card, "roads"), 1536, malloc)) {
    return 1;
  }
  const double south = atof(argv[2]), west = atof(argv[3]), north = atof(argv[4]), east = atof(argv[5]);
  const int want = atoi(argv[6]);
  const double least = argc > 7 ? atof(argv[7]) : 30, most = argc > 8 ? atof(argv[8]) : 1e9;
  struct City {
    std::string name;
    Point at;
  };
  std::vector<City> cities;
  std::vector<PlaceRec> some(4096);
  for (uint32_t i = 0; i < r.H.places.count; i += some.size()) {
    const uint32_t have = std::min<uint64_t>(some.size(), r.H.places.count - i);
    r.store.readRaw(r.H.places.off + 16ull * i, some.data(), have * sizeof(PlaceRec));
    for (uint32_t k = 0; k < have; k++) {
      const PlaceRec &p = some[k];
      const double lat = p.lat * 1e-6, lon = p.lon * 1e-6;
      if (p.kind != P_CITY || p.rank || lat < south || lat > north || lon < west || lon > east) {
        continue;
      }
      std::string s[2];
      uint64_t at = r.H.placeText.off + p.text;
      for (auto &part : s) {
        while (char c = r.store.get<char>(at++)) {
          part += c == '"' || c == '\\' ? ' ' : c;
        }
      }
      cities.push_back({s[1], {p.lat, p.lon}});
    }
  }
  fprintf(stderr, "%zu cities\n", cities.size());
  if (cities.size() < 2) {
    return 1;
  }
  std::mt19937 rnd(11);
  std::vector<Point> line, all;
  for (int done = 0, tries = 0; done < want && tries < want * 200; tries++) {
    const City &a = cities[rnd() % cities.size()], &b = cities[rnd() % cities.size()];
    const double straight = distM(a.at, b.at) / 1000;
    Snap from, to;
    if (straight < least || straight > most || !r.snap(a.at, -1, from) || !r.snap(b.at, -1, to)) {
      continue;
    }
    const uint32_t ms = r.route(from, to);
    double m = 0;
    all.clear();
    Router::Leg l;
    if (ms != NONE) {
      while (r.next(l)) {
        Road road = r.road(l.road);
        m += (l.to - l.from) * road.len_dm / 10.;
        if (l.from > 0 || l.to < 1) {
          continue;                                     // the first and last piece are only partly driven
        }
        r.geometry(road, line);
        for (auto &p : line) {
          if (all.empty() || all.back().lat != p.lat || all.back().lon != p.lon) {
            all.push_back(p);
          }
        }
      }
    }
    printf("{\"a\":\"%s\",\"b\":\"%s\",\"from\":[%.6f,%.6f],\"to\":[%.6f,%.6f],\"s\":%.0f,\"km\":%.2f,\"line\":[", a.name.c_str(), b.name.c_str(), a.at.lat * 1e-6, a.at.lon * 1e-6, b.at.lat * 1e-6, b.at.lon * 1e-6, ms == NONE ? -1. : ms / 1000., m / 1000);
    for (size_t i = 0; i < all.size(); i++) {
      printf("%s[%.6f,%.6f]", i ? "," : "", all[i].lat * 1e-6, all[i].lon * 1e-6);
    }
    puts("]}");
    done++;
  }
  return 0;
}
