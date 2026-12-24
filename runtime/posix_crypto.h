// Linux and macOS: the few calls of Windows that crypto.h uses, made with OpenSSL or with the CommonCrypto of macOS.
#ifndef AN_POSIX_CRYPTO_H
#define AN_POSIX_CRYPTO_H

typedef uintptr_t BCRYPT_ALG_HANDLE; // 0x31: SHA-1, 0x41: SHA-256, 0xA1 and 0xB1: HMAC with them
typedef unsigned char *PUCHAR;
typedef uintptr_t ULONG_PTR;
#define BCRYPT_USE_SYSTEM_PREFERRED_RNG 2
#define BCryptGenRandom(alg, out, len, how) (an_system_random(out, len) ? 0 : -1)
#define BCryptDeriveKeyPBKDF2(alg, password, len, salt, salt_len, rounds, out, out_len, how) an_system_pbkdf2(password, len, salt, salt_len, rounds, out, out_len)

#ifdef __APPLE__
extern unsigned char *CC_SHA1(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA256(const void *, uint32_t, unsigned char *);
extern void CCHmac(uint32_t, const void *, size_t, const void *, size_t, void *);
extern int CCKeyDerivationPBKDF(uint32_t, const char *, size_t, const uint8_t *, size_t, uint32_t, unsigned, uint8_t *, size_t);

static LONG an_cng_hash(BCRYPT_ALG_HANDLE alg, PUCHAR key, ULONG key_len, PUCHAR data, ULONG len, PUCHAR out, ULONG out_len) {
  bool one = (alg & 0xF0) == 0x30 || (alg & 0xF0) == 0xA0;
  if (out_len != (one ? 20u : 32u)) return -1;
  if (!data) data = (PUCHAR)"";
  if (alg == 0x31) CC_SHA1(data, len, out);
  else if (alg == 0x41) CC_SHA256(data, len, out);
  else CCHmac(one ? 0 : 2, key ? key : (PUCHAR)"", key_len, data, len, out);
  return 0;
}

static LONG an_system_pbkdf2(PUCHAR password, ULONG len, PUCHAR salt, ULONG salt_len, uint64_t rounds, void *out, ULONG out_len) {
  return CCKeyDerivationPBKDF(2, password ? (const char *)password : "", len, salt, salt_len, 3, (unsigned)rounds, out, out_len);
}
#else
static struct {
  const void *(*sha1)(void), *(*sha256)(void);
  int (*digest)(const void *, size_t, unsigned char *, unsigned *, const void *, void *);
  unsigned char *(*hmac)(const void *, const void *, int, const unsigned char *, size_t, unsigned char *, unsigned *);
  int (*pbkdf2)(const char *, int, const unsigned char *, int, int, const void *, int, unsigned char *);
} an_openssl;

static void an_openssl_load(void) {
  static const char *const names[] = {"libcrypto.so.3", "libcrypto.so.4", "libcrypto.so.1.1", "libcrypto.so", NULL};
  void *l = an_library_open(names);
  if (l) {
    *(void **)&an_openssl.sha1 = dlsym(l, "EVP_sha1");
    *(void **)&an_openssl.sha256 = dlsym(l, "EVP_sha256");
    *(void **)&an_openssl.digest = dlsym(l, "EVP_Digest");
    *(void **)&an_openssl.hmac = dlsym(l, "HMAC");
    *(void **)&an_openssl.pbkdf2 = dlsym(l, "PKCS5_PBKDF2_HMAC");
  }
  if (an_openssl.sha1 && an_openssl.sha256 && an_openssl.digest && an_openssl.hmac && an_openssl.pbkdf2) return;
  static const char missing[] = "Error: This program needs OpenSSL (libcrypto), but it was not found. On Ubuntu and Debian: sudo apt install openssl\n";
  if (write(2, missing, sizeof missing - 1) < 0) {}
  _exit(1); // also from another thread
}
static void an_openssl_need(void) {
  static pthread_once_t once = PTHREAD_ONCE_INIT;
  pthread_once(&once, an_openssl_load);
}

static LONG an_cng_hash(BCRYPT_ALG_HANDLE alg, PUCHAR key, ULONG key_len, PUCHAR data, ULONG len, PUCHAR out, ULONG out_len) {
  an_openssl_need();
  bool one = (alg & 0xF0) == 0x30 || (alg & 0xF0) == 0xA0;
  const void *kind = one ? an_openssl.sha1() : an_openssl.sha256();
  if (out_len != (one ? 20u : 32u)) return -1;
  if (!data) data = (PUCHAR)"";
  if (alg < 0x80) return an_openssl.digest(data, len, out, NULL, kind, NULL) == 1 ? 0 : -1;
  return an_openssl.hmac(kind, key ? key : (PUCHAR)"", (int)key_len, data, len, out, NULL) ? 0 : -1;
}

static LONG an_system_pbkdf2(PUCHAR password, ULONG len, PUCHAR salt, ULONG salt_len, uint64_t rounds, void *out, ULONG out_len) {
  an_openssl_need();
  if (rounds > INT32_MAX) return -1;
  return an_openssl.pbkdf2(password ? (const char *)password : "", (int)len, salt, (int)salt_len, (int)rounds, an_openssl.sha256(), (int)out_len, out) == 1 ? 0 : -1;
}
#endif
#endif
