// Random bytes, SHA-256, HMAC, and password hashing.
// Everything here works with plain bytes, so a worker thread may call it.
// SHA-256, HMAC, PBKDF2 and the random numbers come from Windows (bcrypt.dll).
// Programs that use this must be linked with -lbcrypt. It needs Windows 10 or newer.
#ifndef AN_CRYPTO_H
#define AN_CRYPTO_H
#include "runtime.h"
#ifndef _WIN32
#include "posix_crypto.h"
#else
// runtime.h declares this one in its own way, so hide the official one.
#define SetUnhandledExceptionFilter an_hidden_SetUnhandledExceptionFilter
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef SetUnhandledExceptionFilter
#include <bcrypt.h>
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// Every call to the system that can fail goes through this, so that the tests can make it fail.
#ifndef AN_SYS
#define AN_SYS(call, failure) (call)
#endif

// Runs slow work on another thread and pauses only this task. It must come back only after
// the work has ended, because the work writes to the memory of the task.
// Include task.h before this file to get that; without it, the work is simply done here.
#ifndef AN_OFF_THREAD
#ifdef AN_TASK_H
#define AN_OFF_THREAD(work, data) an_off_thread(work, data)
#else
#define AN_OFF_THREAD(work, data) work(data)
#endif
#endif

#define AN_HASH 32 // bytes in a SHA-256 or HMAC result

// These are missing in some header files.
#ifdef _WIN32
LONG __stdcall an_cng_hash(BCRYPT_ALG_HANDLE, PUCHAR, ULONG, PUCHAR, ULONG, PUCHAR, ULONG) __asm__("BCryptHash");
#endif
#define AN_CNG_SHA256 ((BCRYPT_ALG_HANDLE)(ULONG_PTR)0x41)
#define AN_CNG_HMAC ((BCRYPT_ALG_HANDLE)(ULONG_PTR)0xB1)

// Clears secrets. The empty asm says that someone may still read the memory; without it, the
// compiler can leave the memset out.
static void an_wipe(void *p, size_t len) {
  if (len) memset(p, 0, len);
  __asm__ volatile("" : : "r"(p) : "memory");
}

// The time does not depend on where the first difference is.
static bool an_same_secret(const void *a, const void *b, size_t len) {
  const volatile unsigned char *x = a, *y = b;
  unsigned different = 0;
  for (size_t i = 0; i < len; i++) different |= x[i] ^ y[i];
  return !different;
}

// False means there are no random bytes. The caller must then stop, never go on without them.
static bool an_random(void *out, size_t len) {
  if (len <= INT32_MAX && !AN_SYS(BCryptGenRandom(NULL, out, (ULONG)len, BCRYPT_USE_SYSTEM_PREFERRED_RNG), -1)) return true;
  an_wipe(out, len);
  return false;
}

static bool an_sha256(const void *data, size_t len, unsigned char out[AN_HASH]) {
  return len <= INT32_MAX && !AN_SYS(an_cng_hash(AN_CNG_SHA256, NULL, 0, (PUCHAR)data, (ULONG)len, out, AN_HASH), -1);
}

static bool an_hmac(const void *key, size_t key_len, const void *data, size_t len, unsigned char out[AN_HASH]) {
  return key_len <= INT32_MAX && len <= INT32_MAX &&
         !AN_SYS(an_cng_hash(AN_CNG_HMAC, (PUCHAR)key, (ULONG)key_len, (PUCHAR)data, (ULONG)len, out, AN_HASH), -1);
}

static bool an_pbkdf2(const void *password, size_t len, const void *salt, size_t salt_len, uint64_t rounds, void *out, size_t out_len) {
  return len <= INT32_MAX && salt_len <= INT32_MAX && out_len <= INT32_MAX &&
         !AN_SYS(BCryptDeriveKeyPBKDF2(AN_CNG_HMAC, (PUCHAR)password, (ULONG)len, (PUCHAR)salt, (ULONG)salt_len, rounds, out, (ULONG)out_len, 0), -1);
}

// ---------- Bytes as text ----------

// Base64 without `=` at the end. With `url`, the letters are safe in addresses and cookies.
#define AN_BASE64_SIZE(bytes) (((bytes) * 4 + 2) / 3)

// `out` needs AN_BASE64_SIZE(len) + 1 bytes.
static void an_to_base64(const void *data, size_t len, bool url, char *out) {
  static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
  const unsigned char *p = data;
  size_t size = AN_BASE64_SIZE(len);
  for (size_t i = 0; i < size; i++) {
    size_t at = i * 6 / 8;
    unsigned two = (unsigned)p[at] << 8 | (at + 1 < len ? p[at + 1] : 0), n = two >> (10 - i * 6 % 8) & 63;
    out[i] = n < 62 ? letters[n] : n == 62 ? (url ? '-' : '+') : (url ? '_' : '/');
  }
  out[size] = 0;
}

// Reads exactly `out_len` bytes. Each value has only one correct way to write it.
static bool an_from_base64(const char *text, size_t len, bool url, void *out, size_t out_len) {
  unsigned char *to = out;
  if (len != AN_BASE64_SIZE(out_len)) return false;
  unsigned bits = 0;
  int have = 0;
  size_t done = 0;
  for (size_t i = 0; i < len; i++) {
    char c = text[i];
    int n = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
          : c == (url ? '-' : '+') ? 62 : c == (url ? '_' : '/') ? 63 : -1;
    if (n < 0) return false;
    bits = bits << 6 | (unsigned)n;
    have += 6;
    if (have >= 8) {
      have -= 8;
      to[done++] = (unsigned char)(bits >> have);
      bits &= (1u << have) - 1;
    }
  }
  return !bits;
}

// ---------- scrypt (RFC 7914) ----------

// Windows has only PBKDF2 for passwords. That needs almost no memory, so graphics cards guess
// very fast. scrypt also needs a lot of memory for each guess. It is built on the PBKDF2 of
// Windows; only the mixing step in the middle is written here, exactly as in the RFC.
// The four rows of a block are kept as diagonals, so that the processor can do four sums at once.

typedef uint32_t an_four __attribute__((vector_size(16), may_alias));
#define AN_TURN32(x, n) ((x) << (n) | (x) >> (32 - (n)))
#ifdef __clang__
#define AN_ROWS(x, a, b, c, d) __builtin_shufflevector(x, x, a, b, c, d)
#else
#define AN_ROWS(x, a, b, c, d) __builtin_shuffle(x, (an_four){a, b, c, d})
#endif

// Mixes `count` blocks of 64 bytes from `in` into `out`. Even blocks go to the first half.
// Always optimized: without this, a quick build of a program would sign people in very slowly.
static __attribute__((optimize("O2"))) void an_scrypt_block(const an_four *in, an_four *out, size_t count) {
  const an_four *last = in + (count - 1) * 4;
  an_four a = last[0], b = last[1], c = last[2], d = last[3];
  for (size_t i = 0; i < count; i++) {
    const an_four *from = in + i * 4;
    an_four a0 = a ^= from[0], b0 = b ^= from[1], c0 = c ^= from[2], d0 = d ^= from[3];
    for (int round = 0; round < 8; round += 2) {
      b ^= AN_TURN32(a + d, 7);
      c ^= AN_TURN32(b + a, 9);
      d ^= AN_TURN32(c + b, 13);
      a ^= AN_TURN32(d + c, 18);
      b = AN_ROWS(b, 3, 0, 1, 2), c = AN_ROWS(c, 2, 3, 0, 1), d = AN_ROWS(d, 1, 2, 3, 0);
      d ^= AN_TURN32(a + b, 7);
      c ^= AN_TURN32(d + a, 9);
      b ^= AN_TURN32(c + d, 13);
      a ^= AN_TURN32(b + c, 18);
      b = AN_ROWS(b, 1, 2, 3, 0), c = AN_ROWS(c, 2, 3, 0, 1), d = AN_ROWS(d, 3, 0, 1, 2);
    }
    an_four *to = out + (i / 2 + (i & 1) * (count / 2)) * 4;
    to[0] = a += a0, to[1] = b += b0, to[2] = c += c0, to[3] = d += d0;
  }
}

// `x` holds 128 * r bytes, `y` is space for the same, `v` for n times as much.
static __attribute__((optimize("O2"))) void an_scrypt_mix(an_four *x, an_four *y, an_four *v, uint32_t n, size_t r) {
  size_t fours = r * 8;
  for (uint32_t i = 0; i < n; i++) {
    memcpy(v + i * fours, x, fours * 16);
    an_scrypt_block(x, y, r * 2);
    memcpy(x, y, fours * 16);
  }
  for (uint32_t i = 0; i < n; i++) {
    const an_four *old = v + (x[fours - 4][0] & (n - 1)) * fours;
    for (size_t k = 0; k < fours; k++) x[k] ^= old[k];
    an_scrypt_block(x, y, r * 2);
    memcpy(x, y, fours * 16);
  }
}

// log_n: the memory and time double with each step. Uses 128 * r * 2^log_n bytes.
typedef struct { int log_n, r, p; } an_scrypt_cost;

#define AN_SCRYPT_MOST_MEMORY (256 << 20)
static bool an_scrypt_cost_ok(const an_scrypt_cost *c) {
  if (c->log_n < 1 || c->log_n > 20 || c->r < 1 || c->r > 32 || c->p < 1 || c->p > 16) return false;
  int64_t memory = (int64_t)128 * c->r << c->log_n;
  return memory <= AN_SCRYPT_MOST_MEMORY && memory * c->p <= (int64_t)1 << 30;
}

// False when the cost is not allowed, there is not enough memory, or Windows gives an error.
static bool an_scrypt(const void *password, size_t len, const void *salt, size_t salt_len, const an_scrypt_cost *cost, void *out, size_t out_len) {
  if (!an_scrypt_cost_ok(cost)) return false;
  size_t r = (size_t)cost->r, p = (size_t)cost->p, size = 128 * r;
  uint32_t n = 1u << cost->log_n;
  size_t all = size * (p + 2 + n);
  char *memory = AN_SYS(malloc(all + 16), NULL);
  if (!memory) return false;
  an_four *blocks = (an_four *)(((uintptr_t)memory + 15) & ~(uintptr_t)15), *x = blocks + p * r * 8, *y = x + r * 8, *v = y + r * 8;
  bool ok = an_pbkdf2(password, len, salt, salt_len, 1, blocks, size * p);
  for (size_t i = 0; ok && i < p; i++) {
    uint32_t *b = (uint32_t *)(blocks + i * r * 8), *d = (uint32_t *)x; // the bytes are already in the order that Intel and ARM use
    for (size_t k = 0; k < r * 2; k++)
      for (size_t w = 0; w < 16; w++) d[k * 16 + w] = b[k * 16 + w * 5 % 16];
    an_scrypt_mix(x, y, v, n, r);
    for (size_t k = 0; k < r * 2; k++)
      for (size_t w = 0; w < 16; w++) b[k * 16 + w * 5 % 16] = d[k * 16 + w];
  }
  ok = ok && an_pbkdf2(password, len, blocks, size * p, 1, out, out_len);
  an_wipe(memory, all + 16); // anyone who reads this could try passwords quickly
  free(memory);
  if (!ok) an_wipe(out, out_len);
  return ok;
}

// ---------- Passwords ----------

// 32 MB and three passes: one of the settings that OWASP advises for scrypt. The other ones with
// more memory are as strong, but then a few sign-ins at once could use up a small server.
// Raise these when computers get faster: old hashes keep working, because each one says its own cost.
static const an_scrypt_cost an_password_cost = {15, 8, 3};

#define AN_PASSWORD_MOST 1024 // bytes in a password
#define AN_PASSWORD_TEXT 128  // enough for a stored hash and its zero
#define AN_PASSWORD_SALT 16

typedef enum { AN_PASSWORD_WRONG, AN_PASSWORD_RIGHT, AN_PASSWORD_NO_ANSWER } an_password_result;

// Makes text such as $scrypt$ln=15,r=8,p=3$SALT$HASH, the usual way to write a scrypt hash.
// False when the password is too long, or there is no memory or no random salt.
static bool an_password_hash(const char *password, size_t len, const an_scrypt_cost *cost, char out[AN_PASSWORD_TEXT]) {
  unsigned char salt[AN_PASSWORD_SALT], hash[AN_HASH];
  char salt_text[AN_BASE64_SIZE(AN_PASSWORD_SALT) + 1], hash_text[AN_BASE64_SIZE(AN_HASH) + 1];
  if (!cost) cost = &an_password_cost;
  out[0] = 0;
  if (len > AN_PASSWORD_MOST || !an_random(salt, sizeof salt) || !an_scrypt(password, len, salt, sizeof salt, cost, hash, sizeof hash)) return false;
  an_to_base64(salt, sizeof salt, false, salt_text);
  an_to_base64(hash, sizeof hash, false, hash_text);
  snprintf(out, AN_PASSWORD_TEXT, "$scrypt$ln=%d,r=%d,p=%d$%s$%s", cost->log_n, cost->r, cost->p, salt_text, hash_text);
  return true;
}

// Reads `name` and then a number of 1 or 2 digits, without a 0 in front.
static bool an_password_number(const char **at, const char *end, const char *name, int *out) {
  size_t n = strlen(name);
  if ((size_t)(end - *at) < n || memcmp(*at, name, n)) return false;
  const char *p = *at + n, *start = p;
  for (*out = 0; p < end && *p >= '0' && *p <= '9' && p - start < 2; p++) *out = *out * 10 + (*p - '0');
  *at = p;
  return p > start && *start != '0';
}

static bool an_password_read(const char *stored, size_t len, an_scrypt_cost *cost, unsigned char salt[AN_PASSWORD_SALT], unsigned char hash[AN_HASH]) {
  const size_t salt_size = AN_BASE64_SIZE(AN_PASSWORD_SALT), hash_size = AN_BASE64_SIZE(AN_HASH);
  const char *p = stored, *end = stored + len;
  return an_password_number(&p, end, "$scrypt$ln=", &cost->log_n) && an_password_number(&p, end, ",r=", &cost->r) && an_password_number(&p, end, ",p=", &cost->p) &&
         an_scrypt_cost_ok(cost) && (size_t)(end - p) == salt_size + hash_size + 2 && p[0] == '$' && p[salt_size + 1] == '$' &&
         an_from_base64(p + 1, salt_size, false, salt, AN_PASSWORD_SALT) && an_from_base64(p + salt_size + 2, hash_size, false, hash, AN_HASH);
}

// `stored` can be NULL, when there is no such account. That, and a hash that cannot be read, takes
// as long as a wrong password. `cost` is what new hashes use now; NULL for the normal one.
// NO_ANSWER means there was no memory: nobody knows if the password is right.
static an_password_result an_password_check(const char *password, size_t len, const char *stored, size_t stored_len, const an_scrypt_cost *cost) {
  an_scrypt_cost c;
  unsigned char salt[AN_PASSWORD_SALT] = {0}, want[AN_HASH] = {0}, hash[AN_HASH];
  bool real = stored && len <= AN_PASSWORD_MOST && an_password_read(stored, stored_len, &c, salt, want);
  if (!real) c = cost ? *cost : an_password_cost;
  if (!an_scrypt(password, len > AN_PASSWORD_MOST ? AN_PASSWORD_MOST : len, salt, sizeof salt, &c, hash, sizeof hash)) return AN_PASSWORD_NO_ANSWER;
  bool same = an_same_secret(hash, want, sizeof hash);
  an_wipe(hash, sizeof hash);
  return same && real ? AN_PASSWORD_RIGHT : AN_PASSWORD_WRONG;
}

// True when the hash was made with other settings than new ones get. After a correct sign-in,
// the program can then save a new hash.
static bool an_password_is_old(const char *stored, size_t len, const an_scrypt_cost *cost) {
  an_scrypt_cost c;
  unsigned char salt[AN_PASSWORD_SALT], hash[AN_HASH];
  if (!cost) cost = &an_password_cost;
  return !an_password_read(stored, len, &c, salt, hash) || c.log_n != cost->log_n || c.r != cost->r || c.p != cost->p;
}

// The same work as one block of plain bytes, for a worker thread.
typedef struct {
  char password[AN_PASSWORD_MOST];
  size_t len;
  char stored[AN_PASSWORD_TEXT]; // to check: the stored hash. To make one: the result
  size_t stored_len;
  bool check, has_stored;
  an_scrypt_cost cost;
  an_password_result result;     // to make one: RIGHT when it worked
} an_password_job;

static void an_password_work(void *data) {
  an_password_job *j = data;
  if (j->check) j->result = an_password_check(j->password, j->len, j->has_stored ? j->stored : NULL, j->stored_len, &j->cost);
  else j->result = an_password_hash(j->password, j->len, &j->cost, j->stored) ? AN_PASSWORD_RIGHT : AN_PASSWORD_NO_ANSWER;
  an_wipe(j->password, sizeof j->password);
}

#pragma GCC diagnostic pop
#endif
