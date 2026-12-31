// The password of a ZIP file. New files get AES-256, in the form of WinZip (AE-2), which 7-Zip and other programs open.
// The old way (ZipCrypto) is weak, so it is only read, never written.
#ifndef AN_ZIP_LOCK_H
#define AN_ZIP_LOCK_H
#include "crypto.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- SHA-1 with a key, only because the form asks for it ----------

typedef struct { uint32_t in[5], out[5]; } an_zip_mac; // the state after the block with the key

static uint32_t an_zip_turn(uint32_t x, int n) { return x << n | x >> (32 - n); }

static void an_zip_sha1(uint32_t *h, const unsigned char *p) {
  uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
  for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
  for (int i = 16; i < 80; i++) w[i] = an_zip_turn(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  for (int i = 0; i < 80; i++) {
    uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 || i >= 60 ? b ^ c ^ d : (b & c) | (b & d) | (c & d);
    uint32_t t = an_zip_turn(a, 5) + f + e + w[i] + (i < 20 ? 0x5A827999u : i < 40 ? 0x6ED9EBA1u : i < 60 ? 0x8F1BBCDCu : 0xCA62C1D6u);
    e = d, d = c, c = an_zip_turn(b, 30), b = a, a = t;
  }
  h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e;
}

// Goes on with `h`. `before`: how many bytes it has seen already, whole blocks.
static void an_zip_sha1_end(uint32_t h[5], const unsigned char *data, int64_t len, int64_t before, unsigned char out[20]) {
  unsigned char last[128] = {0};
  int64_t whole = len & ~(int64_t)63, rest = len - whole, size = rest < 56 ? 64 : 128;
  uint64_t bits = (uint64_t)(before + len) * 8;
  for (int64_t i = 0; i < whole; i += 64) an_zip_sha1(h, data + i);
  if (rest) memcpy(last, data + whole, (size_t)rest);
  last[rest] = 0x80;
  for (int i = 0; i < 8; i++) last[size - 1 - i] = (unsigned char)(bits >> (i * 8));
  for (int64_t i = 0; i < size; i += 64) an_zip_sha1(h, last + i);
  for (int i = 0; i < 20; i++) out[i] = (unsigned char)(h[i / 4] >> (24 - i % 4 * 8));
  an_wipe(last, sizeof last);
}

static void an_zip_mac_start(an_zip_mac *m, const unsigned char *key, int64_t len) {
  static const uint32_t first[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  unsigned char block[64] = {0};
  memcpy(m->in, first, sizeof first), memcpy(m->out, first, sizeof first);
  if (len > 64) {
    uint32_t h[5];
    memcpy(h, first, sizeof h);
    an_zip_sha1_end(h, key, len, 0, block);
  } else if (len) memcpy(block, key, (size_t)len);
  for (int i = 0; i < 64; i++) block[i] ^= 0x36;
  an_zip_sha1(m->in, block);
  for (int i = 0; i < 64; i++) block[i] ^= 0x36 ^ 0x5C;
  an_zip_sha1(m->out, block);
  an_wipe(block, sizeof block);
}

static void an_zip_mac_of(const an_zip_mac *m, const unsigned char *data, int64_t len, unsigned char out[20]) {
  uint32_t h[5];
  memcpy(h, m->in, sizeof h);
  an_zip_sha1_end(h, data, len, 64, out);
  memcpy(h, m->out, sizeof h);
  an_zip_sha1_end(h, out, 20, 64, out);
}

// PBKDF2 with 1,000 rounds. The form fixes that number, so a short password is still a weak one.
static void an_zip_keys(const an_str *password, const unsigned char *salt, int salt_len, unsigned char *out, int len) {
  an_zip_mac m;
  unsigned char start[20], u[20], sum[20];
  an_zip_mac_start(&m, (const unsigned char *)password->data, password->len);
  memcpy(start, salt, (size_t)salt_len);
  for (int block = 1; len > 0; block++, out += 20, len -= 20) {
    for (int i = 0; i < 4; i++) start[salt_len + i] = (unsigned char)(block >> (24 - i * 8));
    an_zip_mac_of(&m, start, salt_len + 4, u);
    memcpy(sum, u, 20);
    for (int round = 1; round < 1000; round++) {
      an_zip_mac_of(&m, u, 20, u);
      for (int i = 0; i < 20; i++) sum[i] ^= u[i];
    }
    memcpy(out, sum, (size_t)(len < 20 ? len : 20));
  }
  an_wipe(&m, sizeof m), an_wipe(u, sizeof u), an_wipe(sum, sizeof sum);
}

// ---------- AES, only the way that hides bytes: the counter way needs nothing else ----------

typedef struct { uint32_t mix[256], key[60]; unsigned char box[256]; int rounds; } an_zip_aes;

static void an_zip_aes_start(an_zip_aes *a, const unsigned char *key, int size) {
  unsigned char p = 1, q = 1;
  do { // the box of AES is made, not written down
    p = (unsigned char)(p ^ p << 1 ^ (p & 0x80 ? 0x1B : 0));
    q ^= (unsigned char)(q << 1), q ^= (unsigned char)(q << 2), q ^= (unsigned char)(q << 4);
    if (q & 0x80) q ^= 9;
    a->box[p] = (unsigned char)(q ^ (q << 1 | q >> 7) ^ (q << 2 | q >> 6) ^ (q << 3 | q >> 5) ^ (q << 4 | q >> 4) ^ 0x63);
  } while (p != 1);
  a->box[0] = 0x63;
  for (int i = 0; i < 256; i++) {
    uint32_t s = a->box[i], twice = (s << 1 ^ (s & 0x80 ? 0x1B : 0)) & 255;
    a->mix[i] = twice << 24 | s << 16 | s << 8 | (s ^ twice);
  }
  int words = size / 4;
  uint32_t turn = 1;
  a->rounds = words + 6;
  for (int i = 0; i < words; i++) a->key[i] = (uint32_t)key[i * 4] << 24 | (uint32_t)key[i * 4 + 1] << 16 | (uint32_t)key[i * 4 + 2] << 8 | key[i * 4 + 3];
  for (int i = words; i < 4 * (a->rounds + 1); i++) {
    uint32_t t = a->key[i - 1];
    if (i % words == 0) t = t << 8 | t >> 24;
    if (i % words == 0 || (words == 8 && i % words == 4)) t = (uint32_t)a->box[t >> 24] << 24 | (uint32_t)a->box[t >> 16 & 255] << 16 | (uint32_t)a->box[t >> 8 & 255] << 8 | a->box[t & 255];
    if (i % words == 0) t ^= turn << 24, turn = (turn << 1 ^ (turn & 0x80 ? 0x1B : 0)) & 255;
    a->key[i] = a->key[i - words] ^ t;
  }
}

static void an_zip_aes_block(const an_zip_aes *a, uint64_t number, unsigned char out[16]) {
  uint32_t s[4] = {__builtin_bswap32((uint32_t)number), __builtin_bswap32((uint32_t)(number >> 32)), 0, 0}, t[4];
  const uint32_t *k = a->key;
  for (int i = 0; i < 4; i++) s[i] ^= k[i];
  for (int round = 1; round < a->rounds; round++) {
    k += 4;
    for (int i = 0; i < 4; i++) {
      uint32_t x = a->mix[s[(i + 1) & 3] >> 16 & 255], y = a->mix[s[(i + 2) & 3] >> 8 & 255], z = a->mix[s[(i + 3) & 3] & 255];
      t[i] = a->mix[s[i] >> 24] ^ (x >> 8 | x << 24) ^ (y >> 16 | y << 16) ^ (z >> 24 | z << 8) ^ k[i];
    }
    memcpy(s, t, sizeof s);
  }
  k += 4;
  for (int i = 0; i < 4; i++) {
    uint32_t v = ((uint32_t)a->box[s[i] >> 24] << 24 | (uint32_t)a->box[s[(i + 1) & 3] >> 16 & 255] << 16 | (uint32_t)a->box[s[(i + 2) & 3] >> 8 & 255] << 8 | a->box[s[(i + 3) & 3] & 255]) ^ k[i];
    for (int j = 0; j < 4; j++) out[i * 4 + j] = (unsigned char)(v >> (24 - j * 8));
  }
}

// Hides the bytes, or shows them again: it is the same work.
static void an_zip_hide(const unsigned char *key, int size, const unsigned char *in, unsigned char *out, int64_t len) {
  an_zip_aes a;
  unsigned char b[16];
  an_zip_aes_start(&a, key, size);
  for (int64_t i = 0; i < len; i += 16) {
    an_zip_aes_block(&a, (uint64_t)(i / 16 + 1), b);
    for (int64_t k = 0, n = len - i < 16 ? len - i : 16; k < n; k++) out[i + k] = in[i + k] ^ b[k];
  }
  an_wipe(&a, sizeof a), an_wipe(b, sizeof b);
}

// ---------- One file ----------

#define AN_ZIP_LOCK_MORE 28 // 16 bytes of salt, 2 to know a wrong password, 10 to know changed bytes

// `out` has room for len + AN_ZIP_LOCK_MORE. The first 16 bytes are the salt, and are there already.
static void an_zip_lock(const an_str *password, const unsigned char *in, int64_t len, unsigned char *out) {
  unsigned char keys[66], mac[20];
  an_zip_mac m;
  an_zip_keys(password, out, 16, keys, 66);
  memcpy(out + 16, keys + 64, 2);
  an_zip_hide(keys, 32, in, out + 18, len);
  an_zip_mac_start(&m, keys + 32, 32);
  an_zip_mac_of(&m, out + 18, len, mac);
  memcpy(out + 18 + len, mac, 10);
  an_wipe(keys, sizeof keys), an_wipe(&m, sizeof m);
}

typedef enum { AN_ZIP_OPEN, AN_ZIP_WRONG_PASSWORD, AN_ZIP_CHANGED } an_zip_answer;

// The old way: three numbers that change with each byte.
static void an_zip_old_step(uint32_t k[3], unsigned char c) {
  uint32_t a = (k[0] ^ c) & 255, b;
  for (int i = 0; i < 8; i++) a = a >> 1 ^ (a & 1 ? 0xEDB88320u : 0);
  k[0] = k[0] >> 8 ^ a;
  k[1] = (k[1] + (k[0] & 255)) * 134775813u + 1;
  b = (k[2] ^ k[1] >> 24) & 255;
  for (int i = 0; i < 8; i++) b = b >> 1 ^ (b & 1 ? 0xEDB88320u : 0);
  k[2] = k[2] >> 8 ^ b;
}

// `strength`: 0 for the old way, else 1 to 3 for AES. `check`: what the old way must give at its place 12.
// Without `out`, it only looks if the password is right.
static an_zip_answer an_zip_unlock(const an_str *password, int strength, unsigned char check, const unsigned char *in, int64_t len, unsigned char *out) {
  if (!strength) {
    uint32_t k[3] = {0x12345678, 0x23456789, 0x34567890};
    for (int64_t i = 0; i < password->len; i++) an_zip_old_step(k, (unsigned char)password->data[i]);
    for (int64_t i = 0; i < (out ? len : 12); i++) {
      uint32_t t = (k[2] | 2) & 0xFFFF;
      unsigned char c = (unsigned char)(in[i] ^ (t * (t ^ 1) >> 8));
      an_zip_old_step(k, c);
      if (i == 11 && c != check) return AN_ZIP_WRONG_PASSWORD;
      if (i >= 12) out[i - 12] = c;
    }
    return AN_ZIP_OPEN;
  }
  int size = 8 + strength * 8, salt = size / 2;
  unsigned char keys[66], mac[20];
  an_zip_mac m;
  an_zip_answer answer = AN_ZIP_OPEN;
  an_zip_keys(password, in, salt, keys, size * 2 + 2);
  if (!an_same_secret(keys + size * 2, in + salt, 2)) answer = AN_ZIP_WRONG_PASSWORD;
  else if (out) {
    int64_t n = len - salt - 12;
    an_zip_mac_start(&m, keys + size, size);
    an_zip_mac_of(&m, in + salt + 2, n, mac);
    if (!an_same_secret(mac, in + len - 10, 10)) answer = AN_ZIP_CHANGED;
    else an_zip_hide(keys, size, in + salt + 2, out, n);
    an_wipe(&m, sizeof m);
  }
  an_wipe(keys, sizeof keys);
  return answer;
}

typedef struct { const an_str *password; const unsigned char *in; unsigned char *out; int64_t len; int strength; unsigned char check; an_zip_answer answer; } an_zip_lock_job;
static void an_zip_lock_work(void *data) {
  an_zip_lock_job *j = data;
  an_zip_lock(j->password, j->in, j->len, j->out);
}
static void an_zip_unlock_work(void *data) {
  an_zip_lock_job *j = data;
  j->answer = an_zip_unlock(j->password, j->strength, j->check, j->in, j->len, j->out);
}

#pragma GCC diagnostic pop
#endif
