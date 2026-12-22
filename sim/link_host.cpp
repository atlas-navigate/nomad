// Runs the phone's AtlasLink with every platform call forwarded to test_link.py as one JSON line.
#include <openssl/rand.h>
#include <iostream>
#include "../firmware/core/atlas_link.h"
#include "../firmware/core/chachapoly.h"
using namespace nomad; using std::string;
static string hx(const string &s) { static const char *d = "0123456789abcdef"; string o; for (unsigned char c : s) o += d[c >> 4], o += d[c & 15]; return o; } static string un(const string &s) { string o; for (size_t i = 0; i + 1 < s.size(); i += 2) o += char(strtoul(s.substr(i, 2).c_str(), nullptr, 16)); return o; }
static AtlasLink *L; static string call(const string &j) { std::cout << j << std::endl; string r; std::getline(std::cin, r); for (string m = jsonGet(r, "mesh"); L && m.size(); m = "") L->onMesh(strtoul(jsonGet(r, "from").c_str(), nullptr, 10), un(m)); return r; }
static bool aead(const string &k, const string &n, const string &a, const string &in, string &out, bool seal) { return nomad::chachapoly(k, n, a, in, out, seal); }          // the phone's own cipher, against the real ATLAS app
int main() {
  AtlasHal h; h.ms = [] { return (uint32_t)strtoul(jsonGet(call("{\"op\":\"ms\"}"), "v").c_str(), nullptr, 10); }; h.scan = [] { std::vector<string> v; string r = call("{\"op\":\"scan\"}"); int n = atoi(jsonGet(r, "n").c_str()); for (int i = 0; i < n; i++) v.push_back(jsonGet(r, "s" + std::to_string(i))); return v; };
  h.join = [](const Net &n, uint32_t) { return jsonGet(call("{\"op\":\"join\",\"ssid\":" + jsonStr(n.ssid) + ",\"psk\":" + jsonStr(n.psk) + "}"), "v") == "1"; }; h.linked = [] { return jsonGet(call("{\"op\":\"linked\"}"), "v") == "1"; }; h.ssid = [] { return jsonGet(call("{\"op\":\"ssid\"}"), "v"); }; h.resolve = [](const string &s) { return jsonGet(call("{\"op\":\"resolve\",\"host\":" + jsonStr(s) + "}"), "v"); }; h.beacon = [](uint32_t) { return un(jsonGet(call("{\"op\":\"beacon\"}"), "v")); };
  h.https = [](const string &ip, const char *m, const string &p, const string &b, const string &t, const string &pin, uint32_t) { string r = call("{\"op\":\"http\",\"ip\":" + jsonStr(ip) + ",\"m\":\"" + m + "\",\"p\":" + jsonStr(p) + ",\"b\":" + jsonStr(b) + ",\"t\":" + jsonStr(t) + ",\"pin\":" + jsonStr(pin) + "}"); return Http{atoi(jsonGet(r, "status").c_str()), un(jsonGet(r, "body"))}; };
  h.mesh = [](uint32_t to, const string &d) { call("{\"op\":\"mesh\",\"to\":" + std::to_string(to) + ",\"d\":\"" + hx(d) + "\"}"); }; h.random = [](uint8_t *p, size_t n) { RAND_bytes(p, n); }; h.aead = aead; h.save = [](const string &s) { call("{\"op\":\"save\",\"d\":\"" + hx(s) + "\"}"); }; h.log = [](const string &s) { call("{\"op\":\"log\",\"d\":" + jsonStr(s) + "}"); };
  AtlasLink link(h); link.myNode = "!0000000a"; string boot = call("{\"op\":\"boot\"}"), saved = un(jsonGet(boot, "saved")); if (saved.size()) link.load(saved); L = &link;
  if (saved.empty()) { bool ok = link.ask({jsonGet(boot, "ssid"), jsonGet(boot, "psk")}, "NOMAD"); call("{\"op\":\"code\",\"ok\":" + string(ok ? "1" : "0") + ",\"code\":" + jsonStr(link.code) + "}"); int r = 0; for (int i = 0; ok && i < 60 && !(r = link.pollApproval()); i++) call("{\"op\":\"sleep\",\"ms\":1000}"); if (r != 1) { call("{\"op\":\"log\",\"d\":\"pairing failed\"}"); return 1; } }
  while (true) { uint32_t w = link.step(); string r = call("{\"op\":\"sleep\",\"ms\":" + std::to_string(w) + ",\"state\":" + std::to_string(link.state) + ",\"handoffs\":" + std::to_string(link.handoffs) + ",\"rescues\":" + std::to_string(link.meshRescues) + "}"); if (jsonGet(r, "quit") == "1") return 0; }
}
