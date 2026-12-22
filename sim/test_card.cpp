// Proofs on the full US road file or the finished card image, read with NOMAD's own code and its own cache size.
//   test_card routes <roads.nmr or card.img> [starts=200] [ends=10] [threads=4]
//   test_card long   <roads.nmr or card.img>
// "routes": from every start one exact search reaches the whole network, and is compared with NOMAD's route to each of the ends.
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <queue>
#include <random>
#include <thread>
#include "../firmware/core/router.h"
using namespace nomad;
static const uint8_t *disk = nullptr;
static uint64_t diskSize = 0;
static bool openRoads(Router &r) {
  ReadAt whole = [](uint64_t off, void *dst, size_t n) {
    if (off >= diskSize) {
      return false;
    }
    size_t have = std::min<uint64_t>(n, diskSize - off);
    memcpy(dst, disk + off, have);
    memset((char *)dst + have, 0, n - have);
    return true;
  };
  uint32_t magic;
  memcpy(&magic, disk, 4);
  ReadAt roads = magic == ROADS_MAGIC ? whole : cardFile([whole](uint64_t off, void *d, size_t n) { return whole((1 << 20) + off, d, n); }, "roads");
  return roads && r.open(roads, 1536, malloc);          // 1536 pages, as in firmware/src/main.cpp
}
static double secondsSince(std::chrono::steady_clock::time_point t) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
}
struct Drive {
  uint32_t ms = NONE;
  double km = 0;
  uint64_t find = 0, unpack = 0;
  bool good = true;
};
// The route itself, checked: every road joins the next one, and the times add up.
static Drive drive(Router &r, const Snap &a, const Snap &b) {
  Drive d;
  r.store.reads = 0;
  d.ms = r.route(a, b);
  d.find = r.store.reads;
  if (d.ms == NONE) {
    return d;
  }
  double sum = 0;
  uint32_t last = NONE;
  int legs = 0;
  Router::Leg l;
  while (r.next(l)) {
    Road x = r.road(l.road);
    if (last != NONE && x.tail != last) {
      d.good = false;
    }
    last = x.head;
    sum += (l.to - l.from) * x.ms;
    d.km += (l.to - l.from) * x.len_dm / 1e4;
    legs++;
  }
  d.unpack = r.store.reads - d.find;
  if (r.broken || std::fabs(sum - d.ms) > 5 + legs * 0.01) {
    d.good = false;
  }
  return d;
}

static int routes(int starts, int ends, int threads) {
  Router r;
  if (!openRoads(r)) {
    puts("The road file did not open");
    return 1;
  }
  const uint32_t N = r.H.nodes, M = r.H.roads;
  const uint8_t *base = nullptr;                        // the road records, straight from the file: far quicker than through the cache
  uint32_t magic;
  memcpy(&magic, disk, 4);
  if (magic == ROADS_MAGIC) {
    base = disk + r.H.road.off;
  } else {
    CardDir dir;
    memcpy(&dir, disk + (1 << 20), sizeof dir);
    for (uint32_t i = 0; i < dir.count; i++) {
      if (!strncmp(dir.f[i].name, "roads", 16)) {
        base = disk + (1 << 20) + dir.f[i].off + r.H.road.off;
      }
    }
  }
  auto road = [&](uint32_t i) {
    Road x;
    memcpy(&x, base + uint64_t(i) * sizeof(Road), sizeof x);
    return x;
  };
  struct Out {
    uint32_t head, ms;
  };
  std::vector<uint32_t> first(N + 2);
  for (uint32_t i = 0; i < M; i++) {
    first[road(i).tail + 2]++;
  }
  for (uint32_t n = 0; n <= N; n++) {
    first[n + 1] += first[n];
  }
  std::vector<Out> out(M);
  for (uint32_t i = 0; i < M; i++) {
    Road x = road(i);
    out[first[x.tail + 1]++] = {x.head, x.ms};
  }
  printf("network ready: %u junctions, %u roads\n", N, M);
  fflush(stdout);

  std::atomic<int> nextStart{0}, wrong{0}, none{0}, done{0};
  std::mutex say;
  Drive worst;
  double km = 0, routeSeconds = 0;
  uint64_t reads = 0, most = 0;
  auto began = std::chrono::steady_clock::now();
  auto work = [&] {
    Router me;
    openRoads(me);
    std::vector<uint32_t> d(N);
    for (int q; (q = nextStart++) < starts;) {
      std::mt19937 g(1000 + q);
      auto pick = [&] {
        Snap s;
        Road x;
        do {
          s.road = g() % M;
          x = road(s.road);
        } while (x.flags & F_ISLAND);
        s.frac = (g() % 100) / 100.f;
        if (!(x.flags & F_ONEWAY)) {
          for (uint32_t k : {s.road - 1, s.road + 1}) {
            if (k < M) {
              Road o = road(k);
              if (o.geom == x.geom && ((o.flags ^ x.flags) & F_REV)) {
                s.twin = k;
              }
            }
          }
        }
        return s;
      };
      Snap from = pick();
      std::fill(d.begin(), d.end(), NONE);
      typedef std::pair<uint32_t, uint32_t> At;
      std::priority_queue<At, std::vector<At>, std::greater<>> todo;
      auto reach = [&](uint32_t n, uint32_t ms) {
        if (ms < d[n]) {
          d[n] = ms;
          todo.push({ms, n});
        }
      };
      Road a = road(from.road);
      reach(a.head, uint32_t((1 - from.frac) * a.ms));
      if (from.twin != NONE) {
        Road t = road(from.twin);
        reach(t.head, uint32_t(from.frac * t.ms));
      }
      while (!todo.empty()) {
        auto [ms, n] = todo.top();
        todo.pop();
        if (ms > d[n]) {
          continue;
        }
        for (uint32_t k = first[n]; k < first[n + 1]; k++) {
          reach(out[k].head, ms + out[k].ms);
        }
      }
      for (int e = 0; e < ends; e++) {
        Snap to = pick();
        auto t0 = std::chrono::steady_clock::now();
        Drive v = drive(me, from, to);
        double secs = secondsSince(t0);
        Road b = road(to.road);
        uint64_t exact = NONE;
        if (d[b.tail] != NONE) {
          exact = d[b.tail] + uint32_t(to.frac * b.ms);
        }
        if (to.twin != NONE) {
          Road t = road(to.twin);
          if (d[t.tail] != NONE) {
            exact = std::min<uint64_t>(exact, d[t.tail] + uint32_t((1 - to.frac) * t.ms));
          }
        }
        std::lock_guard<std::mutex> hold(say);
        bool near = v.ms != NONE && exact != NONE && v.ms <= exact + 1;
        bool both = v.ms == NONE && exact == NONE;
        if ((!near && !both) || !v.good) {
          wrong++;
          printf("WRONG start %d end %d: NOMAD %u, exact %lu, joined %d\n", q, e, v.ms, (unsigned long)exact, v.good);
        }
        none += both;
        km += v.km;
        reads += v.find + v.unpack;
        routeSeconds += secs;
        if (v.find + v.unpack > most) {
          most = v.find + v.unpack;
          worst = v;
        }
      }
      std::lock_guard<std::mutex> hold(say);
      done++;
      if (done % 4 == 0) {
        printf("%d of %d starts, %.0f s\n", done.load(), starts, secondsSince(began));
        fflush(stdout);
      }
    }
  };
  std::vector<std::thread> pool;
  for (int i = 0; i < threads; i++) {
    pool.emplace_back(work);
  }
  for (auto &t : pool) {
    t.join();
  }
  int all = starts * ends;
  printf("%d routes from %d starts, %d wrong, %d with no way there\n", all, starts, wrong.load(), none.load());
  printf("average %.0f km and %lu card reads; worst %lu + %lu reads for %.0f km\n", km / all, (unsigned long)(reads / all), (unsigned long)worst.find, (unsigned long)worst.unpack, worst.km);
  return wrong != 0;
}

static int longOnes() {
  Router r;
  if (!openRoads(r)) {
    puts("The road file did not open");
    return 1;
  }
  struct Trip {
    const char *name;
    Point a, b;
    int least, most;                                    // km a sensible drive must lie between
  };
  static const Trip TRIPS[] = {
      {"Seattle to Miami", {47606200, -122332100}, {25761700, -80191800}, 5000, 5700},
      {"San Diego to Boston", {32715700, -117161100}, {42360100, -71058900}, 4600, 5200},
      {"Herndon VA to Los Angeles", {38969600, -77386100}, {34052200, -118243700}, 4100, 4600},
  };
  int bad = 0;
  for (auto &t : TRIPS) {
    Snap a, b;
    if (!r.snap(t.a, -1, a) || !r.snap(t.b, -1, b)) {
      printf("FAIL  %s: no road near an end\n", t.name);
      bad++;
      continue;
    }
    Drive d = drive(r, a, b);
    bool fine = d.ms != NONE && d.good && d.km > t.least && d.km < t.most;
    bad += !fine;
    printf("%s  %s: %.0f km (%.0f miles), %.1f h, %lu + %lu card reads, %u junctions searched\n", fine ? "ok  " : "FAIL", t.name, d.km, d.km / 1.609344, d.ms / 3.6e6, (unsigned long)d.find, (unsigned long)d.unpack, r.settled);
  }
  return bad != 0;
}

int main(int argc, char **argv) {
  if (argc < 3) {
    puts("test_card routes|long <roads.nmr or card.img> [starts] [ends] [threads]");
    return 2;
  }
  int f = open(argv[2], O_RDONLY);
  struct stat st;
  if (f < 0 || fstat(f, &st)) {
    puts("The file did not open");
    return 1;
  }
  diskSize = st.st_size;
  disk = (const uint8_t *)mmap(nullptr, diskSize, PROT_READ, MAP_SHARED, f, 0);
  if (disk == MAP_FAILED) {
    puts("The file could not be read");
    return 1;
  }
  std::string what = argv[1];
  auto n = [&](int i, int other) { return argc > i ? atoi(argv[i]) : other; };
  return what == "long" ? longOnes() : routes(n(3, 200), n(4, 10), n(5, 4));
}
