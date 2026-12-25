// The checksum and the signature of an update, on a PC. The phone uses mbedTLS for the same.
#pragma once
#include <openssl/bio.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <string>

inline std::string sumOf(const uint8_t *d, size_t n) {
  uint8_t sum[32];
  char hex[65] = "";
  EVP_Digest(d, n, sum, nullptr, EVP_sha256(), nullptr);
  for (int i = 0; i < 32; i++) {
    snprintf(hex + i * 2, 3, "%02x", sum[i]);
  }
  return hex;
}
inline EVP_PKEY *makeKey() { return EVP_EC_gen("P-256"); }
inline std::string publicPart(EVP_PKEY *k) {
  BIO *b = BIO_new(BIO_s_mem());
  PEM_write_bio_PUBKEY(b, k);
  char *d;
  long n = BIO_get_mem_data(b, &d);
  std::string s(d, n);
  BIO_free(b);
  return s;
}
inline std::string signedBy(EVP_PKEY *k, const std::string &text) {
  uint8_t sig[200];
  size_t n = sizeof sig;
  EVP_MD_CTX *c = EVP_MD_CTX_new();
  EVP_DigestSignInit(c, nullptr, EVP_sha256(), nullptr, k);
  EVP_DigestSign(c, sig, &n, (const uint8_t *)text.data(), text.size());
  EVP_MD_CTX_free(c);
  return std::string((char *)sig, n);
}
inline bool isGenuine(const std::string &pem, const std::string &text, const std::string &sig) {
  BIO *b = BIO_new_mem_buf(pem.data(), pem.size());
  EVP_PKEY *k = PEM_read_bio_PUBKEY(b, nullptr, nullptr, nullptr);
  BIO_free(b);
  if (!k) {
    return false;
  }
  EVP_MD_CTX *c = EVP_MD_CTX_new();
  EVP_DigestVerifyInit(c, nullptr, EVP_sha256(), nullptr, k);
  bool ok = EVP_DigestVerify(c, (const uint8_t *)sig.data(), sig.size(), (const uint8_t *)text.data(), text.size()) == 1;
  EVP_MD_CTX_free(c);
  EVP_PKEY_free(k);
  return ok;
}
