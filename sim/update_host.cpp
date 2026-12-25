// NOMAD's updater on a PC, with curl as its web. test_update.py runs it.
//   update_host PORT CA.pem PUBLIC_KEY.pem HAS_VERSION BUILD OUT_FILE        every address is answered by 127.0.0.1:PORT
#include <fstream>
#include <iterator>
#include "../firmware/core/update.h"
#include "openssl_update.h"
using namespace nomad;

static std::string port, ca;

static int curlGet(const std::string &url, std::string &next, const WebTake &take) {
  if (url.find('\'') != std::string::npos) {
    return 0;
  }
  FILE *f = popen(("curl -sS -i --max-time 20 --cacert '" + ca + "' --connect-to '::127.0.0.1:" + port + "' '" + url + "'").c_str(), "r");
  std::string head;
  int status = 0;
  size_t total = 0;
  bool more = true;
  char line[8192];
  while (fgets(line, sizeof line, f) && strcmp(line, "\r\n")) {
    std::string l = line;
    if (l.rfind("HTTP/", 0) == 0) {
      status = atoi(l.c_str() + l.find(' ') + 1);
    } else if (!strncasecmp(line, "Location: ", 10)) {
      next = l.substr(10, l.size() - 12);
    } else if (!strncasecmp(line, "Content-Length: ", 16)) {
      total = atoi(line + 16);
    }
  }
  size_t n;
  while (more && status == 200 && (n = fread(line, 1, sizeof line, f)) > 0) {
    more = take((const uint8_t *)line, n, total);
  }
  return pclose(f) == 0 && more ? status : 0;
}

int main(int, char **v) {
  port = v[1];
  ca = v[2];
  std::ifstream k(v[3]);
  std::string trusted{std::istreambuf_iterator<char>(k), {}}, out = v[6];
  UpdateHal h;
  h.get = curlGet;
  h.genuine = [&](const std::string &t, const std::string &s) { return isGenuine(trusted, t, s); };
  h.sha256 = sumOf;
  h.alloc = malloc;
  h.free = free;
  h.allowed = [] { return true; };
  h.writing = [](bool) {};
  h.write = [&](const uint8_t *d, size_t n, const std::function<void(int)> &) { return bool(std::ofstream(out, std::ios::binary).write((const char *)d, n)); };
  h.tell = [](const UpdateNews &) {};
  Updater u(h, v[4], v[5]);
  u.look();
  std::string offered = u.news.version, notes = u.news.notes;
  bool did = u.install();
  printf("{\"offered\":%s,\"notes\":%s,\"installed\":%s,\"problem\":%s}\n", jsonStr(offered).c_str(), jsonStr(notes).c_str(), did ? "true" : "false", jsonStr(u.news.problem).c_str());
  return 0;
}
