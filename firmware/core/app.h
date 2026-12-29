// NOMAD's screens and behaviour. Portable: the phone and the simulator both run exactly this.
#pragma once
#include <ctime>
#include "atlas_link.h"
#include "atlas_view.h"
#include "battery.h"
#include "calc.h"
#include "clock.h"
#include "fonts_big.h"
#include "compass.h"
#include "guide.h"
#include "look.h"
#include "mesh_client.h"
#include "friends.h"
#include "games.h"
#include "lock.h"
#include "places.h"
#include "plain_words.h"
#include "radio_config.h"
#include "scanner.h"
#include "tak.h"
#include "tilemap.h"
#include "ublox.h"
#include "update.h"
#include "wifi_manager.h"
namespace nomad {
struct Status { int battery = 100; bool charging = false; bool sdOk = true, mapOk = true, roadsOk = true; AtlasLink::State atlas = AtlasLink::UNPAIRED; std::string atlasName, atlasHost, atlasWifi, pairCode; bool hour24 = false; bool radioOk = true;
  bool wifiUp = false; std::string wifiName; TimeFrom timeFrom = NO_TIME; int millivolts = 0; bool batteryHigh = false; std::string batteryLeft, wifiChip, wifiChipNew; int chipUpdate = -1; };      // chipUpdate: percent done, 101 finished, -1 not running, -2 failed
// What the person chose on the Settings pages. The main program saves it and carries it out.
struct Choices {
  uint8_t brightness = 80;                              // percent
  uint16_t screenSecs = 60;                             // 0: never off
  uint8_t zone = 0;
  uint16_t batteryMah = 4000;
  bool openAtlas = true;                                // show ATLAS as soon as it is connected
  bool atlasTold = false;                               // the person has read whose radio ATLAS's page uses
  uint8_t look = 0, accent = 0;                         // LOOKS and ACCENTS in look.h
  uint8_t gpsSystems = GPS_USUAL, gpsMove = 0;          // in ublox.h
  uint8_t chessLevel = VERY_EASY, checkersLevel = VERY_EASY;                          // thinker.h, or A_FRIEND
  uint16_t snakeBest = 0, flappyBest = 0;
};
class App {
 public:
  Router &R; Navigator nav; TileMap &map; MeshClient &mesh; Fix fix; Status st; bool dirty = true; uint32_t now = 0, ms = 0;       // now = utc seconds, ms = running milliseconds; the main loop keeps both fresh
  std::function<void(bool)> onAtlasPair; std::function<void()> onAtlasForget; std::function<void(const char *)> onTurn;    // a turn is coming up
  Compass compass; Facing face; std::function<void(bool)> onL5; bool useL5 = true;
  enum Screen : uint8_t { MAP, SEARCH, MSGS, CHAT, PEOPLE, ATLAS, GPS, PLACES, HOME, SETTINGS, S_WIFI, S_NETWORK, S_ATLAS, S_RADIO, S_CHANNEL, S_QR, S_ADVANCED, S_SECTION, S_SAVE, S_DISPLAY, S_TIME, S_BATTERY, S_ABOUT, S_LICENSES, S_RESET, CALC, CALC_PAST, SCAN, SCAN_ITEM, SCAN_HELP, S_CHIP, S_UPDATE, S_TAK, S_LOOK, S_FLAGS, S_WORDS, S_SHARE, S_FRIEND, S_LOCK, S_CODE, GAMES, GAME_SETUP, CHESS, CHECKERS, SNAKE, FLAPPY, VIEW, ENTRY, CHOOSE, CONFIRM } screen = MAP; bool night = true;
  App(Router &r, TileMap &m, MeshClient &c) : R(r), nav(r), map(m), mesh(c) { view.zoom = 13; }
  View view; bool follow = true;
  Choices set; std::function<void()> onSettings, onReset; RadioConfig *radio = nullptr; WifiManager *wifi = nullptr;
  Battery power; bool lit = true; std::function<void()> onBatteryLow, onBatteryEmpty;       // lit: the screen is on
  Scanner scan; std::function<void()> onChipUpdate;
  UpdateNews up;                                        // a new version of NOMAD: what its task said last
  std::string upUndone;                                 // the version that did not start properly, after NOMAD went back
  std::function<void()> onUpdateLook, onUpdateInstall;  // empty: this build has no release key
  std::string updateBlocked() const;                    // why not now, or nothing
  Tak tak;                                              // ATAK: its people and messages
  std::function<void()> onTak;                          // tak.me changed: save it and tell the network task
  std::function<void(const std::string &host, const std::string &user, const std::string &pass)> onTakSignIn;
  std::function<void(bool)> onTakAnswer;                // is this the right server?
  void takNews(const std::vector<TakIn> &in, const std::vector<std::pair<uint32_t, bool>> &sent, const TakNews &n);
  Places places;                                        // saved by the person
  std::function<bool()> onPlaces;                       // they changed: keep them. False when that did not work
  void show(Point at, const std::string &name, const std::string &about = "", float zoom = 15);          // a pin on the map, with what to do there
  void show(const SavedPlace &s);
  AtlasView *view_ = nullptr;
  int viewPainted = 0;                                  // how many rows of ATLAS's picture are in this screen buffer
  bool finger(int x, int y, bool down);
  // ---- inputs
  std::string calcShown() const { return !sumError_.empty() ? sumError_ : summed_ ? Calc::show(answer_) : ""; }
  size_t calcPast() const { return sums_.size(); }
  void onBattery(int millivolts);                       // the average of the last five seconds
  void onFix(const Fix &f) { bool was = fix.valid; fix = f; if (!f.valid) { dirty |= was; return; } if (f.utc) now = f.utc; turned(); if (nav.active && nav.update(f)) { char keep[96]; snprintf(keep, 96, "%s", nav.destName); if (!nav.start(pt(f), f.course, nav.dest, keep)) toast("No route from here"); else toast("Rerouting"); } if (nav.active) { prompt(); if (nav.arrived) { toast("You have arrived"); if (onTurn) onTurn("You have arrived"); nav.stop(); } } dirty = true; }
  // Raw motion and compass readings, 20 times a second. Returns true when setup has just finished and should be saved.
  bool onMotion(V3 a, V3 m) {
    auto was = compass.step; int pw = compass.progress(); bool done = compass.feed(a, m); if (done) toast("Compass is ready"); if (compass.step != was || compass.progress() != pw) dirty = true; if (screen == GPS && ms - turnedMs_ > 500) turnedMs_ = ms, dirty = true;
    if (ms - turnedMs_ > 200) turned(); return done;
  }
  void turned() { float d = face.update(ms, fix, compass); if ((d < 0) != (shown_ < 0) || (d >= 0 && fabs(turnAngle(shown_, d)) > 4)) { shown_ = d; turnedMs_ = ms; if (screen == MAP) dirty = true; } }
  void tick() { if (nav.active && !nav.complete) { nav.loadMore(200); dirty = true; } if (toastOn_ && ms - toastAt_ > 4000) toastOn_ = false, dirty = true; wifiTick(); radioTick(); scanTick(); viewTick(); findTick(); lockTick(); gameTick(); }
  void go(Point to, const char *name) { if (!fix.valid) { toast("Waiting for GPS"); return; } snprintf(pend_, 96, "%s", name); if (!nav.start(pt(fix), fix.course, to, pend_)) { toast("No road route to there"); return; } spoken_ = -1; follow = true; view.zoom = 16; screen = MAP; pin_.on = false; dirty = true; }
  bool finding() const { return finding_; }
  void open(Screen s) { trail_.push_back({screen, scroll_}); screen = s; scroll_ = 0; dirty = true; }
  void toast(const char *s) { snprintf(toast_, 80, "%s", s); toastOn_ = true; toastAt_ = ms; dirty = true; }
  void action() { if (lock.locked) return; if (screen == MAP) follow = true, pin_.on = false; else screen = MAP, trail_.clear(); dirty = true; }                         // the lower side button
  void drag(int dx, int dy) { if (lock.locked) return; if (screen == SNAKE) { swipe(dx, dy); return; } if (screen == MAP) { View v = scene(); double la, lo; TileMap::unproject(v, v.r.x + v.r.w * v.ax - dx, v.r.y + v.r.h * v.ay - dy, la, lo); view = v; view.lat = la; view.lon = lo; follow = false; dirty = true; } else scroll_ = std::max(0, scroll_ + (screen == CHAT ? dy : -dy)), dirty = true; }
  void pinch(float dz) { if (lock.locked) return; view.zoom = std::clamp(view.zoom + dz, 4.0, 19.0); dirty = true; }                                 // ATLAS's range: 4 to 19
  void tap(int x, int y) { for (size_t i = hits_.size(); i-- > 0;) if (hits_[i].r.has(x, y)) { auto f = hits_[i].f; f(); dirty = true; return; } }
  void longPress(int x, int y) {
    if (lock.locked || screen != MAP || nav.active || y < 104 || y >= cardTop()) {                       // only on the map itself, not on what lies over it
      return;
    }
    double la, lo;
    TileMap::unproject(scene(), x, y, la, lo);
    const Point at{int32_t(la * 1e6), int32_t(lo * 1e6)};
    show(at, spotName(at), "", view.zoom);
  }
  // ---- drawing. Returns false while map tiles are still loading.
  bool draw(Gfx &g) { wear(g); hits_.clear(); dirty = false; bool done = true; bar_ = g.H - 74; if (lock.locked) { drawLock(g); statusBar(g); return true; } switch (screen) { case MAP: done = drawMap(g); break; case SEARCH: drawSearch(g); break; case MSGS: drawMsgs(g); break; case CHAT: drawChat(g); break; case PEOPLE: drawPeople(g); break; case ATLAS: drawAtlas(g); break; case GPS: drawGps(g); break; case VIEW: drawView(g); break; default: drawMore(g); } statusBar(g); if (screen != CHAT && screen != SEARCH && screen != ENTRY && screen != VIEW) tabs(g); if (toastOn_) { int w = Gfx::width(F16, toast_) + 44; int y = screen == MAP && cardTop() < bar_ ? cardTop() - 60 : bar_ - 150; g.round((g.W - w) / 2, y, w, 46, 23, 0xF2F5F8); g.textC(g.W / 2, y + 11, toast_, F16, INK); } if (!done) dirty = true; return done; }
  uint32_t chatWith = BROADCAST; int chatChannel = 0; std::string draft, query;
  bool chatTak = false;                                 // chatWith is somebody on ATAK, not on the mesh radio
  void openChat(bool isTak, uint32_t who, int channel = 0);
  Friends friends{mesh};                                // who gets this NOMAD's position, one by one
  int friendsGroup() const;
  void makeGroup();
  void stopSharing();
  Lock lock;                                            // while it is locked, nothing but drawLock() is drawn or can be touched
  void lockNow();
  std::function<void()> onThink;                        // wake the background task that calls think(). Without it, the computer thinks right here
  uint32_t think() {                                    // returns how many positions it looked at
    mind_.run();
    return mind_.nodes;
  }
  bool quick() const;                                   // a game that needs more pictures a second

 private:
  friend struct Pages;                                  // the simulator, which takes a picture of every page
  struct Hit { Rect r; std::function<void()> f; }; std::vector<Hit> hits_; char toast_[80] = "", pend_[96] = ""; bool toastOn_ = false; uint32_t toastAt_ = 0; int scroll_ = 0, spoken_ = -1, spokenAt_ = 0, bar_ = 726; Router::Place found_[8]; int nFound_ = 0; std::string foundFor_ = "\x01"; bool shift_ = true; int keys_ = 0; bool steps_ = false;
  static constexpr Color ORANGE = 0xFFA45C, BLUE = 0x35B6F2, GREEN = 0x62E0A4, RED = 0xFF908B, GOLD = 0xFFC83D, INK = 0x101014, WARM = 0x4A2A10, WARMTXT = 0xFFC08A;     // these mean something, so they stay the same in every look
  static inline Color BG, CARD, LINE, TXT, DIM, NAV, ACCENT, SOFT, SOFTTXT, MINE, OFF, DEEP;                                                                                // these come with the look: see wear()
  static inline Backdrop back_;
  void wear(Gfx &g);                                    // puts on the chosen look
  void ground(Gfx &g) { g.picture(back_.calm.data()); } // an empty page
  void card(Gfx &g, int x, int y, int w, int h, float r = 18, int ends = 3) { g.glass(x, y, w, h, r, CARD, ends); }
  void overMap(Gfx &g, int x, int y, int w, int h, float r) { g.frost(x, y, w, h, r, BG, night ? 21 : 27); }
  uint32_t turnedMs_ = 0; float shown_ = -1;
  // Is the dot drawn on the road line, or exactly where the GPS says? On foot with a precise fix: always the real spot. Driving: on the road unless clearly off it.
  bool onRoad() const { if (!nav.active) return false; if (fix.accM < 0) return nav.offM < 40; return face.driving && nav.offM < std::clamp(8 + 2.5f * fix.accM, 12.f, 40.f); }
  static void feet(float m, char *o, size_t n) { snprintf(o, n, "%d ft", std::max(1, int(m * 3.28084f + .5f))); }
  static Point pt(const Fix &f) { return {int32_t(lround(f.lat * 1e6)), int32_t(lround(f.lon * 1e6))}; }
  void hit(Rect r, std::function<void()> f) { hits_.push_back({r, std::move(f)}); }
  void prompt() { double m = nav.toNextM(); int s = nav.nextStep; if (s >= (int)nav.steps.size()) return; double v = std::max(6.0, fix.kmh / 3.6); int stage = m < v * 6 + 15 ? 2 : m < v * 25 + 60 ? 1 : 0; if (s != spoken_) spoken_ = s, spokenAt_ = 0; if (stage > spokenAt_) { spokenAt_ = stage; char t[160], d[20], o[200]; stepText(nav.steps[s], t, 160); if (stage == 1) distText(m, d, 20), snprintf(o, 200, "In %s, %s", d, t); else snprintf(o, 200, "%s", t); if (onTurn) onTurn(o); if (screen == VIEW) toast(o); } }
  void clock(uint32_t t, char *o, size_t n) { clockText(t, st.hour24, o, n); }
  View scene() { View v = view; v.r = {0, 0, 480, 800}; if (follow && (fix.valid || nav.active)) { if (nav.active && nav.line.size()) { Point h = onRoad() || !fix.valid ? nav.here() : pt(fix); v.lat = h.lat * 1e-6; v.lon = h.lon * 1e-6; v.rot = -nav.headingHere() * M_PI / 180; v.ay = .66f; } else { v.lat = fix.lat; v.lon = fix.lon; v.rot = 0; v.ay = .5f; } } else if (!follow) { v.ax = view.ax; v.ay = view.ay; } return v; }
  static void arrow(Gfx &g, Turn t, float x, float y, float s, Color c, int exitNo = 0) {                // 1-unit glyph scaled to s
    auto P = [&](float a, float b) { return V2{x + a * s, y + b * s}; }; float w = s * .13f; auto head = [&](V2 tip, float ang) { for (float d : {2.5f, -2.5f}) g.line(tip, {tip.x + cosf(ang + d) * s * .3f, tip.y + sinf(ang + d) * s * .3f}, w, c); };
    if (t == T_ARRIVE) { g.ring(x + s * .5f, y + s * .4f, s * .24f, w, c); g.line(P(.5f, .66f), P(.5f, .95f), w, c); return; } if (t == T_ROUNDABOUT) { g.ring(x + s * .5f, y + s * .42f, s * .27f, w, c); g.line(P(.5f, .7f), P(.5f, .98f), w, c); if (exitNo) { char b[4]; snprintf(b, 4, "%d", exitNo); g.textC(int(x + s * .5f), int(y + s * .42f - F20.line / 2), b, F20, c); } return; }
    if (t == T_UTURN) { g.line(P(.7f, .95f), P(.7f, .3f), w, c); g.line(P(.7f, .3f), P(.5f, .12f), w, c); g.line(P(.5f, .12f), P(.3f, .3f), w, c); g.line(P(.3f, .3f), P(.3f, .7f), w, c); head(P(.3f, .74f), M_PI / 2); return; }
    bool L = t == T_SLIGHT_L || t == T_LEFT || t == T_SHARP_L || t == T_RAMP_L; float m = L ? -1 : 1; auto Q = [&](float a, float b) { return P(.5f + m * a, b); }; if (t == T_STRAIGHT || t == T_DEPART) { g.line(P(.5f, .95f), P(.5f, .08f), w, c); head(P(.5f, .05f), -M_PI / 2); return; }
    if (t == T_SLIGHT_L || t == T_SLIGHT_R || t == T_RAMP_L || t == T_RAMP_R || t == T_MERGE) { g.line(Q(-.12f, .95f), Q(-.12f, .55f), w, c); g.line(Q(-.12f, .55f), Q(.25f, .14f), w, c); head(Q(.27f, .12f), L ? -M_PI * .73f : -M_PI * .27f); return; }
    if (t == T_SHARP_L || t == T_SHARP_R) { g.line(Q(-.2f, .95f), Q(-.2f, .25f), w, c); g.line(Q(-.2f, .25f), Q(.28f, .62f), w, c); head(Q(.3f, .64f), L ? M_PI * .8f : M_PI * .2f); return; } g.line(Q(-.2f, .95f), Q(-.2f, .36f), w, c); g.line(Q(-.2f, .36f), Q(.32f, .36f), w, c); head(Q(.36f, .36f), L ? M_PI : 0);
  }
  void puck(Gfx &g, V2 p, double course, float rot) { if (course < 0) { g.circle(p.x, p.y, 22, BLUE, 8); g.circle(p.x, p.y, 11, 0xFFFFFF); g.circle(p.x, p.y, 8, BLUE); return; } float a = course * M_PI / 180 + rot - M_PI / 2; auto P = [&](float r, float d) { return V2{p.x + cosf(a + d) * r, p.y + sinf(a + d) * r}; }; g.circle(p.x, p.y, 27, BG, 24); g.ring(p.x, p.y, 27, 3, ACCENT); g.polygon({P(18, 0), P(16, 2.45f), P(6, M_PI), P(16, -2.45f)}, {4}, 0xFFFFFF); }
  void icon(Gfx &g, int k, float x, float y, Color c) { float w = 2.6f; switch (k) { case 0: g.polygon({{x, y - 11}, {x + 9, y + 11}, {x, y + 6}, {x - 9, y + 11}}, {4}, c); break; case 1: g.round(x - 12, y - 10, 24, 17, 5, c); g.polygon({{x - 6, y + 5}, {x + 3, y + 5}, {x - 6, y + 13}}, {3}, c); break; case 2: g.circle(x, y - 5, 5.5f, c); g.round(x - 10, y + 3, 20, 10, 5, c); break; case 3: g.line({x - 9, y + 10}, {x, y - 10}, w, c); g.line({x, y - 10}, {x + 9, y + 10}, w, c); g.line({x - 5, y + 3}, {x + 5, y + 3}, w, c); break; case 4: g.ring(x - 2, y - 2, 7, w, c); g.line({x + 4, y + 4}, {x + 10, y + 10}, w, c); break; case 5: g.line({x - 7, y - 7}, {x + 7, y + 7}, w, c); g.line({x - 7, y + 7}, {x + 7, y - 7}, w, c); break; case 6: g.ring(x, y, 7, w, c); g.circle(x, y, 2.5f, c); for (float a : {0.f, 1.5708f, 3.1416f, 4.7124f}) g.line({x + cosf(a) * 8, y + sinf(a) * 8}, {x + cosf(a) * 12, y + sinf(a) * 12}, w, c); break; case 11: g.polygon({{x, y - 11}, {x + 12, y}, {x + 8, y}, {x + 8, y + 10}, {x - 8, y + 10}, {x - 8, y}, {x - 12, y}}, {7}, c); break;  case 7: g.line({x - 8, y}, {x + 8, y}, w, c); g.line({x, y - 8}, {x, y + 8}, w, c); break; case 8: g.line({x - 8, y}, {x + 8, y}, w, c); break; case 9: g.line({x + 4, y - 8}, {x - 5, y}, w, c); g.line({x - 5, y}, {x + 4, y + 8}, w, c); break; case 10: g.polygon({{x - 10, y - 9}, {x + 12, y}, {x - 10, y + 9}, {x - 5, y}}, {4}, c); break; default: bigIcon(g, k, x, y, c); } }
  void button(Gfx &g, int x, int y, int k, std::function<void()> f, bool lit = false) { if (lit) g.circle(x, y, 27, ACCENT); else overMap(g, x - 27, y - 27, 54, 54, 27); icon(g, k, x, y, lit ? INK : TXT); hit({x - 32, y - 32, 64, 64}, std::move(f)); }
  void statusBar(Gfx &g) {                             // time on the left; GPS, mesh radio, Wi-Fi or ATLAS, and battery on the right
    bool m = screen == MAP && !lock.locked;
    if (m) {
      overMap(g, 0, 0, g.W, 34, 0);
    }
    char b[24], q[16];
    if (now) {
      clock(now, b, 24);
    } else {
      snprintf(b, 24, "--:--");
    }
    g.text(16, 8, b, F13, TXT);
    int x = g.W - 16;
    snprintf(b, 24, st.battery < 0 ? "--" : "%d%%", st.battery);
    x -= Gfx::width(F13, b);
    g.text(x, 8, b, F13, st.battery >= 0 && st.battery <= 15 ? RED : TXT);
    x -= 34;
    g.round(x, 11, 25, 13, 3, DIM);
    g.round(x + 2, 13, 21, 9, 2, BG);
    g.rect(x + 25, 15, 2, 5, DIM);
    g.rect(x + 3, 14, std::max(0, 19 * st.battery / 100), 7, st.charging ? GREEN : st.battery <= 15 ? RED : TXT);
    auto label = [&](const char *t, Color c) {
      x -= Gfx::width(F13, t) + 14;
      g.text(x, 8, t, F13, c);
    };
    bool atlas = st.atlas == AtlasLink::ONLINE;
    label(atlas ? "ATLAS" : "Wi-Fi", atlas || st.wifiUp ? ACCENT : OFF);
    label("Mesh", st.radioOk ? GREEN : OFF);
    if (fix.valid && fix.accM > 0) {
      feet(fix.accM, q, 16);
      snprintf(b, 24, "GPS %s", q);
    } else {
      snprintf(b, 24, "%d sats", fix.sats);
    }
    label(b, fix.valid ? GREEN : ORANGE);
    if (m) {
      hit({x - 20, 0, Gfx::width(F13, b) + 40, 48}, [this] { open(GPS); });
    }
  }
  void tabs(Gfx &g) {
    static const char *NAMES[] = {"Home", "Map", "Messages", "People", "ATLAS"};
    static const int ICONS[] = {11, 0, 1, 2, 3};
    static const Screen TO[] = {HOME, MAP, MSGS, PEOPLE, ATLAS};
    if (screen == MAP) {
      overMap(g, 10, bar_ + 2, g.W - 20, 64, 24);
    } else {
      card(g, 10, bar_ + 2, g.W - 20, 64, 24);
    }
    for (int i = 0; i < 5; i++) {
      int x = 56 + i * 92;
      Screen s = TO[i];
      bool on = screen == s || (s == HOME && screen >= SETTINGS);
      Color c = on ? ACCENT : DIM;
      if (on) {
        g.round(x - 43, bar_ + 6, 86, 56, 20, ACCENT, 5);
      }
      icon(g, ICONS[i], x, bar_ + 23, c);
      g.textC(x, bar_ + 40, NAMES[i], F13, c);
      if (int unread = s == MSGS ? mesh.unread() + tak.unread() : 0) {
        g.circle(x + 13, bar_ + 15, 9, RED);
        char b[4];
        snprintf(b, 4, "%d", std::min(99, unread));
        g.textC(x + 13, bar_ + 6, b, F13, INK);
      }
      hit({x - 46, bar_, 92, 74}, [this, s] {
        screen = s == ATLAS && view_ && st.atlas == AtlasLink::ONLINE && viewNews_.refused != 404 ? VIEW : s;
        scroll_ = 0;
        trail_.clear();
      });
    }
  }
  bool drawMap(Gfx &g) {
    View v = scene(); v.r = {0, 0, g.W, g.H}; const Theme &T = night ? NIGHT : DAY; bool done = map.draw(g, v, T, nav.active ? &nav.line : nullptr, !night);
    drawPlacesOnMap(g, v);                              // under the people
    for (auto &n : mesh.nodes) if (n.hasPos && n.num != mesh.me) { V2 p = TileMap::project(v, n.lat, n.lon); if (p.x < -20 || p.y < 30 || p.x > g.W + 20 || p.y > bar_) continue; std::string s = n.shortName.empty() ? "?" : n.shortName; const Color c = n.sharedUntil ? ACCENT : GREEN; int w = Gfx::width(F13, s.c_str()) + 18; g.circle(p.x, p.y, 6, c); g.round(int(p.x - w / 2), int(p.y - 35), w, 24, 12, c); g.textC(p.x, p.y - 33, s.c_str(), F13, INK); uint32_t id = n.num; hit({int(p.x) - 30, int(p.y) - 40, 60, 56}, [this, id] { openChat(false, id); }); }
    drawTakOnMap(g, v);
    if (nav.active) { V2 e = TileMap::project(v, nav.dest.lat * 1e-6, nav.dest.lon * 1e-6); g.circle(e.x, e.y, 13, 0xFFFFFF); g.circle(e.x, e.y, 9, RED); } if (fix.valid) { bool road = onRoad(); Point h = road && follow ? nav.here() : pt(fix); V2 at = TileMap::project(v, h.lat * 1e-6, h.lon * 1e-6); if (!road && fix.accM > 0) { V2 n = TileMap::project(v, h.lat * 1e-6 + fix.accM / 111320, h.lon * 1e-6); float r = hypotf(n.x - at.x, n.y - at.y); if (r > 30 && r < 400) g.circle(at.x, at.y, r, BLUE, 5); } puck(g, at, road ? nav.headingHere() : shown_ >= 0 ? shown_ : fix.course, v.rot); }
    int right = g.W - 42, by = nav.active ? bar_ - 138 : cardTop() - 50; button(g, right, by, 6, [this] { follow = true; view.zoom = nav.active ? 16 : 14; }, !follow); button(g, right, by - 68, 8, [this] { pinch(-1); }); button(g, right, by - 130, 7, [this] { pinch(1); });
    if (nav.active && nav.nextStep < nav.steps.size()) { const Step &s = nav.steps[nav.nextStep]; char d[20], t[160]; distText(nav.toNextM(), d, 20); g.round(12, 44, g.W - 24, 118, 22, NAV); arrow(g, s.turn, 30, 62, 76, TXT, s.exitNo); g.text(126, 54, d, F44, TXT); stepText(s, t, 160); g.textFit(126, 116, g.W - 156, s.road[0] ? s.road : t, F20, SOFTTXT); hit({12, 44, g.W - 24, 118}, [this] { steps_ = !steps_; });
      if (nav.nextStep + 1 < nav.steps.size() && !steps_) { const Step &n = nav.steps[nav.nextStep + 1]; if (n.atM - s.atM < 400) { overMap(g, 12, 168, 128, 40, 14); g.text(26, 178, "Then", F16, DIM); arrow(g, n.turn, 86, 174, 28, TXT); } }
      if (steps_) { int y = 170; g.round(12, y, g.W - 24, 60 * std::min<int>(6, nav.steps.size() - nav.nextStep - 1) + 12, 18, BG); for (size_t i = nav.nextStep + 1; i < nav.steps.size() && i < nav.nextStep + 7; i++, y += 60) { arrow(g, nav.steps[i].turn, 30, y + 14, 36, TXT, 0); stepText(nav.steps[i], t, 160); g.textFit(84, y + 11, g.W - 200, t, F16, TXT); distText(nav.steps[i].atM - nav.doneM, d, 20); g.text(g.W - 32 - Gfx::width(F16, d), y + 11, d, F16, DIM); } }
      int y = bar_ - 90; g.round(10, y, g.W - 20, 86, 24, BG); char a[24], b[40]; uint32_t rem = nav.remainingMs() / 60000; clock(now + nav.remainingMs() / 1000, a, 24); g.text(28, y + 9, a, F28, TXT); distText(nav.totalM - nav.doneM, d, 20); if (rem < 60) snprintf(b, 40, "%u min  /  %s", (unsigned)rem, nav.complete ? d : "..."); else snprintf(b, 40, "%u h %02u min  /  %s", (unsigned)(rem / 60), (unsigned)(rem % 60), nav.complete ? d : "..."); g.text(28, y + 50, b, F16, DIM); g.round(g.W - 122, y + 19, 92, 48, 24, RED); g.textC(g.W - 76, y + 31, "End", F16, INK); hit({g.W - 116, y, 116, 88}, [this] { nav.stop(); steps_ = false; view.zoom = 14; follow = true; });
    } else { overMap(g, 12, 44, g.W - 24, 56, 28); icon(g, 4, 42, 72, TXT); g.text(66, 60, "Where to?", F20, TXT); hit({12, 44, g.W - 24, 56}, [this] { screen = SEARCH; query.clear(); shift_ = true; keys_ = 0; }); if (!fix.valid) { const char *m = "Searching for GPS. Go outside."; g.round(12, 108, Gfx::width(F16, m) + 32, 40, 20, WARM); g.text(28, 118, m, F16, WARMTXT); } }
    if (!nav.active && pin_.on) {
      drawPin(g, v);
      drawPinCard(g);
    }
    if (!st.mapOk) g.textC(g.W / 2, 330, "No map on the card", F20, ORANGE); return done;
  }
  void header(Gfx &g, const char *t, bool arrow = false) { ground(g); if (arrow) { icon(g, 9, 28, 66, TXT); hit({0, 36, 64, 60}, [this] { back(); }); } g.textFit(arrow ? 56 : 20, 48, g.W - 90, t, F28, TXT); }
  // Three pages of keys: letters, numbers, symbols. Together they hold every printable ASCII character, because Wi-Fi passwords use them all.
  void keyboard(Gfx &g, int y, std::string &s, const char *ok, std::function<void()> done) {
    static const char *ROWS[3][3] = {
        {"qwertyuiop", "asdfghjkl", "zxcvbnm"},
        {"1234567890", "-/:;()$&@", ".,?!'#+"},
        {"[]{}<>\\|_=", "%*^~\"`", ".,?!'-@"},
    };
    std::string *t = &s;
    g.rect(0, y, g.W, g.H - y, DEEP);
    for (int r = 0; r < 3; r++) {
      const char *row = ROWS[keys_][r];
      int n = strlen(row);
      int x0 = (g.W - n * 48) / 2;
      int yy = y + 8 + r * 58;
      for (int i = 0; i < n; i++) {
        int x = x0 + i * 48;
        char c = row[i];
        if (keys_ == 0 && shift_) {
          c = toupper(c);
        }
        char b[2] = {c, 0};
        g.round(x + 2, yy, 44, 51, 10, CARD);
        g.textC(x + 24, yy + 11, b, F20, TXT);
        hit({x, yy - 3, 48, 58}, [this, c, t] {
          if (t->size() < 200) {
            *t += c;
          }
          shift_ = false;
        });
      }
    }
    int yy = y + 124;                                    // beside the third row: shift or the other symbols, and backspace
    g.round(6, yy, 62, 51, 10, shift_ && keys_ == 0 ? TXT : LINE);
    g.textC(37, yy + 13, keys_ == 0 ? "Aa" : keys_ == 1 ? "#+=" : "123", F16, shift_ && keys_ == 0 ? INK : TXT);
    hit({0, yy - 3, 70, 58}, [this] {
      if (keys_ == 0) {
        shift_ = !shift_;
      } else {
        keys_ = 3 - keys_;
      }
    });
    g.round(g.W - 68, yy, 62, 51, 10, LINE);
    icon(g, 9, g.W - 37, yy + 25, TXT);
    hit({g.W - 70, yy - 3, 70, 58}, [t] {
      if (!t->empty()) {
        t->pop_back();
      }
    });
    yy += 58;                                            // bottom row
    g.round(6, yy, 84, 51, 10, LINE);
    g.textC(48, yy + 13, keys_ ? "abc" : "123", F16, TXT);
    hit({0, yy, 94, 58}, [this] { keys_ = keys_ ? 0 : 1; });
    g.round(98, yy, 260, 51, 10, CARD);
    g.textC(228, yy + 13, "space", F16, DIM);
    hit({94, yy, 268, 58}, [t] {
      if (t->size() < 200) {
        *t += ' ';
      }
    });
    g.round(366, yy, 108, 51, 10, ACCENT);
    g.textC(420, yy + 13, ok, F16, INK);
    hit({362, yy, 118, 58}, std::move(done));
  }
  void drawSearch(Gfx &g) {
    ground(g); icon(g, 9, 28, 72, TXT); hit({0, 40, 60, 64}, [this] { screen = MAP; }); card(g, 60, 46, g.W - 72, 54, 27); int e = g.textFit(82, 60, g.W - 130, query.empty() ? "City, street or place" : query.c_str(), F20, query.empty() ? DIM : TXT); if (query.size()) g.rect(e + 2, 60, 2, 26, ACCENT);
    int kb = g.H - 240; Point me = fix.valid ? pt(fix) : Point{int32_t(view.lat * 1e6), int32_t(view.lon * 1e6)}; double la, lo; if (query != foundFor_) { foundFor_ = query; finding_ = query.size() > 1; if (finding_) R.find(query.c_str(), me); else nFound_ = 0; goFound_ = false; } int y = 112; auto row = [&](const char *t, const char *s, const char *r, Color dot, std::function<void()> f) { if (y + 60 > kb) return; g.circle(32, y + 28, 7, dot); g.textFit(58, y + 6, g.W - 170, t, F16, TXT); g.text(58, y + 31, s, F13, DIM); g.text(g.W - 20 - Gfx::width(F16, r), y + 16, r, F16, DIM); g.rect(58, y + 59, g.W - 78, 1, LINE); hit({0, y, g.W, 60}, std::move(f)); y += 60; };
    for (auto &s : savedFor(query)) {
      char d[20];
      distText(distM(me, s.at), d, 20);
      row(s.title().c_str(), s.kind == SavedPlace::OTHER ? "Saved" : s.name.c_str(), d, GOLD, [this, s] { show(s); });
    }
    if (query.empty()) {
      const std::string count = places.all.empty() ? "" : std::to_string(places.all.size());
      row("Saved places", places.all.empty() ? "None yet" : "All of them, nearest first", count.c_str(), GOLD, [this] { open(PLACES); });
    }
    if (typedPoint(la, lo)) { Point p{int32_t(la * 1e6), int32_t(lo * 1e6)}; row(query.c_str(), "Coordinates", "", BLUE, [this, p] { show(p, query, "Coordinates"); }); }
    for (int i = 0; i < nFound_; i++) { static const char *K[] = {"City or area", "Street", "Place", "Outdoors"}; auto &p = found_[i]; char d[20]; distText(p.km * 1000, d, 20); row(p.label, p.house ? "Address" : p.kind == P_STREET && foundNumber_ ? R.houses.ready() ? "Street. The number was not found" : "Street. The card has no house numbers" : K[p.kind & 3], d, p.kind == P_CITY ? ORANGE : p.kind == P_NATURE ? GREEN : BLUE, [this, i] { Router::Place q = found_[i]; show(q.at, q.label, q.house ? "Address" : K[q.kind & 3], q.kind == P_CITY ? 12 : 15); }); }
    if (query.empty()) for (auto &n : mesh.nodes) if (n.hasPos && n.num != mesh.me) { char d[20]; Point p{int32_t(n.lat * 1e6), int32_t(n.lon * 1e6)}; distText(distM(me, p), d, 20); std::string nm = mesh.nameOf(n.num); row(nm.c_str(), "Shared their position on the mesh", d, GREEN, [this, p, nm] { show(p, nm); }); } else; else if (y == 112 && !finding_ && query.size() > 2) g.textC(g.W / 2, 170, "Nothing on the card by that name", F16, DIM);
    if (query.empty()) {
      for (auto &t : tak.people) {
        if (t.hasPos && tak.fresh(t, now)) {
          char d[20];
          Point p{int32_t(t.lat * 1e6), int32_t(t.lon * 1e6)};
          distText(distM(me, p), d, 20);
          std::string name = t.name;
          row(name.c_str(), "Shares their position on ATAK", d, takColor(t.team), [this, p, name] { show(p, name); });
        }
      }
    }
    keyboard(g, kb, query, "Go", [this] { searchGo(); });
  }
  bool typedPoint(double &la, double &lo) const { return sscanf(query.c_str(), "%lf , %lf", &la, &lo) == 2 && fabs(la) <= 90 && fabs(lo) <= 180; }
  // Saved places for the top of the search: Home and Work before anything is typed, then those with the typed text in their name.
  std::vector<SavedPlace> savedFor(const std::string &text) const {
    if (!text.empty()) {
      return places.matching(text, 3);
    }
    std::vector<SavedPlace> some;
    for (auto kind : {SavedPlace::HOME, SavedPlace::WORK}) {
      if (const SavedPlace *s = places.find(kind)) {
        some.push_back(*s);
      }
    }
    return some;
  }
  void searchGo() {                                     // directions to the first one in the list, without looking at it first
    if (query.empty()) {
      return;
    }
    const std::vector<SavedPlace> saved = savedFor(query);
    double la, lo;
    if (!saved.empty()) {
      go(saved[0].at, saved[0].title().c_str());
    } else if (typedPoint(la, lo)) {
      go({int32_t(la * 1e6), int32_t(lo * 1e6)}, "Coordinates");
    } else if (finding_) {
      goFound_ = true;
    } else if (nFound_) {
      const Router::Place q = found_[0];
      go(q.at, q.label);
    }
  }
  std::string ago(uint32_t t) { int s = now > t ? now - t : 0; char b[24]; if (!t) return ""; if (s < 60) return "now"; if (s < 3600) snprintf(b, 24, "%d min", s / 60); else if (s < 86400) snprintf(b, 24, "%d h", s / 3600); else snprintf(b, 24, "%d d", s / 86400); return b; }
  void gpsChanged() {                                   // save it and send it to the receiver
    if (onSettings) {
      onSettings();
    }
    if (onL5) {
      onL5(useL5);
    }
  }
  void drawGps(Gfx &g);                                 // in screens_gps.h: opened by tapping the accuracy at the top of the map
  static std::vector<std::string> wrap(const std::string &s, const Font &f, int w) { std::vector<std::string> o; std::string l; size_t i = 0; while (i < s.size()) { size_t j = s.find(' ', i); if (j == std::string::npos) j = s.size(); std::string wd = s.substr(i, j - i), t = l.empty() ? wd : l + " " + wd; if (Gfx::width(f, t.c_str()) > w && !l.empty()) o.push_back(l), l = wd; else l = t; while (Gfx::width(f, l.c_str()) > w) { size_t k = l.size(); while (k > 1 && Gfx::width(f, l.substr(0, k).c_str()) > w) k--; o.push_back(l.substr(0, k)); l = l.substr(k); } i = j + 1; } o.push_back(l); return o; }
  void drawAtlas(Gfx &g) {
    header(g, "Atlas"); bool on = st.atlas == AtlasLink::ONLINE, un = st.atlas == AtlasLink::UNPAIRED, wait = st.atlas == AtlasLink::WAIT_APPROVAL; card(g, 12, 100, g.W - 24, 230, 22); float cx = g.W / 2.f; for (int i = 0; i < 3; i++) g.ring(cx, 172, 20 + i * 16, 3, on ? ACCENT : LINE, 32 - i * 9); g.circle(cx, 172, 10, on ? ACCENT : OFF); g.textC(cx, 236, un ? "Not connected" : wait ? "Allow NOMAD on Atlas" : on ? "Connected" : "Looking for Atlas", F20, TXT); g.textC(cx, 268, un ? "Maps and messages work without it" : wait ? "Check that the code matches" : st.atlasName.c_str(), F16, DIM); if (wait) g.textC(cx, 288, st.pairCode.c_str(), F28, ACCENT); else if (!un) g.textC(cx, 294, st.atlasHost.c_str(), F13, ACCENT); int y = 346; auto row = [&](const char *a, const std::string &b, Color c) { g.text(24, y + 15, a, F16, DIM); g.text(g.W - 24 - Gfx::width(F16, b.c_str()), y + 15, b.c_str(), F16, c); g.rect(24, y + 51, g.W - 48, 1, LINE); y += 52; };
    if (un) { g.round(12, 350, g.W - 24, 62, 31, ACCENT); g.textC(cx, 368, "Connect to Atlas", F20, INK); hit({16, 344, g.W - 32, 74}, [this] { if (onAtlasPair) onAtlasPair(true); }); g.textC(cx, 430, "Joins Atlas's Wi-Fi, then its owner taps Allow", F13, DIM); } else if (!wait) { row("Wi-Fi", on ? st.atlasWifi : "Searching", TXT); row("Follows Atlas to new Wi-Fi", "On", GREEN); row("Finds Atlas over the mesh", "On", GREEN); row("Works without Atlas", "Maps, routes, messages", TXT); g.textC(cx, y + 24, "Disconnect", F16, RED); hit({120, y + 10, 240, 48}, [this] { forgetAtlas(); }); }
  }

  // ---- in screens_people.h
  struct Talk { bool tak; uint32_t who; int channel; const MeshMsg *last; int unread; };                       // one line in Messages
  std::vector<Talk> talks();
  std::string nameOf(bool isTak, uint32_t who) { return isTak ? tak.nameOf(who) : mesh.nameOf(who); }
  static Color readable(Color on) { return (on >> 16) * 3 + (on >> 8 & 255) * 6 + (on & 255) > 1280 ? BG : 0xFFFFFF; }                       // text on a team's color
  void takTag(Gfx &g, int x, int y);
  void sendDraft();
  void drawMsgs(Gfx &g);
  void drawChat(Gfx &g);
  void drawPeople(Gfx &g);
  void drawTakOnMap(Gfx &g, const View &v);

  // ---- in screens_places.h
  struct Pin { bool on = false; Point at{}; std::string name, about; } pin_;            // the place that the map shows
  std::string spotName(Point at);
  int cardTop() const;                                  // where the map ends: above the card, or above the tabs
  void drawPin(Gfx &g, const View &v);
  void drawPinCard(Gfx &g);
  void keepPlaces(const char *done);
  void keepPlace(const SavedPlace &s);
  void namePlace(Point at, const std::string &name);
  void savePlace(Point at, const std::string &name);
  void changePlace(const SavedPlace &s);
  static void placeMark(Gfx &g, SavedPlace::Kind kind, float x, float y);
  void drawPlacesOnMap(Gfx &g, const View &v);
  void drawPlaces(Gfx &g);

  // ---- in screens_tak.h
  std::string takHost_, takUser_;                       // typed so far
  uint32_t takDrawn_ = 0;
  std::string takState() const;
  void takConnect();
  void drawTak(Gfx &g);

  // ---- in screens_kit.h: lists, typing, choosing, asking twice
  struct Trail { Screen s; int scroll; };
  std::vector<Trail> trail_;
  int y_ = 0, pageEnd_ = 726;
  struct Entry {
    std::string title, hint, value, ok, error;
    size_t max = 200;
    bool secret = false, shown = false, numbers = false;
    std::function<std::string(const std::string &)> done;                             // returns what is wrong, or ""
  } entry_;
  struct Pick {
    std::string title, note;
    std::vector<std::pair<std::string, int>> items;
    int now = 0;
    std::function<void(int)> done;
    std::vector<std::string> about = {};                // a line of explanation for each, or empty
  } pick_;
  struct Sure {
    std::string title, text, yes;
    bool danger = false;
    std::function<void()> done;
  } sure_;
  void back();
  void ask(Entry e);
  void choose(Pick p);
  void confirm(Sure s);
  void page(Gfx &g, const char *title);
  void endPage(Gfx &g);
  void pageHit(Rect r, std::function<void()> f);
  struct RowStyle { Color color; std::string sub; bool locked; Color subColor; int icon = -1, on = -1; };               // on: draws a switch instead of the value
  int joined_ = -1;                                     // where the last row ended. A row that starts there becomes part of the same card
  void joinCard(Gfx &g, int h);
  void afterRows() { y_ += y_ == joined_ ? 12 : 0; }
  void row(Gfx &g, const std::string &label, const std::string &value, std::function<void()> f, RowStyle s);
  void row(Gfx &g, const std::string &label, const std::string &value, std::function<void()> f = nullptr) { row(g, label, value, std::move(f), {TXT, "", false, DIM}); }
  void row(Gfx &g, const std::string &label, const std::string &value, std::function<void()> f, const std::string &sub) { row(g, label, value, std::move(f), {TXT, sub, false, DIM}); }
  void toggle(Gfx &g, const std::string &label, bool on, std::function<void()> f, const std::string &sub = "", bool locked = false);
  void note(Gfx &g, const std::string &text, Color c = DIM, const Font &f = F16);
  void warning(Gfx &g, const std::string &text);
  void heading(Gfx &g, const char *text);
  void bigButton(Gfx &g, const char *text, Color bg, Color c, std::function<void()> f);
  void drawEntry(Gfx &g);
  void drawChoose(Gfx &g);
  void drawConfirm(Gfx &g);
  void drawMore(Gfx &g);
  void bigIcon(Gfx &g, int k, float x, float y, Color c);
  std::string channelTitle(int c) const { return c == 0 && (mesh.channelName[0].empty() || mesh.channelName[0] == "Primary") ? "First channel" : mesh.channelName[c].empty() ? "Channel " + std::to_string(c + 1) : mesh.channelName[c]; }

  // ---- in screens_home.h
  void drawHome(Gfx &g);

  // ---- in screens_settings.h
  uint32_t scanId_ = 0, joinId_ = 0;
  std::vector<WifiSeen> nets_;
  std::string net_, joining_, wifiMsg_;                 // the network being looked at, the one being joined, and how the last join ended
  bool scanned_ = false, wifiBad_ = false;
  void wifiTick();
  void openWifi();
  void joinNet(const Net &n);
  void askPassword(const std::string &ssid, const std::string &error = "");
  void forgetAtlas();
  void drawSettings(Gfx &g);
  void drawWifi(Gfx &g);
  void drawNetwork(Gfx &g);
  void drawAtlasSettings(Gfx &g);
  void drawDisplay(Gfx &g);
  void drawLook(Gfx &g);
  void drawTime(Gfx &g);
  void drawBattery(Gfx &g);
  std::string batteryText() const { return st.batteryHigh ? "Voltage too high" : st.battery < 0 ? "No battery" : std::to_string(st.battery) + "%"; }
  int warned_ = 100, high_ = 0;                         // high_: how many readings in a row were above BATTERY_MAX_MV
  bool wasEmpty_ = false;
  // ---- scanner
  int filter_ = 0;
  void scanTick();
  static std::string since(int s);
  bool scanProblem(Gfx &g);
  void drawScan(Gfx &g);
  void drawScanItem(Gfx &g);
  void drawScanHelp(Gfx &g);
  void drawChip(Gfx &g);
  // ---- ATLAS's page
  AtlasView::News viewNews_;
  std::string typed_ = "\x01", question_;
  int viewTall_ = AtlasView::H, finger_ = 0, fingerX_ = 0, fingerY_ = 0;                // finger_: 1 on ATLAS's page, 2 to be ignored
  uint32_t viewAsk_ = 0, fingerMs_ = 0, touchedMs_ = 0;                                 // viewAsk_: since when ATLAS may come up by itself
  bool wasOnline_ = false, pressed_ = false;
  bool busy() const;
  bool viewKeys() const;
  void viewTick();
  bool finding_ = false, goFound_ = false;              // a search is running; "Go" was tapped before it ended
  bool foundNumber_ = false;                            // a house number was typed
  void findTick() {
    if (!finding_) {
      return;
    }
    if (R.findMore(8192, 7)) {                          // 128 KB from the card. The list on the screen stays until the new one is ready
      return;
    }
    finding_ = false;
    nFound_ = R.found(found_);
    foundNumber_ = R.houseNumber;
    dirty = true;
    if (goFound_ && nFound_ && screen == SEARCH) {
      Router::Place q = found_[0];
      go(q.at, q.label);
    }
    goFound_ = false;
  }
  void viewCard(Gfx &g, const std::string &text, const char *yes, const char *no, std::function<void(bool)> done);
  void drawView(Gfx &g);
  // ---- calculator
  struct Sum { std::string text; Dec before, answer; };
  std::string sum_, sumError_;                          // what is typed. A stands for the last answer
  Dec answer_;
  bool summed_ = false;                                 // = was just pressed
  std::vector<Sum> sums_;
  void calcKey(char k);
  int calcLine(Gfx *g, int x, int y, const std::string &t, const Dec &a, const Font &f, Color c);
  void calcText(Gfx &g, int right, int y, int maxW, int lines, const std::string &t, const Dec &a, const Font &f, Color c);
  void drawCalc(Gfx &g);
  void drawCalcPast(Gfx &g);
  void drawAbout(Gfx &g);
  void drawLicenses(Gfx &g);
  void drawReset(Gfx &g);
  void drawUpdate(Gfx &g);

  // ---- in screens_radio.h
  int chan_ = 0, section_ = 0;
  bool showKey_ = false;
  uint8_t radioStep_ = 0;
  bool radioLate_ = false;
  void radioTick();
  void tell(const char *problem) { if (problem) toast(problem); }
  void saveBar(Gfx &g);
  void startSave();
  void drawRadio(Gfx &g);
  void drawChannel(Gfx &g);
  void drawQr(Gfx &g);
  void drawAdvanced(Gfx &g);
  void drawSection(Gfx &g);
  void drawSave(Gfx &g);
  void editField(int slot, const RadioField &f);
  void pickField(int slot, const RadioField &f, const char *title, const std::string &why);
  void pickTime(int slot, const RadioField &f);
  void typeField(int slot, const RadioField &f);
  void drawFlags(Gfx &g);
  uint32_t midnight() const;
  std::string untilText(uint32_t until);
  std::string agoText(uint32_t t) { const std::string s = ago(t); return s == "now" ? "just now" : s + " ago"; }
  std::string friendState(const Friend &f);
  void pickUntil(uint32_t num);
  void drawShare(Gfx &g);
  std::string code_, codeTitle_, codeHint_, codeSays_;
  std::function<std::string(const std::string &)> codeDone_;                            // returns what is wrong, or ""
  int forgot_ = 0;                                      // how often "erase" was said on the lock screen
  uint32_t darkAt_ = 0, lockDrawn_ = 0;
  void bigClock(Gfx &g);
  void keypad(Gfx &g, int y, bool on, std::function<void()> done);
  void lockTick();
  std::string codeWrong();
  void drawLock(Gfx &g);
  void askCode(const char *title, const char *hint, std::function<std::string(const std::string &)> done);
  void drawCode(Gfx &g);
  void newCode();
  void withCode(std::function<void()> then);
  void drawPasscode(Gfx &g);
  Match<Chess> chess_;
  Match<Checkers> checkers_;
  Mind mind_;
  Snake snake_;
  Flappy flappy_;
  bool setupChess_ = true, second_ = false;             // second_: the person plays the side that doesn't begin
  uint32_t askedAt_ = 0, overAt_ = 0, flapOverAt_ = 0;
  int swipeX_ = 0, swipeY_ = 0;
  uint32_t swipeMs_ = 0;
  void gameTick();
  void turnBar(Gfx &g);
  static void pieceArt(Gfx &g, int x, int y, int piece, bool chess);
  static void birdArt(Gfx &g, float x, float y, float tilt);
  void drawGames(Gfx &g);
  void drawSetup(Gfx &g);
  template <class G> void drawMatch(Gfx &g, Match<G> &m);
  template <class G> void touchBoard(Match<G> &m, int q);
  void overBox(Gfx &g, int y, const char *title, int score, int best, uint32_t overAt, std::function<void()> again);
  void drawSnake(Gfx &g);
  void drawFlappy(Gfx &g);
  void swipe(int dx, int dy) {                          // Snake: a turn for every 22 pixels in one direction
    if (ms - swipeMs_ > 250) {
      swipeX_ = swipeY_ = 0;
    }
    swipeMs_ = ms;
    swipeX_ += dx;
    swipeY_ += dy;
    if (std::max(abs(swipeX_), abs(swipeY_)) >= 22) {
      const bool across = abs(swipeX_) > abs(swipeY_);
      snake_.turn(across ? (swipeX_ > 0 ? 1 : -1) : 0, across ? 0 : (swipeY_ > 0 ? 1 : -1));
      swipeX_ = swipeY_ = 0;
      dirty = true;
    }
  }
  void option(Gfx &g, const std::string &name, const std::string &about, bool chosen, std::function<void()> f);
  void drawFriend(Gfx &g);
  void drawWords(Gfx &g);
  bool rawNames_ = false;                               // also show Meshtastic's own names
  static const PlainField *words(int slot, const RadioField &f) { return plainField(slot == SLOT_OWNER ? "owner" : slot >= SLOT_CHANNEL ? "channel" : RADIO_SECTIONS[slot].name, f.name); }
  static std::string label(int slot, const RadioField &f) {
    const PlainField *p = words(slot, f);
    return p ? p->name : f.label;
  }
  static std::string duration(uint64_t secs);
  static std::string sectionName(int i);
  static std::string valueText(int slot, const RadioField &f, const RadioValue &v);
  static std::string plainName(const RadioField &f, const char *choice);
  static std::string aboutField(int slot, const RadioField &f);
  static std::string sharing(uint32_t bits);
};
}  // namespace nomad
#include "screens_kit.h"
#include "screens_people.h"
#include "screens_tak.h"
#include "screens_places.h"
#include "screens_home.h"
#include "screens_calc.h"
#include "screens_scanner.h"
#include "screens_view.h"
#include "screens_gps.h"
#include "screens_share.h"
#include "screens_lock.h"
#include "screens_games.h"
#include "screens_settings.h"
#include "screens_radio.h"
