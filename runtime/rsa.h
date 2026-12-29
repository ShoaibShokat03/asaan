// A signature with an RSA key (RS256: PKCS #1 v1.5 with SHA-256), as Google wants it from a server. hash.signRsa(data, key)
// The key is text with -----BEGIN PRIVATE KEY-----, from 2048 to 4096 bits. Every bit of the key costs the same work.
#ifndef AN_RSA_H
#define AN_RSA_H
#define AN_RSA_WORDS 128 // of 32 bits

typedef struct { uint32_t w[AN_RSA_WORDS]; } an_rsa_number; // the smallest word first

typedef struct { const unsigned char *at, *end; } an_der;
// The next part with this mark. False: the key is not as it must be.
static bool an_der_part(an_der *d, unsigned char mark, an_der *inside) {
  if (d->end - d->at < 2 || *d->at++ != mark) return false;
  size_t len = *d->at++;
  if (len & 128) {
    int count = len & 127;
    if (count < 1 || count > 3 || d->end - d->at < count) return false;
    for (len = 0; count--;) len = len << 8 | *d->at++;
  }
  if ((size_t)(d->end - d->at) < len) return false;
  *inside = (an_der){d->at, d->at + len};
  d->at += len;
  return true;
}

static bool an_rsa_read(an_der *d, an_rsa_number *n, int *bits) {
  an_der v;
  if (!an_der_part(d, 2, &v)) return false;
  while (v.at < v.end && !*v.at) v.at++;
  size_t len = (size_t)(v.end - v.at);
  if (!len || len > AN_RSA_WORDS * 4) return false;
  memset(n, 0, sizeof *n);
  for (size_t i = 0; i < len; i++) n->w[i / 4] |= (uint32_t)v.end[-1 - (ptrdiff_t)i] << (i % 4 * 8);
  if (bits) *bits = (int)len * 8 - __builtin_clz(*v.at) + 24;
  return true;
}

// r = a * b / 2^(32 * words), modulo n (Montgomery). n is odd, and minus = -1/n for the lowest word.
static void an_rsa_times(uint32_t *r, const uint32_t *a, const uint32_t *b, const uint32_t *n, uint32_t minus, int words) {
  uint32_t t[AN_RSA_WORDS + 2] = {0}, less[AN_RSA_WORDS];
  for (int i = 0; i < words; i++) {
    uint64_t carry = 0;
    for (int k = 0; k < words; k++) carry += (uint64_t)a[k] * b[i] + t[k], t[k] = (uint32_t)carry, carry >>= 32;
    carry += t[words], t[words] = (uint32_t)carry, t[words + 1] = (uint32_t)(carry >> 32);
    uint32_t m = t[0] * minus;
    carry = ((uint64_t)m * n[0] + t[0]) >> 32;
    for (int k = 1; k < words; k++) carry += (uint64_t)m * n[k] + t[k], t[k - 1] = (uint32_t)carry, carry >>= 32;
    carry += t[words], t[words - 1] = (uint32_t)carry, t[words] = t[words + 1] + (uint32_t)(carry >> 32);
  }
  int64_t borrow = 0;
  for (int k = 0; k < words; k++) borrow += (int64_t)t[k] - n[k], less[k] = (uint32_t)borrow, borrow >>= 32;
  uint32_t keep = 0u - (uint32_t)((int64_t)t[words] + borrow < 0); // all ones: t was already smaller than n
  for (int k = 0; k < words; k++) r[k] = (t[k] & keep) | (less[k] & ~keep);
}

static bool an_rsa_sign(const unsigned char *key, size_t key_len, const void *data, size_t len, unsigned char *out, int *out_len) {
  an_der all = {key, key + key_len}, body, part, inner;
  an_rsa_number n, e, d;
  int bits;
  unsigned char hash[AN_HASH];
  if (!an_der_part(&all, 0x30, &body)) return false;
  if (!an_der_part(&body, 2, &part)) return false; // the version
  if (body.at < body.end && *body.at == 0x30) { // PKCS #8: the kind of key, and the key itself inside
    if (!an_der_part(&body, 0x30, &part) || !an_der_part(&body, 4, &part) || !an_der_part(&part, 0x30, &inner)) return false;
    body = inner;
    if (!an_der_part(&body, 2, &part)) return false;
  }
  if (!an_rsa_read(&body, &n, &bits) || !an_rsa_read(&body, &e, NULL) || !an_rsa_read(&body, &d, NULL)) return false;
  if (bits < 2048 || !(n.w[0] & 1) || !an_sha256(data, len, hash)) return false;
  int size = (bits + 7) / 8, words = (size + 3) / 4;
  static const unsigned char kind[] = {0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20};
  unsigned char text[AN_RSA_WORDS * 4];
  memset(text, 0xff, (size_t)size);
  text[0] = 0, text[1] = 1, text[size - AN_HASH - (int)sizeof kind - 1] = 0;
  memcpy(text + size - AN_HASH - sizeof kind, kind, sizeof kind);
  memcpy(text + size - AN_HASH, hash, AN_HASH);
  an_rsa_number m = {0}, one = {0}, r = {0}, square = {0}, other;
  for (int i = 0; i < size; i++) m.w[i / 4] |= (uint32_t)text[size - 1 - i] << (i % 4 * 8);
  uint32_t inverse = 1;
  for (int i = 0; i < 5; i++) inverse *= 2 - n.w[0] * inverse;
  uint32_t minus = 0u - inverse;
  // 2^(64 * words) modulo n, by doubling
  square.w[0] = 1;
  for (int i = 0; i < 64 * words; i++) {
    uint32_t top = square.w[words - 1] >> 31;
    int64_t borrow = 0;
    for (int k = words - 1; k > 0; k--) square.w[k] = square.w[k] << 1 | square.w[k - 1] >> 31;
    square.w[0] <<= 1;
    for (int k = 0; k < words; k++) borrow += (int64_t)square.w[k] - n.w[k], other.w[k] = (uint32_t)borrow, borrow >>= 32;
    if (top || !borrow) memcpy(square.w, other.w, (size_t)words * 4);
  }
  one.w[0] = 1;
  an_rsa_times(r.w, one.w, square.w, n.w, minus, words);
  an_rsa_times(m.w, m.w, square.w, n.w, minus, words);
  for (int i = words * 32; i--;) {
    an_rsa_times(r.w, r.w, r.w, n.w, minus, words);
    an_rsa_times(other.w, r.w, m.w, n.w, minus, words);
    uint32_t take = 0u - (d.w[i / 32] >> (i % 32) & 1);
    for (int k = 0; k < words; k++) r.w[k] = (other.w[k] & take) | (r.w[k] & ~take);
  }
  an_rsa_times(r.w, r.w, one.w, n.w, minus, words);
  for (int i = 0; i < size; i++) out[size - 1 - i] = (unsigned char)(r.w[i / 4] >> (i % 4 * 8));
  *out_len = size;
  an_wipe(&d, sizeof d);
  return true;
}

static an_str *an_hash_sign_rsa(const an_str *data, const an_str *key, int line) {
  unsigned char *raw = an_get((size_t)key->len + 1), out[AN_RSA_WORDS * 4];
  int size = 0, bits = 0;
  size_t used = 0;
  uint32_t kept = 0;
  bool ok = true, inside = false;
  for (int64_t i = 0; i < key->len; i++) { // the lines between -----BEGIN and -----END
    char c = key->data[i];
    if (c == '-') {
      if (inside) break;
      while (i < key->len && key->data[i] != '\n') i++;
      inside = true;
      continue;
    }
    int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
    if (v < 0) { ok &= c == '=' || c == '\n' || c == '\r' || c == ' '; continue; }
    kept = kept << 6 | (uint32_t)v, bits += 6;
    if (bits >= 8) bits -= 8, raw[used++] = (unsigned char)(kept >> bits);
  }
  ok = ok && an_rsa_sign(raw, used, data->data, (size_t)data->len, out, &size);
  an_wipe(raw, (size_t)key->len + 1);
  free(raw);
  if (!ok) return an_fail(an_from_c("This is not a private RSA key of 2048 to 4096 bits"), false, line), NULL;
  an_str *s = an_new_text(size);
  memcpy(s->data, out, (size_t)size);
  return s;
}
#endif
