// Keeps NOMAD attached to one ATLAS: finds it by identity, not by address, and follows it between Wi-Fi networks.
// Platform calls (Wi-Fi, TLS, UDP, storage) come in through AtlasHal, so this file also runs in the simulator.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
namespace nomad {
inline std::string jsonGet(const std::string &j, const std::string &key) {                             // first "key": value, any depth
  size_t p = 0; std::string k = "\"" + key + "\""; while ((p = j.find(k, p)) != std::string::npos) { size_t q = p + k.size(); while (q < j.size() && isspace((unsigned char)j[q])) q++; if (q >= j.size() || j[q] != ':') { p = q; continue; } q++; while (q < j.size() && isspace((unsigned char)j[q])) q++; if (q >= j.size()) return ""; if (j[q] != '"') { size_t e = q; while (e < j.size() && !strchr(",}]\r\n ", j[e])) e++; return j.substr(q, e - q); }
    std::string o; for (q++; q < j.size() && j[q] != '"'; q++) { if (j[q] != '\\') { o += j[q]; continue; } char c = j[++q]; if (c == 'n') o += '\n'; else if (c == 't') o += '\t'; else if (c == 'r') o += '\r'; else if (c == 'u' && q + 4 < j.size()) { unsigned u = strtoul(j.substr(q + 1, 4).c_str(), nullptr, 16); q += 4; if (u >= 0xD800 && u < 0xDC00 && q + 6 < j.size() && j[q + 1] == '\\') { unsigned l = strtoul(j.substr(q + 3, 4).c_str(), nullptr, 16); q += 6; u = 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00); } if (u < 0x80) o += char(u); else if (u < 0x800) o += char(0xC0 | u >> 6), o += char(0x80 | (u & 63)); else if (u < 0x10000) o += char(0xE0 | u >> 12), o += char(0x80 | (u >> 6 & 63)), o += char(0x80 | (u & 63)); else o += char(0xF0 | u >> 18), o += char(0x80 | (u >> 12 & 63)), o += char(0x80 | (u >> 6 & 63)), o += char(0x80 | (u & 63)); } else o += c; } return o; }
  return "";
}
inline std::string jsonStr(const std::string &s) { std::string o = "\""; for (unsigned char c : s) { if (c == '"' || c == '\\') o += '\\', o += c; else if (c < 32) { char b[8]; snprintf(b, 8, "\\u%04x", c); o += b; } else o += c; } return o + "\""; }

struct Net { std::string ssid, psk; };
struct Http { int status = 0; std::string body; uint32_t date = 0; };       // date: the server's clock, utc seconds
struct AtlasHal {
  std::function<uint32_t()> ms;                                                                        // monotonic
  std::function<std::vector<std::string>()> scan;                                                      // visible 2.4 GHz SSIDs
  std::function<bool(const Net &, uint32_t timeoutMs)> join; std::function<bool()> linked; std::function<std::string()> ssid;
  std::function<std::string(const std::string &host)> resolve;                                         // name.local -> "a.b.c.d" or ""
  std::function<std::string(uint32_t waitMs)> beacon;                                                  // sends ATLAS-DISCOVER to UDP 5050, returns one JSON answer
  std::function<Http(const std::string &ip, const char *method, const std::string &path, const std::string &body, const std::string &bearer, const std::string &pin, uint32_t timeoutMs)> https;   // must refuse a peer whose key is not `pin` (when pin is set)
  std::function<void(uint32_t toNode, const std::string &)> mesh; std::function<void(uint8_t *, size_t)> random;
  std::function<bool(const std::string &key, const std::string &nonce, const std::string &aad, const std::string &in, std::string &out, bool seal)> aead;   // ChaCha20-Poly1305
  std::function<void(const std::string &)> save; std::function<void(const std::string &)> log;
  std::function<bool()> held;                                                                          // the person picked this network: look for ATLAS on it, but stay
};

class AtlasLink {
 public:
  enum State : uint8_t { UNPAIRED, WAIT_APPROVAL, SEARCHING, ONLINE } state = UNPAIRED;
  std::string id, name, host, pin, token, key, meshId, lastIp, code; uint32_t atlasNode = 0, seq = 0; std::vector<Net> nets; bool shareWifi = false; uint32_t handoffs = 0, meshRescues = 0;
  AtlasHal h; std::string myNode = "";
  explicit AtlasLink(AtlasHal hal) : h(std::move(hal)) {}

  // Pairing. The owner joins NOMAD to Atlas's Wi-Fi, then approves the 4-digit code (or, on a new Atlas, NOMAD shows the colours).
  bool ask(const Net &where, const std::string &deviceName) {
    if (h.ssid() != where.ssid && !h.join(where, 20000)) return false; std::string ip = find(); if (ip.empty()) return false; Http i = h.https(ip, "GET", "/api/device/info", "", "", "", 6000); if (i.status != 200 || jsonGet(i.body, "app") != "atlas-control") return false;
    id = jsonGet(i.body, "device_id"); name = jsonGet(i.body, "name"); host = jsonGet(i.body, "fqdn"); pin = jsonGet(i.body, "tls_spki_sha256"); lastIp = ip; remember(where); Http r = h.https(ip, "POST", "/api/pair/request", "{\"kind\":\"nomad\",\"name\":" + jsonStr(deviceName) + "}", "", pin, 8000); if (r.status != 200) return false;
    req_ = jsonGet(r.body, "request_id"); secret_ = jsonGet(r.body, "secret"); code = jsonGet(r.body, "match_code"); if (req_.empty()) return false; state = WAIT_APPROVAL; return true;
  }
  int pollApproval() { Http r = h.https(lastIp, "GET", "/api/pair/request/" + req_ + "?kind=nomad&secret=" + secret_, "", "", pin, 8000); std::string s = jsonGet(r.body, "status"); if (s == "approved") return finishPairing(jsonGet(r.body, "token")) ? 1 : -1; if (r.status == 200 && s == "pending") return 0; if (r.status == 0) return 0; state = UNPAIRED; return -1; }
  bool finishPairing(const std::string &tok) { if (tok.empty()) return false; token = tok; if (!enroll(lastIp)) return false; state = ONLINE; persist(); return true; }
  void forget() { id = name = host = pin = token = key = meshId = lastIp = ""; seq = 0; nets.clear(); atlasNode = 0; state = UNPAIRED; persist(); }

  // Call in a loop from its own task. Returns the milliseconds to wait before the next call.
  uint32_t step() {
    if (state == UNPAIRED || state == WAIT_APPROVAL) return 500;
    if (state == ONLINE) {
      if (h.linked()) { Http r = h.https(lastIp, "GET", "/api/nomad/next?after=" + std::to_string(seq), "", token, pin, 32000);
        if (r.status == 200) { fails_ = 0; if (jsonGet(r.body, "ssid").size()) { Net n{jsonGet(r.body, "ssid"), jsonGet(r.body, "psk")}; seq = strtoul(jsonGet(r.body, "seq").c_str(), nullptr, 10); std::string hint = jsonGet(r.body, "ip"); h.https(lastIp, "POST", "/api/nomad/ack", "{\"seq\":" + std::to_string(seq) + "}", token, pin, 3000); take(n); if (n.ssid != h.ssid()) { handoffs++; say("Atlas is moving to " + n.ssid); want_ = n; lose(hint); } } return 200; }
        if (r.status == 401) { say("Atlas removed this NOMAD"); std::string keep = name; forget(); name = keep; return 500; }
        if (r.status == 403 || r.status == 404) { fails_ = 0; return 20000; }                              // an Atlas without nomad_link.py: stay connected, no handoff
        if (++fails_ < 2) return 1500; }
      say("lost Atlas"); lose(""); return 0;
    }
    return search();
  }
  // PRIVATE_APP packets from the mesh.
  void onMesh(uint32_t from, const std::string &d) {
    if (d.size() < 60 || d.compare(0, 4, std::string("NM1\2", 4)) || d.substr(4, 4) != meshId || key.size() != 32) return; std::string p; if (!h.aead(key, d.substr(8, 12), d.substr(0, 8), d.substr(20), p, false) || p.size() < 19) return; if (challenge_.empty() || p.substr(5, 8) != challenge_) return; challenge_.clear();
    uint32_t s; memcpy(&s, p.data(), 4); size_t a = (uint8_t)p[17]; if (p.size() < 19 + a) return; size_t b = (uint8_t)p[18 + a]; if (p.size() < 19 + a + b) return; Net n{p.substr(18, a), p.substr(19 + a, b)}; if (s < seq) return; seq = s; if (from) atlasNode = from; take(n); want_ = n; char ip[20]; snprintf(ip, 20, "%u.%u.%u.%u", (uint8_t)p[13], (uint8_t)p[14], (uint8_t)p[15], (uint8_t)p[16]); if (strcmp(ip, "0.0.0.0")) hint_ = ip; meshRescues++; say("mesh says Atlas is on " + n.ssid); persist();
  }
  std::string dump() const { std::string o = "{\"id\":" + jsonStr(id) + ",\"name\":" + jsonStr(name) + ",\"host\":" + jsonStr(host) + ",\"pin\":" + jsonStr(pin) + ",\"token\":" + jsonStr(token) + ",\"key\":" + jsonStr(hex(key)) + ",\"mesh_id\":" + jsonStr(hex(meshId)) + ",\"ip\":" + jsonStr(lastIp) + ",\"node\":" + std::to_string(atlasNode) + ",\"seq\":" + std::to_string(seq); for (size_t i = 0; i < nets.size(); i++) o += ",\"s" + std::to_string(i) + "\":" + jsonStr(nets[i].ssid) + ",\"p" + std::to_string(i) + "\":" + jsonStr(nets[i].psk); return o + "}"; }
  void load(const std::string &j) { id = jsonGet(j, "id"); name = jsonGet(j, "name"); host = jsonGet(j, "host"); pin = jsonGet(j, "pin"); token = jsonGet(j, "token"); key = unhex(jsonGet(j, "key")); meshId = unhex(jsonGet(j, "mesh_id")); lastIp = jsonGet(j, "ip"); atlasNode = strtoul(jsonGet(j, "node").c_str(), nullptr, 10); seq = strtoul(jsonGet(j, "seq").c_str(), nullptr, 10); nets.clear(); for (int i = 0; i < 8; i++) { std::string s = jsonGet(j, "s" + std::to_string(i)); if (s.empty()) break; nets.push_back({s, jsonGet(j, "p" + std::to_string(i))}); } if (token.size()) state = SEARCHING, lostAt_ = h.ms(); }

 private:
  std::string req_, secret_, challenge_, hint_; Net want_; int fails_ = 0, round_ = 0; uint32_t lostAt_ = 0, askedAt_ = 0; bool asked_ = false;
  static std::string hex(const std::string &s) { static const char *d = "0123456789abcdef"; std::string o; for (unsigned char c : s) o += d[c >> 4], o += d[c & 15]; return o; }
  static std::string unhex(const std::string &s) { std::string o; for (size_t i = 0; i + 1 < s.size(); i += 2) o += char(strtoul(s.substr(i, 2).c_str(), nullptr, 16)); return o; }
  static std::string b64(const std::string &s) { std::string o; uint32_t v = 0; int n = 0; for (char c : s) { int x = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 71 : c >= '0' && c <= '9' ? c + 4 : c == '+' ? 62 : c == '/' ? 63 : -1; if (x < 0) continue; v = v << 6 | x; n += 6; if (n >= 8) n -= 8, o += char(v >> n); } return o; }
  void say(const std::string &s) { if (h.log) h.log(s); } void persist() { if (h.save) h.save(dump()); }
  void remember(const Net &n) { nets.erase(std::remove_if(nets.begin(), nets.end(), [&](const Net &x) { return x.ssid == n.ssid; }), nets.end()); nets.insert(nets.begin(), n); if (nets.size() > 8) nets.pop_back(); }
  void take(const Net &n) { remember(n); persist(); }
  void lose(const std::string &hint) { state = SEARCHING; lostAt_ = h.ms(); hint_ = hint == "0.0.0.0" ? "" : hint; fails_ = 0; round_ = 0; asked_ = false; }
  bool enroll(const std::string &ip) { Http r = h.https(ip, "POST", "/api/nomad/register", "{\"node_id\":" + jsonStr(myNode) + "}", token, pin, 8000); if (r.status == 403 || r.status == 404) return true; if (r.status != 200) return false; key = b64(jsonGet(r.body, "key")); meshId = unhex(jsonGet(r.body, "mesh_id")); shareWifi = jsonGet(r.body, "share_wifi") == "true"; std::string n = jsonGet(r.body, "atlas_node"); if (n.size() == 9 && n[0] == '!') atlasNode = strtoul(n.c_str() + 1, nullptr, 16); return true; }
  // Address candidates on the current network, best first. Every one is checked against the pinned key and device id.
  std::string find() { std::vector<std::string> c; if (hint_.size()) c.push_back(hint_); if (lastIp.size()) c.push_back(lastIp); if (host.size()) { std::string a = h.resolve(host); if (a.size()) c.push_back(a); } c.push_back("10.42.0.1"); for (auto &ip : c) if (isAtlas(ip)) return ip; for (int i = 0; i < 4; i++) { std::string b = h.beacon(1500); if (b.empty() || jsonGet(b, "app") != "atlas-control" || (id.size() && jsonGet(b, "id") != id)) continue; size_t p = b.find("https://"); while (p != std::string::npos) { size_t e = p + 8; while (e < b.size() && (isdigit((unsigned char)b[e]) || b[e] == '.')) e++; std::string ip = b.substr(p + 8, e - p - 8); if (std::count(ip.begin(), ip.end(), '.') == 3 && isAtlas(ip)) return ip; p = b.find("https://", e); } } return ""; }
  bool isAtlas(const std::string &ip) { Http r = h.https(ip, "GET", "/api/device/info", "", "", pin, 3500); return r.status == 200 && jsonGet(r.body, "app") == "atlas-control" && (id.empty() || jsonGet(r.body, "device_id") == id); }
  bool arrive() { std::string ip = find(); if (ip.empty()) return false; lastIp = ip; if (!enroll(ip)) return false; state = ONLINE; want_ = Net{}; hint_ = ""; if (!held()) remember({h.ssid(), pskOf(h.ssid())}); persist(); say("online with " + name + " at " + ip + " on " + h.ssid()); return true; }
  bool held() { return h.held && h.held(); }
  std::string pskOf(const std::string &s) { for (auto &n : nets) if (n.ssid == s) return n.psk; return ""; }
  void askMesh() { if (!atlasNode || key.size() != 32 || !h.mesh) return; if (asked_ && h.ms() - askedAt_ < std::min<uint32_t>(600000, 15000u << std::min(round_, 5))) return; asked_ = true; askedAt_ = h.ms(); uint8_t r[20]; h.random(r, 20); challenge_.assign((char *)r, 8); std::string nonce((char *)r + 8, 12), head = std::string("NM1\1", 4) + meshId, ct; if (h.aead(key, nonce, head, challenge_, ct, true)) h.mesh(atlasNode, head + nonce + ct), say("asking over the mesh"); }
  uint32_t search() {
    if (h.linked() && (held() || want_.ssid.empty() || h.ssid() == want_.ssid) && arrive()) return 0;
    std::vector<std::string> seen = h.scan(); std::vector<Net> order; auto see = [&](const std::string &s) { return std::find(seen.begin(), seen.end(), s) != seen.end(); }; auto add = [&](const Net &n) { if (n.ssid.size() && see(n.ssid) && std::none_of(order.begin(), order.end(), [&](const Net &x) { return x.ssid == n.ssid; })) order.push_back(n); };
    add(want_); if (host.size()) for (auto &n : nets) if (n.ssid == host) add(n); for (auto &n : nets) add(n);
    for (auto &n : order) { if (h.join(n, 15000) && arrive()) return 0; }
    if (h.ms() - lostAt_ > (want_.ssid.size() ? 45000 : 12000)) askMesh();
    round_++; return std::min<uint32_t>(60000, 2000u << std::min(round_, 5));
  }
};
}  // namespace nomad
