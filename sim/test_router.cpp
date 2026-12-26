// Checks the phone's router against a plain Dijkstra on the full network, and counts card reads.
#include <chrono>
#include <queue>
#include <random>
#include "../firmware/core/router.h"
using namespace nomad;
int main(int c, char **v) {
  Router R; uint32_t cache = c > 3 ? atoi(v[3]) : 2048; if (!R.open(v[1], cache)) { puts("open failed"); return 1; } int Q = atoi(v[2]); bool check = c <= 4;
  std::vector<std::vector<std::pair<uint32_t, uint32_t>>> adj(R.H.nodes); std::vector<uint32_t> ok; for (uint32_t i = 0; i < R.H.roads; i++) { Road r = R.road(i); if (check) adj[r.tail].push_back({r.head, r.ms}); if (!(r.flags & F_ISLAND)) ok.push_back(i); }
  std::mt19937 g(5); int bad = 0, none = 0; uint64_t rd = 0, set = 0, ur = 0, legs = 0, maxr = 0, maxu = 0; double km = 0; std::vector<double> t; std::vector<Point> geo;
  for (int q = 0; q < Q; q++) {
    Snap s[2]; for (auto &x : s) { uint32_t id = ok[g() % ok.size()]; Road r = R.road(id); R.geometry(r, geo); x.road = id; x.frac = (g() % 100) / 100.f; if (!(r.flags & F_ONEWAY)) for (uint32_t k : {id - 1, id + 1}) if (k < R.H.roads) { Road o = R.road(k); if (o.geom == r.geom && ((o.flags ^ r.flags) & F_REV)) x.twin = k; } }
    PageStore &p = R.store; char path[200]; snprintf(path, 200, "%s", v[1]); p.open(path, cache); p.reads = 0;                    // cold cache for every query
    auto t0 = std::chrono::steady_clock::now(); uint32_t ms = R.route(s[0], s[1]); uint64_t a = p.reads; rd += a; set += R.settled; if (a > maxr) maxr = a;
    if (ms == NONE) { none++; continue; } Router::Leg l; double sum = 0; uint32_t last = NONE; bool joined = true; double len = 0;
    while (R.next(l)) { Road r = R.road(l.road); if (last != NONE && r.tail != last) joined = false; last = r.head; sum += (l.to - l.from) * r.ms; len += (l.to - l.from) * r.len_dm / 10.; legs++; } uint64_t u = p.reads - a; ur += u; if (u > maxu) maxu = u; km += len / 1000;
    t.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    if (!joined || R.broken || fabs(sum - ms) > 5) { bad++; printf("bad path %d: joined %d broken %d sum %.0f ms %u\n", q, joined, R.broken, sum, ms); }
    if (check) { std::vector<uint32_t> d(R.H.nodes, NONE); std::priority_queue<std::pair<uint32_t, uint32_t>, std::vector<std::pair<uint32_t, uint32_t>>, std::greater<>> pq; auto seed = [&](uint32_t n, uint32_t x) { if (x < d[n]) d[n] = x, pq.push({x, n}); }; Road ra = R.road(s[0].road), rb = R.road(s[1].road); seed(ra.head, (1 - s[0].frac) * ra.ms); if (s[0].twin != NONE) seed(R.road(s[0].twin).head, s[0].frac * R.road(s[0].twin).ms);
      while (!pq.empty()) { auto [x, n] = pq.top(); pq.pop(); if (x > d[n]) continue; for (auto &e : adj[n]) if (x + e.second < d[e.first]) d[e.first] = x + e.second, pq.push({x + e.second, e.first}); }
      uint64_t b = NONE; if (d[rb.tail] != NONE) b = d[rb.tail] + uint32_t(s[1].frac * rb.ms); if (s[1].twin != NONE) { Road w = R.road(s[1].twin); if (d[w.tail] != NONE) b = std::min<uint64_t>(b, d[w.tail] + uint32_t((1 - s[1].frac) * w.ms)); } if (ms > b + 1) { bad++; printf("not shortest %d: %u vs %lu\n", q, ms, b); } }
  }
  printf("%s: %u junctions, %d routes, %d wrong, %d unreachable\n  average: %.1f km, %lu junctions searched, %lu card reads to find the route + %lu to unpack %lu roads (worst %lu + %lu)\n", v[1], R.H.nodes, Q, bad, none, km / Q, set / Q, rd / Q, ur / Q, legs / Q, maxr, maxu); 
  // Search, against a look at every place on the card; and in slices, as the phone does it.
  R.store.open(v[1], cache);
  for (const char *q : {"main", "st", "north", "wash", "wisconsin avenue", "zzz"}) {
    const Point near{38900000, -77030000};
    Router::Place a[7], b[7];
    const int n = R.search(q, near, a, 7);
    R.find(q, near);
    while (R.findMore(700, 7)) {
    }
    bool same = R.found(b) == n;
    for (int i = 0; same && i < n; i++) {
      same = !strcmp(a[i].label, b[i].label) && a[i].at.lat == b[i].at.lat;
    }
    static const float WEIGHT[] = {.05f, .12f, .3f, .6f, 1, 1};
    int matches = 0;
    double best = 1e18;
    double first = 1e18;                                // the same measure, for the one that NOMAD puts first
    for (uint32_t i = 0; i < R.H.places.count; i++) {
      PlaceRec p = R.store.get<PlaceRec>(R.H.places.off + 16ull * i);
      std::string key;
      for (uint32_t k = p.text; char ch = R.store.get<char>(R.H.placeText.off + k); k++) {
        key += ch;
      }
      if (key.compare(0, strlen(q), q)) {
        continue;
      }
      matches++;
      double s = (distM(near, {p.lat, p.lon}) / 1000 + 1) * WEIGHT[std::min<int>(p.rank, 5)] * (key == q ? .4 : 1);
      best = std::min(best, s);
      if (n && p.lat == a[0].at.lat && p.lon == a[0].at.lon) {
        first = std::min(first, s);
      }
    }
    // NOMAD measures on a flat map, so far away two places that are as good as each other can swap.
    const double off = n ? (first / best - 1) * 100 : 0;
    const bool fine = same && n == std::min(matches, 7) && off < 1;
    printf("%s  search \"%s\": %d matches, the first one is %.2f%% behind the best\n", fine ? "ok  " : "FAIL", q, matches, off);
    bad += !fine;
  }
  // What people type, with the town, the state or a house number in it. These need the card of Washington, D.C.
  struct { const char *text, *first; bool number; } TYPED[] = {
      {"wisconsin ave", "Wisconsin Avenue", false},
      {"k st nw washington", "K Street Northwest", false},
      {"K St NW, Washington, DC", "K Street Northwest", false},
      {"wisconsin ave washington dc", "Wisconsin Avenue", false},
      {"wisconsin ave dc", "Wisconsin Avenue", false},
      {"1600 pennsylvania ave nw washington dc 20500", "Pennsylvania Avenue Northwest", true},
      {"1600 pennsylvania ave", "Pennsylvania Avenue", true},
      {"wisconsin ave seattle wa", "", false},
      {"washington dc", "Washington", false},
      {"20500", "", false},
      {"dc", "DC", false},
      {",.' ", "", false},
      {"", "", false},
  };
  Router::Place city[7];
  const bool capital = R.search("washington", {38900000, -77030000}, city, 7) && city[0].kind == P_CITY;
  if (!capital) {
    puts("skip  what people type: this is not the card of Washington, D.C.");
  }
  for (auto &q : TYPED) {
    if (!capital) {
      break;
    }
    const Point near{38900000, -77030000};
    Router::Place a[7], b[7];
    const int n = R.search(q.text, near, a, 7);
    const bool number = R.houseNumber;
    R.find(q.text, near);
    while (R.findMore(100, 7)) {
    }
    bool same = R.found(b) == n;
    std::vector<std::pair<int32_t, std::string>> seen;
    for (int i = 0; same && i < n; i++) {
      same = !strcmp(a[i].label, b[i].label) && a[i].at.lat == b[i].at.lat;
      const std::pair<int32_t, std::string> one{a[i].at.lat, a[i].label};
      same = same && std::find(seen.begin(), seen.end(), one) == seen.end();
      seen.push_back(one);
    }
    const bool fine = same && number == q.number && (*q.first ? n && !strncmp(a[0].label, q.first, strlen(q.first)) : !n);
    printf("%s  typed \"%s\": %s%s%s\n", fine ? "ok  " : "FAIL", q.text, n ? a[0].label : "nothing", number ? ", without the house number" : "", same ? "" : ", but differs in slices or is there twice");
    bad += !fine;
  }
  return bad != 0;
}
