// The network side of ATAK: the TAK Server (sign-in on port 8446, then an encrypted stream on 8089) and ATAK phones on the same Wi-Fi.
// Only BSD sockets and mbedTLS, so sim/tak_host.cpp runs exactly this on a PC. step() waits for the network: it needs a task of its own.
#pragma once
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <mbedtls/base64.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/pem.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_csr.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <mutex>
#include "tak.h"
namespace nomad {
struct TakOs {
  std::function<uint32_t()> ms, utc;                    // utc: 0 while the time is not known
  std::function<std::string()> address;                 // NOMAD's own address on the Wi-Fi, or empty without Wi-Fi
  std::function<void(mbedtls_ssl_config *)> publicRoots;                                 // trust the authorities a browser trusts
};

inline int takConnect(const std::string &host, int port, uint32_t timeoutMs) {
  addrinfo hint = {}, *found = nullptr;
  hint.ai_family = AF_INET;
  hint.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hint, &found) || !found) {
    return -1;
  }
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd >= 0) {
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    bool ok = !connect(fd, found->ai_addr, found->ai_addrlen);
    if (!ok && errno == EINPROGRESS) {
      fd_set w;
      FD_ZERO(&w);
      FD_SET(fd, &w);
      timeval t = {long(timeoutMs / 1000), long(timeoutMs % 1000 * 1000)};
      int wrong = 1;
      socklen_t n = sizeof wrong;
      ok = select(fd + 1, nullptr, &w, nullptr, &t) == 1 && !getsockopt(fd, SOL_SOCKET, SO_ERROR, &wrong, &n) && !wrong;
    }
    if (!ok) {
      close(fd);
      fd = -1;
    }
  }
  freeaddrinfo(found);
  return fd;
}

struct TakRng {                                         // one for the whole program
  mbedtls_entropy_context entropy;
  mbedtls_ctr_drbg_context drbg;
  bool ok;
  TakRng() {
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    ok = !mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, (const uint8_t *)"nomad tak", 9);
  }
  static TakRng &get() {
    static TakRng r;
    return r;
  }
};

// ---------------------------------------------------------------- one TLS connection
class TakTls {
 public:
  struct Who {                                          // how the other side has to prove who it is
    std::string ca;                                     // certified by one of these
    std::string print;                                  // or exactly this certificate
    bool open = false;                                  // or nothing. Only to look at its certificate: nothing may be sent then
    std::string cert, key;                              // and how NOMAD proves who it is
  };
  std::string print;                                    // the SHA-256 of its certificate
  TakTls() { init(); }
  ~TakTls() { end(); }
  TakTls(const TakTls &) = delete;
  bool isOpen() const { return open_; }
  int fd() const { return net_.fd; }

  bool connect(const TakOs &os, const std::string &host, int port, const Who &who) {
    end();
    init();
    net_.fd = takConnect(host, port, 8000);
    if (net_.fd < 0 || !TakRng::get().ok || mbedtls_ssl_config_defaults(&conf_, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)) {
      return drop();
    }
    in_addr ip;
    bool isIp = inet_pton(AF_INET, host.c_str(), &ip) == 1, publicly = who.ca.empty() && who.print.empty() && !who.open;
    mbedtls_ssl_conf_rng(&conf_, mbedtls_ctr_drbg_random, &TakRng::get().drbg);
    mbedtls_ssl_conf_max_tls_version(&conf_, MBEDTLS_SSL_VERSION_TLS1_2);                // what mbedTLS on the phone has
    mbedtls_ssl_conf_authmode(&conf_, who.open || !who.print.empty() ? MBEDTLS_SSL_VERIFY_NONE : MBEDTLS_SSL_VERIFY_REQUIRED);
    if (publicly) {
      if (isIp) {
        return drop();                                  // public certificates are for names
      }
      os.publicRoots(&conf_);
    } else if (!who.ca.empty()) {
      if (mbedtls_x509_crt_parse(&ca_, (const uint8_t *)who.ca.c_str(), who.ca.size() + 1) < 0) {
        return drop();
      }
      mbedtls_ssl_conf_ca_chain(&conf_, &ca_, nullptr);
    }
    if (!who.cert.empty()) {
      if (mbedtls_x509_crt_parse(&cert_, (const uint8_t *)who.cert.c_str(), who.cert.size() + 1) || mbedtls_pk_parse_key(&key_, (const uint8_t *)who.key.c_str(), who.key.size() + 1, nullptr, 0, mbedtls_ctr_drbg_random, &TakRng::get().drbg) ||
          mbedtls_ssl_conf_own_cert(&conf_, &cert_, &key_)) {
        return drop();
      }
    }
    // A TAK Server's own certificate rarely has its address in it. There the private authority is the proof, so no name is checked.
    if (mbedtls_ssl_setup(&ssl_, &conf_) || mbedtls_ssl_set_hostname(&ssl_, isIp || !who.ca.empty() ? nullptr : host.c_str())) {
      return drop();
    }
    mbedtls_ssl_set_bio(&ssl_, &net_, mbedtls_net_send, mbedtls_net_recv, nullptr);
    uint32_t began = os.ms();
    int e;
    while ((e = mbedtls_ssl_handshake(&ssl_)) == MBEDTLS_ERR_SSL_WANT_READ || e == MBEDTLS_ERR_SSL_WANT_WRITE) {
      if (os.ms() - began > 15000) {
        return drop();
      }
      wait(e, 100);
    }
    const mbedtls_x509_crt *crt = e ? nullptr : mbedtls_ssl_get_peer_cert(&ssl_);
    uint8_t sum[32];
    if (!crt || mbedtls_sha256(crt->raw.p, crt->raw.len, sum, 0)) {
      return drop();
    }
    print.clear();
    for (uint8_t b : sum) {
      char h[3];
      snprintf(h, 3, "%02X", b);
      print += h;
    }
    if (!who.print.empty() && print != who.print) {
      return drop();
    }
    open_ = !who.open;                                  // only looked: read() and write() stay shut
    return true;
  }
  // Everything or nothing, within ten seconds.
  bool write(const TakOs &os, const std::string &d) {
    uint32_t began = os.ms();
    for (size_t at = 0; open_ && at < d.size();) {
      int n = mbedtls_ssl_write(&ssl_, (const uint8_t *)d.data() + at, d.size() - at);
      if (n > 0) {
        at += n;
      } else if ((n != MBEDTLS_ERR_SSL_WANT_READ && n != MBEDTLS_ERR_SSL_WANT_WRITE) || os.ms() - began > 10000) {
        return drop();
      } else {
        wait(n, 50);
      }
    }
    return open_;
  }
  int read(char *d, size_t n) {                         // 0: nothing now. -1: the connection is gone
    if (!open_) {
      return -1;
    }
    int got = mbedtls_ssl_read(&ssl_, (uint8_t *)d, n);
    if (got > 0) {
      return got;
    }
    if (got == MBEDTLS_ERR_SSL_WANT_READ || got == MBEDTLS_ERR_SSL_WANT_WRITE) {
      return 0;
    }
    drop();
    return -1;
  }
  bool waiting() { return open_ && mbedtls_ssl_get_bytes_avail(&ssl_) > 0; }
  void wait(int why, uint32_t ms) {
    fd_set s;
    FD_ZERO(&s);
    FD_SET(net_.fd, &s);
    timeval t = {0, long(ms * 1000)};
    select(net_.fd + 1, why == MBEDTLS_ERR_SSL_WANT_WRITE ? nullptr : &s, why == MBEDTLS_ERR_SSL_WANT_WRITE ? &s : nullptr, nullptr, &t);
  }
  bool drop() {
    end();
    init();
    return false;
  }

 private:
  mbedtls_net_context net_;
  mbedtls_ssl_context ssl_;
  mbedtls_ssl_config conf_;
  mbedtls_x509_crt ca_, cert_;
  mbedtls_pk_context key_;
  bool open_ = false;
  void init() {
    mbedtls_net_init(&net_);
    mbedtls_ssl_init(&ssl_);
    mbedtls_ssl_config_init(&conf_);
    mbedtls_x509_crt_init(&ca_);
    mbedtls_x509_crt_init(&cert_);
    mbedtls_pk_init(&key_);
    open_ = false;
  }
  void end() {
    if (open_) {
      mbedtls_ssl_close_notify(&ssl_);
    }
    mbedtls_net_free(&net_);
    mbedtls_ssl_free(&ssl_);
    mbedtls_ssl_config_free(&conf_);
    mbedtls_x509_crt_free(&ca_);
    mbedtls_x509_crt_free(&cert_);
    mbedtls_pk_free(&key_);
  }
};

// ---------------------------------------------------------------- signing in to a TAK Server
class TakSignIn {
 public:
  std::string problem, print;
  bool ask = false;                                     // `print` is a certificate that nobody public stands behind: the person has to say yes

  // Tries it with the server's certificate `trusted`, or empty. True when `out` has the sign-in. Sends the password only to a server that has proved itself.
  bool run(const TakOs &os, const std::string &host, int port, const std::string &user, const std::string &pass, const std::string &trusted, const std::string &uid, TakSetup &out) {
    ask = false;
    TakTls::Who who;
    who.print = trusted;
    TakTls tls;
    if (!tls.connect(os, host, port, who)) {
      if (!trusted.empty()) {
        return no("The server did not answer, or it has another certificate now.");
      }
      who.open = true;
      if (!tls.connect(os, host, port, who)) {
        return no("No TAK Server answered at " + host + ", port " + std::to_string(port) + ". NOMAD needs a server with certificate enrollment.");
      }
      print = tls.print;
      ask = true;
      return false;
    }
    who.open = false;
    who.print = tls.print;                              // from here on exactly this one
    std::string auth = "Authorization: Basic " + b64(user + ":" + pass, 0) + "\r\n", body;
    int status = http(os, tls, "GET", "/Marti/api/tls/config", host, auth, "", body);
    if (status != 200) {
      return refused(status);
    }
    std::string name = "CN=" + escaped(user), key, csr;
    XmlIn x(body);
    XmlTag t;
    while (x.next(t)) {
      if (t.name == "nameEntry" && !t.closes && (t.get("name") == "O" || t.get("name") == "OU") && !t.get("value").empty()) {
        name += "," + t.get("name") + "=" + escaped(t.get("value"));
      }
    }
    if (!makeKey(name, key, csr)) {
      return no("NOMAD could not make its key. Try again.");
    }
    if (!tls.connect(os, host, port, who)) {
      return no("The server stopped answering. Try again.");
    }
    status = http(os, tls, "POST", "/Marti/api/tls/signClient/v2?clientUid=" + uid + "&version=" NOMAD_VERSION, host, auth + "Accept: application/json\r\nContent-Type: text/plain\r\n", csr, body);
    std::fill(auth.begin(), auth.end(), 0);
    if (status != 200) {
      return refused(status);
    }
    std::string cert = pem(jsonGet(body, "signedCert")), ca;
    for (int i = 0; i < 10; i++) {
      std::string one = pem(jsonGet(body, "ca" + std::to_string(i)));
      if (!one.empty() && ca.find(one) == std::string::npos) {
        ca += one;
      }
    }
    if (!fits(cert, key, ca)) {
      return no("The server's answer has no usable certificate.");
    }
    out.host = host;
    out.user = user;
    out.cert = cert;
    out.key = key;
    out.ca = ca;
    return true;
  }

 private:
  bool no(const std::string &why) {
    problem = why;
    return false;
  }
  bool refused(int status) {
    if (status == 401 || status == 403) {
      return no("The server did not accept this user name and password.");
    }
    if (!status) {
      return no("The server stopped answering. Try again.");
    }
    return no("The server can't give NOMAD a certificate (answer " + std::to_string(status) + "). Ask its owner to turn on certificate enrollment.");
  }
  static std::string b64(const std::string &d, size_t line) {
    size_t n = 0;
    std::string o((d.size() + 2) / 3 * 4 + 1, 0);
    if (mbedtls_base64_encode((uint8_t *)&o[0], o.size(), &n, (const uint8_t *)d.data(), d.size())) {
      return "";
    }
    o.resize(n);
    std::string l;
    for (size_t i = 0; line && i < n; i += line) {
      l += o.substr(i, line) + "\n";
    }
    return line ? l : o;
  }
  static std::string escaped(const std::string &s) {    // for the name in a certificate
    std::string o;
    for (char c : s) {
      if (strchr(",=+\"\\<>;# ", c)) {
        o += '\\';
      }
      o += c;
    }
    return o;
  }
  static std::string pem(const std::string &s) {        // servers leave out the first and last line
    if (s.empty() || s.find("-----BEGIN") != std::string::npos) {
      return s.empty() || s.back() == '\n' ? s : s + "\n";
    }
    std::string bare, o = "-----BEGIN CERTIFICATE-----\n";
    for (char c : s) {
      if (!isspace((unsigned char)c)) {
        bare += c;
      }
    }
    for (size_t i = 0; i < bare.size(); i += 64) {
      o += bare.substr(i, 64) + "\n";
    }
    return o + "-----END CERTIFICATE-----\n";
  }
  static bool makeKey(const std::string &name, std::string &key, std::string &csr) {      // RSA with 2048 bits, as ATAK does: every server takes it
    // Asked for again and again while it looks for primes. The nap lets others work: the phone restarts when one task keeps a core for 5 seconds.
    auto rnd = [](void *state, uint8_t *to, size_t n) {
      usleep(2000);
      return mbedtls_ctr_drbg_random(state, to, n);
    };
    auto *r = &TakRng::get().drbg;
    mbedtls_pk_context k;
    mbedtls_x509write_csr w;
    mbedtls_pk_init(&k);
    mbedtls_x509write_csr_init(&w);
    std::string b(4096, 0);
    int n = 0;
    bool ok = !mbedtls_pk_setup(&k, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA)) && !mbedtls_rsa_gen_key(mbedtls_pk_rsa(k), rnd, r, 2048, 65537) && !mbedtls_pk_write_key_pem(&k, (uint8_t *)&b[0], b.size());
    if (ok) {
      key = b.c_str();
      std::fill(b.begin(), b.end(), 0);
      mbedtls_x509write_csr_set_key(&w, &k);
      mbedtls_x509write_csr_set_md_alg(&w, MBEDTLS_MD_SHA256);
      ok = !mbedtls_x509write_csr_set_subject_name(&w, name.c_str()) && (n = mbedtls_x509write_csr_der(&w, (uint8_t *)&b[0], b.size(), rnd, r)) > 0;                         // it stands at the end of the buffer
    }
    if (ok) {
      csr = b64(b.substr(b.size() - n), 64);
    }
    mbedtls_x509write_csr_free(&w);
    mbedtls_pk_free(&k);
    return ok && !csr.empty();
  }
  static bool fits(const std::string &cert, const std::string &key, const std::string &ca) {       // the certificate is for NOMAD's key, and the authority can be read
    mbedtls_x509_crt c, a;
    mbedtls_pk_context k;
    mbedtls_x509_crt_init(&c);
    mbedtls_x509_crt_init(&a);
    mbedtls_pk_init(&k);
    auto *r = &TakRng::get().drbg;
    bool ok = !cert.empty() && !ca.empty() && !mbedtls_x509_crt_parse(&c, (const uint8_t *)cert.c_str(), cert.size() + 1) && !mbedtls_x509_crt_parse(&a, (const uint8_t *)ca.c_str(), ca.size() + 1) &&
              !mbedtls_pk_parse_key(&k, (const uint8_t *)key.c_str(), key.size() + 1, nullptr, 0, mbedtls_ctr_drbg_random, r) && !mbedtls_pk_check_pair(&c.pk, &k, mbedtls_ctr_drbg_random, r);
    mbedtls_x509_crt_free(&c);
    mbedtls_x509_crt_free(&a);
    mbedtls_pk_free(&k);
    return ok;
  }
  // One request on an open connection, which the server closes afterwards.
  static int http(const TakOs &os, TakTls &tls, const char *method, const std::string &path, const std::string &host, const std::string &headers, const std::string &send, std::string &body) {
    std::string q = std::string(method) + " " + path + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n" + headers + (send.empty() ? "" : "Content-Length: " + std::to_string(send.size()) + "\r\n") + "\r\n" + send, a;
    bool sent = tls.write(os, q);
    std::fill(q.begin(), q.end(), 0);
    if (!sent) {
      return 0;
    }
    uint32_t began = os.ms();
    size_t head = std::string::npos, size = std::string::npos;
    char part[1024];
    while (os.ms() - began < 20000 && a.size() < 100000) {
      int n = tls.read(part, sizeof part);
      if (n < 0) {
        break;
      }
      if (!n) {
        tls.wait(MBEDTLS_ERR_SSL_WANT_READ, 100);
        continue;
      }
      a.append(part, n);
      if (head == std::string::npos && (head = a.find("\r\n\r\n")) != std::string::npos) {
        for (size_t i = 0; i < head; i++) {
          a[i] = tolower((unsigned char)a[i]);
        }
        size_t l = a.find("\r\ncontent-length:");
        size = l < head ? strtoul(a.c_str() + l + 17, nullptr, 10) : size;
      }
      if (size != std::string::npos && a.size() >= head + 4 + size) {
        break;
      }
    }
    if (head == std::string::npos || a.size() < 12) {
      return 0;
    }
    body = a.substr(head + 4);
    if (a.find("transfer-encoding: chunked") < head) {
      std::string o;
      for (size_t p = 0; p < body.size();) {
        size_t n = strtoul(body.c_str() + p, nullptr, 16), line = body.find("\r\n", p);
        if (!n || line == std::string::npos || n > body.size()) {
          break;
        }
        o += body.substr(line + 2, n);
        p = line + 2 + n + 2;
      }
      body = o;
    }
    return atoi(a.c_str() + 9);
  }
};

// ---------------------------------------------------------------- ATAK phones on the same Wi-Fi
class TakWifi {
 public:
  std::string address;                                  // of the network it is open on, or empty
  ~TakWifi() { shut(); }
  bool open(const std::string &own) {
    shut();
    in_addr me;
    if (inet_pton(AF_INET, own.c_str(), &me) != 1) {
      return false;
    }
    udp_[0] = group("239.2.3.1", 6969, me);             // positions
    udp_[1] = group("224.10.10.1", 17012, me);          // messages for everyone
    tcp_ = socket(AF_INET, SOCK_STREAM, 0);             // messages for one person
    int one = 1;
    setsockopt(tcp_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a = at(INADDR_ANY, TAK_PORT);
    if (udp_[0] < 0 || udp_[1] < 0 || tcp_ < 0 || bind(tcp_, (sockaddr *)&a, sizeof a) || listen(tcp_, 3)) {
      shut();
      return false;
    }
    calm(tcp_);
    address = own;
    return true;
  }
  void shut() {
    for (int *f : {&udp_[0], &udp_[1], &tcp_}) {
      if (*f >= 0) {
        close(*f);
      }
      *f = -1;
    }
    for (auto &g : guests_) {
      close(g.fd);
    }
    guests_.clear();
    address.clear();
  }
  bool sendAll(bool chat, const std::string &d) {
    in_addr to;
    inet_pton(AF_INET, chat ? "224.10.10.1" : "239.2.3.1", &to);
    sockaddr_in a = at(0, chat ? 17012 : 6969);
    a.sin_addr = to;
    return !address.empty() && sendto(udp_[chat], d.data(), d.size(), 0, (sockaddr *)&a, sizeof a) == int(d.size());
  }
  static bool sendOne(const std::string &host, int port, const std::string &d) {
    int fd = takConnect(host, port, 4000);
    size_t at = 0;
    while (fd >= 0 && at < d.size()) {
      int n = send(fd, d.data() + at, d.size() - at, MSG_NOSIGNAL);
      if (n > 0) {
        at += n;
        continue;
      }
      fd_set w;
      FD_ZERO(&w);
      FD_SET(fd, &w);
      timeval t = {4, 0};
      if ((errno != EAGAIN && errno != EWOULDBLOCK) || select(fd + 1, nullptr, &w, nullptr, &t) != 1) {
        break;
      }
    }
    if (fd >= 0) {
      close(fd);
    }
    return fd >= 0 && at == d.size();
  }
  int watch(fd_set &s) {                                // for select()
    int most = -1;
    auto add = [&](int f) {
      if (f >= 0) {
        FD_SET(f, &s);
        most = std::max(most, f);
      }
    };
    add(udp_[0]);
    add(udp_[1]);
    add(tcp_);
    for (auto &g : guests_) {
      add(g.fd);
    }
    return most;
  }
  void read(uint32_t ms, const std::function<void(TakIn)> &take) {
    if (address.empty()) {
      return;
    }
    char *b = &buf_[0];
    sockaddr_in a;
    char ip[20];
    for (int f : udp_) {
      for (int i = 0; i < 20; i++) {
        socklen_t n = sizeof a;
        int got = recvfrom(f, b, buf_.size(), 0, (sockaddr *)&a, &n);
        if (got <= 0) {
          break;
        }
        take({std::string(b, got), inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip)});
      }
    }
    socklen_t n = sizeof a;
    int f = guests_.size() < 3 ? accept(tcp_, (sockaddr *)&a, &n) : -1;
    if (f >= 0) {
      calm(f);
      guests_.push_back({f, ms, 0, inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip), {}});
    }
    for (size_t i = 0; i < guests_.size();) {
      Guest &g = guests_[i];
      int got = recv(g.fd, b, buf_.size(), 0);
      if (got > 0) {
        g.size += got;
        g.cut.feed(b, got, [&](const std::string &e) { take({e, g.from}); });
      }
      bool gone = got == 0 || (got < 0 && errno != EAGAIN && errno != EWOULDBLOCK);
      if (gone || g.size > 200000 || ms - g.since > 10000) {
        close(g.fd);
        guests_.erase(guests_.begin() + i);
      } else {
        i++;
      }
    }
  }

 private:
  struct Guest {
    int fd;
    uint32_t since;
    size_t size;
    std::string from;
    XmlCut cut;
  };
  int udp_[2] = {-1, -1}, tcp_ = -1;
  std::vector<Guest> guests_;
  std::string buf_ = std::string(8192, 0);              // a position is about 1 KB
  static void calm(int f) { fcntl(f, F_SETFL, fcntl(f, F_GETFL, 0) | O_NONBLOCK); }
  static sockaddr_in at(uint32_t address, int port) {
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(address);
    a.sin_port = htons(port);
    return a;
  }
  static int group(const char *name, int port, in_addr me) {
    int f = socket(AF_INET, SOCK_DGRAM, 0), one = 1;
    if (f < 0) {
      return -1;
    }
    setsockopt(f, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a = at(INADDR_ANY, port);
    ip_mreq join = {};
    inet_pton(AF_INET, name, &join.imr_multiaddr);
    join.imr_interface = me;
    if (bind(f, (sockaddr *)&a, sizeof a) || setsockopt(f, IPPROTO_IP, IP_ADD_MEMBERSHIP, &join, sizeof join) || setsockopt(f, IPPROTO_IP, IP_MULTICAST_IF, &me, sizeof me)) {
      close(f);                                         // the packets live for one hop, so they never leave this network
      return -1;
    }
    calm(f);
    return f;
  }
};

// ---------------------------------------------------------------- all of it, for one task
class TakNet {
 public:
  int signPort = 8446, streamPort = 8089;
  TakWifi wifi;
  explicit TakNet(TakOs os) : os_(std::move(os)) {}

  // ---- from any task
  void setup(const TakSetup &s) {
    std::lock_guard<std::mutex> g(lock_);
    set_ = s;
    changed_ = true;
  }
  void signIn(const std::string &host, const std::string &user, const std::string &pass) {
    std::lock_guard<std::mutex> g(lock_);
    host_ = host;
    user_ = user;
    pass_ = pass;
    trusted_.clear();
    news_.sign = TakNews::WORKING;
    news_.problem.clear();
    news_.print.clear();
    go_ = true;
  }
  void answer(bool yes) {                               // to TakNews::ASK
    std::lock_guard<std::mutex> g(lock_);
    if (news_.sign != TakNews::ASK) {
      return;
    }
    if (yes) {
      trusted_ = news_.print;
      news_.sign = TakNews::WORKING;
      go_ = true;
    } else {
      forgetPassword();
      news_.sign = TakNews::NONE;
    }
  }
  bool takeSignIn(TakSetup &s) {                        // once, after TakNews::DONE
    std::lock_guard<std::mutex> g(lock_);
    if (!fresh_.signedIn()) {
      return false;
    }
    s.host = fresh_.host;
    s.user = fresh_.user;
    s.cert = fresh_.cert;
    s.key = fresh_.key;
    s.ca = fresh_.ca;
    fresh_.signOut();
    return true;
  }
  void post(const TakOut &o) {
    std::lock_guard<std::mutex> g(lock_);
    if (out_.size() < 100) {
      out_.push_back(o);
    }
  }
  void take(std::vector<TakIn> &in, std::vector<std::pair<uint32_t, bool>> &sent, TakNews &news) {
    std::lock_guard<std::mutex> g(lock_);
    in.swap(in_);
    in_.clear();
    sent.swap(sent_);
    sent_.clear();
    news = news_;
  }

  // ---- from its own task, again and again. Returns after a twentieth of a second at most, except while it connects.
  void step() {
    TakSetup s;
    bool go;
    {
      std::lock_guard<std::mutex> g(lock_);
      s = set_;
      go = go_;
      go_ = false;
      if (changed_) {
        changed_ = false;
        if (s.cert != used_ || !s.server) {
          tls_.drop();
          cut_.clear();
        }
        used_ = s.cert;
        retryIn_ = 0;
      }
    }
    std::string own = os_.address();
    if (own != wifi.address || !s.wifi) {
      wifi.shut();
      if (s.wifi && !own.empty()) {
        wifi.open(own);
      }
    }
    if (go) {
      sign(s);
    }
    server(s, own);
    deliver();
    fd_set f;
    FD_ZERO(&f);
    int most = wifi.watch(f);
    bool busy = full();
    if (tls_.isOpen() && !busy) {
      FD_SET(tls_.fd(), &f);
      most = std::max(most, tls_.fd());
    }
    timeval t = {0, tls_.waiting() && !busy ? 0 : 50000};
    if (most < 0) {
      usleep(50000);
    } else {
      select(most + 1, &f, nullptr, nullptr, &t);
    }
    wifi.read(os_.ms(), [this](TakIn in) { heard(std::move(in)); });
    std::lock_guard<std::mutex> g(lock_);
    news_.wifi = !wifi.address.empty();
    news_.address = own;
  }

 private:
  TakOs os_;
  std::mutex lock_;                                     // for everything down to `used_`
  TakSetup set_, fresh_;
  std::string host_, user_, pass_, trusted_;
  bool changed_ = false, go_ = false;
  std::vector<TakOut> out_;
  std::vector<TakIn> in_;
  std::vector<std::pair<uint32_t, bool>> sent_;
  TakNews news_;

  std::string used_;                                    // the certificate of the connection that is open
  TakTls tls_;
  XmlCut cut_;
  std::string part_ = std::string(4096, 0);
  uint32_t triedAt_ = 0, retryIn_ = 0, heardAt_ = 0, pingAt_ = 0;

  void forgetPassword() {
    std::fill(pass_.begin(), pass_.end(), 0);
    pass_.clear();
  }
  void heard(TakIn in) {
    std::lock_guard<std::mutex> g(lock_);
    if (in_.size() < 100) {                             // what does not fit comes again: positions are repeated. full() keeps the server from getting here
      in_.push_back(std::move(in));
    }
  }
  bool full() {
    std::lock_guard<std::mutex> g(lock_);
    return in_.size() > 30;
  }
  void sign(const TakSetup &s) {
    std::string host, user, pass, trusted;
    {
      std::lock_guard<std::mutex> g(lock_);
      host = host_;
      user = user_;
      pass = pass_;
      trusted = trusted_;
    }
    TakSignIn in;
    TakSetup got;
    bool ok = in.run(os_, host, signPort, user, pass, trusted, s.uid, got);
    std::fill(pass.begin(), pass.end(), 0);
    std::lock_guard<std::mutex> g(lock_);
    if (go_) {
      return;                                           // the person started again meanwhile
    }
    if (ok) {
      fresh_ = got;
    }
    if (!in.ask) {
      forgetPassword();
    }
    news_.sign = ok ? TakNews::DONE : in.ask ? TakNews::ASK : TakNews::FAILED;
    news_.problem = in.problem;
    news_.print = in.print;
  }
  void say(TakNews::Server s, const char *why = "") {
    std::lock_guard<std::mutex> g(lock_);
    news_.server = s;
    if (news_.sign == TakNews::NONE || news_.sign == TakNews::DONE) {                    // else it says how the sign-in went
      news_.problem = why;
    }
  }
  static bool ranOut(const std::string &pem, uint32_t now) {
    mbedtls_x509_crt c;
    mbedtls_x509_crt_init(&c);
    char end[40] = "9999";
    if (!mbedtls_x509_crt_parse(&c, (const uint8_t *)pem.c_str(), pem.size() + 1)) {
      snprintf(end, sizeof end, "%04d-%02d-%02dT%02d:%02d:%02d", c.valid_to.year, c.valid_to.mon, c.valid_to.day, c.valid_to.hour, c.valid_to.min, c.valid_to.sec);
    }
    mbedtls_x509_crt_free(&c);
    return now && Tak::when(now) > end;
  }
  void server(const TakSetup &s, const std::string &own) {
    uint32_t ms = os_.ms();
    if (!s.server || !s.signedIn() || own.empty()) {
      if (tls_.isOpen()) {
        tls_.drop();
        cut_.clear();
      }
      say(!s.server || !s.signedIn() ? TakNews::OFF : TakNews::NO_WIFI);
      retryIn_ = 0;
      return;
    }
    if (!tls_.isOpen()) {
      if (retryIn_ && ms - triedAt_ < retryIn_) {
        return;
      }
      say(TakNews::CONNECTING);
      TakTls::Who who;
      who.ca = s.ca;
      who.cert = s.cert;
      who.key = s.key;
      cut_.clear();
      bool ok = tls_.connect(os_, s.host, streamPort, who);
      triedAt_ = heardAt_ = pingAt_ = os_.ms();
      retryIn_ = std::min<uint32_t>(retryIn_ ? retryIn_ * 2 : 5000, 60000);              // also when it worked: some servers accept, and hang up at once
      say(ok ? TakNews::ONLINE : TakNews::TROUBLE, !ok && ranOut(s.cert, os_.utc()) ? "NOMAD's certificate has run out. Sign out, then connect again" : "");
      return;
    }
    if (ms - triedAt_ > 60000) {
      retryIn_ = 2500;                                  // a connection that lasts: after a break, quickly back
    }
    if (full()) {
      heardAt_ = ms;                                    // the screen is behind. The rest waits in the connection, nothing gets lost
    }
    for (int i = 0; i < 16 && !full(); i++) {
      int n = tls_.read(&part_[0], part_.size());
      if (n <= 0) {
        break;
      }
      heardAt_ = ms;
      cut_.feed(part_.data(), n, [this](const std::string &e) { heard({e, ""}); });
    }
    if (tls_.isOpen() && ms - heardAt_ > 25000 && ms - pingAt_ > 25000 && os_.utc()) {
      pingAt_ = ms;
      uint32_t now = os_.utc();
      tls_.write(os_, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<event version=\"2.0\" uid=\"" + xmlText(s.uid) + "-ping\" type=\"t-x-c-t\" time=\"" + Tak::when(now) + "\" start=\"" + Tak::when(now) + "\" stale=\"" + Tak::when(now + 10) +
                          "\" how=\"m-g\"><point lat=\"0.0\" lon=\"0.0\" hae=\"0.0\" ce=\"9999999.0\" le=\"9999999.0\"/><detail/></event>");
    }
    if (tls_.isOpen() && ms - heardAt_ > 90000) {
      tls_.drop();                                      // it does not even answer a ping
    }
    if (!tls_.isOpen()) {
      triedAt_ = ms;
      say(TakNews::TROUBLE, "The connection broke off. Trying again by itself");
    }
  }
  void deliver() {
    std::vector<TakOut> o;
    {
      std::lock_guard<std::mutex> g(lock_);
      o.swap(out_);
    }
    for (auto &m : o) {
      bool ok = false;
      switch (m.way) {
        case TakOut::SERVER: ok = tls_.isOpen() && tls_.write(os_, m.data); break;
        case TakOut::WIFI_ALL: ok = wifi.sendAll(false, m.data); break;
        case TakOut::WIFI_CHAT: ok = wifi.sendAll(true, m.data); break;
        case TakOut::WIFI_ONE: ok = !wifi.address.empty() && TakWifi::sendOne(m.host, m.port, m.data); break;
      }
      if (m.id) {
        std::lock_guard<std::mutex> g(lock_);
        sent_.push_back({m.id, ok});
      }
    }
  }
};
}  // namespace nomad
