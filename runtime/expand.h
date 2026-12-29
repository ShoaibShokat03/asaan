// Makes bytes smaller, and back: data.compress() and data.expand(max: "50 mb"). gzip.h makes them smaller, and this part opens
// them again (RFC 1951 and 1952). zip.h uses it too. The bytes can come from a visitor, so nothing in them is believed.
#ifndef AN_EXPAND_H
#define AN_EXPAND_H
#ifndef AN_ONE // runtime.h has no guard of its own
#include "runtime.h"
#endif
#include "gzip.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_EXPAND_MOST ((int64_t)1 << 30) // in memory as one piece

typedef enum { AN_EXPAND_GOOD, AN_EXPAND_BROKEN, AN_EXPAND_TOO_BIG, AN_EXPAND_MEMORY } an_expand_result;
typedef struct { uint16_t fast[1024], many[16], symbols[288]; } an_expand_codes; // fast: symbol << 4 | bits, for codes of at most 10 bits
typedef struct {
  const unsigned char *in;
  int64_t len, at;
  uint64_t bits;
  int count; // of the bits that were read and not used yet
  unsigned char *out;
  int64_t room, made, first, most; // first: where this part starts. most: `out` may grow up to here. 0: it stays as it is
  an_expand_result result;
  an_expand_codes lit, dist;
} an_expand;

static uint32_t an_crc32(const void *data, int64_t len) {
  static const uint32_t part[16] = {0, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
  const unsigned char *p = data;
  uint32_t c = ~0u;
  for (int64_t i = 0; i < len; i++) {
    c ^= p[i];
    c = c >> 4 ^ part[c & 15];
    c = c >> 4 ^ part[c & 15];
  }
  return ~c;
}

static uint32_t an_little16(const unsigned char *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t an_little32(const unsigned char *p) { return an_little16(p) | an_little16(p + 2) << 16; }

static bool an_expand_bad(an_expand *z, an_expand_result result) { return z->result = result, false; }

static bool an_expand_room(an_expand *z, int64_t more) {
  if (more <= z->room - z->made) return true;
  if (more > z->most - z->made) return an_expand_bad(z, AN_EXPAND_TOO_BIG);
  int64_t room = z->room;
  while (room - z->made < more) room = room < 4096 ? 8192 : room * 2;
  if (room > z->most) room = z->most;
  unsigned char *out = realloc(z->out, (size_t)room);
  if (!out) return an_expand_bad(z, AN_EXPAND_MEMORY);
  z->out = out, z->room = room;
  return true;
}

static inline void an_expand_fill(an_expand *z) {
  while (z->count <= 56 && z->at < z->len) z->bits |= (uint64_t)z->in[z->at++] << z->count, z->count += 8;
}

static inline void an_expand_drop(an_expand *z, int count) { z->bits >>= count, z->count -= count; }

static int an_expand_bits(an_expand *z, int count) { // -1 at the end
  an_expand_fill(z);
  if (z->count < count) return -1;
  int v = (int)(z->bits & ((1u << count) - 1));
  an_expand_drop(z, count);
  return v;
}

static bool an_expand_make(an_expand_codes *c, const uint8_t *size, int count) {
  int next[16] = {0}, left = 1, code = 0, at = 0;
  memset(c, 0, sizeof *c);
  for (int i = 0; i < count; i++) c->many[size[i]]++;
  c->many[0] = 0;
  for (int n = 1; n < 16; n++) {
    if ((left = left * 2 - c->many[n]) < 0) return false; // more codes than there can be
    if (n < 15) next[n + 1] = next[n] + c->many[n];
  }
  for (int i = 0; i < count; i++) if (size[i]) c->symbols[next[size[i]]++] = (uint16_t)i;
  for (int n = 1; n <= 10; n++, code <<= 1)
    for (int k = 0; k < c->many[n]; k++, code++, at++) {
      int turned = 0;
      for (int b = 0; b < n; b++) turned = turned << 1 | (code >> b & 1);
      for (int i = turned; i < 1024; i += 1 << n) c->fast[i] = (uint16_t)(c->symbols[at] << 4 | n);
    }
  return true;
}

static inline int an_expand_symbol(an_expand *z, const an_expand_codes *c) { // -1: broken
  an_expand_fill(z);
  int e = c->fast[z->bits & 1023], n = e & 15;
  if (n) {
    if (z->count < n) return -1;
    an_expand_drop(z, n);
    return e >> 4;
  }
  int code = 0, first = 0, at = 0;
  for (n = 1; n < 16 && n <= z->count; n++) {
    code |= (int)(z->bits >> (n - 1) & 1);
    int many = c->many[n];
    if (code - many < first) return an_expand_drop(z, n), c->symbols[at + code - first];
    at += many;
    first = (first + many) << 1;
    code <<= 1;
  }
  return -1;
}

// The sizes of the codes, which are written with codes themselves.
static bool an_expand_tables(an_expand *z) {
  static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  uint8_t size[320] = {0};
  int lits = an_expand_bits(z, 5), dists = an_expand_bits(z, 5), smalls = an_expand_bits(z, 4), at = 0;
  if (lits < 0 || dists < 0 || smalls < 0 || lits > 29 || dists > 29) return false;
  lits += 257, dists += 1;
  for (int i = 0; i < smalls + 4; i++) {
    int v = an_expand_bits(z, 3);
    if (v < 0) return false;
    size[order[i]] = (uint8_t)v;
  }
  if (!an_expand_make(&z->lit, size, 19)) return false;
  memset(size, 0, sizeof size);
  while (at < lits + dists) {
    int what = an_expand_symbol(z, &z->lit), many = 1, value = what;
    if (what < 0) return false;
    if (what > 15) {
      many = an_expand_bits(z, what == 16 ? 2 : what == 17 ? 3 : 7);
      if (many < 0 || (what == 16 && !at)) return false;
      value = what == 16 ? size[at - 1] : 0;
      many += what == 18 ? 11 : 3;
    }
    if (many > lits + dists - at) return false;
    while (many--) size[at++] = (uint8_t)value;
  }
  return size[256] && an_expand_make(&z->lit, size, lits) && an_expand_make(&z->dist, size + lits, dists);
}

static bool an_expand_coded(an_expand *z) {
  for (;;) {
    int v = an_expand_symbol(z, &z->lit);
    if (v < 0 || v > 285) return an_expand_bad(z, AN_EXPAND_BROKEN);
    if (v == 256) return true;
    if (v < 256) {
      if (z->made == z->room && !an_expand_room(z, 1)) return false;
      z->out[z->made++] = (unsigned char)v;
      continue;
    }
    v -= 257;
    int extra = v < 8 || v == 28 ? 0 : v / 4 - 1, more = an_expand_bits(z, extra);
    int64_t len = v == 28 ? 258 : v < 8 ? v + 3 : ((4 + v % 4) << extra) + 3 + more;
    int d = an_expand_symbol(z, &z->dist);
    if (more < 0 || d < 0 || d > 29) return an_expand_bad(z, AN_EXPAND_BROKEN);
    extra = d < 4 ? 0 : d / 2 - 1, more = an_expand_bits(z, extra);
    int64_t back = d < 4 ? d + 1 : ((2 + d % 2) << extra) + 1 + more;
    if (more < 0 || back > z->made - z->first) return an_expand_bad(z, AN_EXPAND_BROKEN);
    if (!an_expand_room(z, len)) return false;
    unsigned char *to = z->out + z->made;
    for (int64_t i = 0; i < len; i++) to[i] = to[i - back]; // the two can overlap
    z->made += len;
  }
}

// Every turn uses at least three bits, so this always ends. After it, `at` is behind the last byte that was used.
static bool an_expand_run(an_expand *z) {
  z->bits = 0, z->count = 0, z->first = z->made, z->result = AN_EXPAND_GOOD;
  for (int last = 0; !last;) {
    last = an_expand_bits(z, 1);
    int kind = an_expand_bits(z, 2);
    if (last < 0 || kind < 0 || kind == 3) return an_expand_bad(z, AN_EXPAND_BROKEN);
    if (!kind) {
      z->at -= z->count / 8, z->bits = 0, z->count = 0;
      int64_t n = z->len - z->at < 4 ? -1 : an_little16(z->in + z->at);
      if (n < 0 || (an_little16(z->in + z->at + 2) ^ 0xFFFF) != n || n > z->len - z->at - 4) return an_expand_bad(z, AN_EXPAND_BROKEN);
      if (!an_expand_room(z, n)) return false;
      if (n) memcpy(z->out + z->made, z->in + z->at + 4, (size_t)n);
      z->at += n + 4, z->made += n;
      continue;
    }
    if (kind == 1) {
      uint8_t size[320];
      for (int i = 0; i < 288; i++) size[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
      memset(size + 288, 5, 30);
      an_expand_make(&z->lit, size, 288), an_expand_make(&z->dist, size + 288, 30);
    } else if (!an_expand_tables(z)) return an_expand_bad(z, AN_EXPAND_BROKEN);
    if (!an_expand_coded(z)) return false;
  }
  z->at -= z->count / 8;
  return true;
}

// ---------- compress and expand ----------

// "50 mb" as a number of bytes. Another text is a mistake in the program.
static int64_t an_size_of_text(const an_str *s, int line) {
  int64_t n = 0, i = 0;
  while (i < s->len && i < 6 && s->data[i] >= '0' && s->data[i] <= '9') n = n * 10 + s->data[i++] - '0';
  while (i && i < s->len && s->data[i] == ' ') i++;
  int shift = s->len - i != 2 || (s->data[i + 1] | 32) != 'b' ? 0 : (s->data[i] | 32) == 'k' ? 10 : (s->data[i] | 32) == 'm' ? 20 : (s->data[i] | 32) == 'g' ? 30 : 0;
  if (!n || !shift) an_stop(line, "Write the size like: max: \"50 mb\". It can end with kb, mb or gb");
  return n << shift;
}

static int64_t an_compress_room(int64_t len) { return len + (len >> 10) + 64; }

static an_str *an_compress(const an_str *data, int line) {
  if (data->len > AN_EXPAND_MOST) an_stop(line, "These bytes are too many to compress. The limit is 1 GB");
  int64_t room = an_compress_room(data->len);
  unsigned char *out = malloc((size_t)room);
  an_gzip *z = malloc(sizeof *z);
  if (!out || !z) an_no_memory();
  an_str *made = an_new_text(an_gzip_run(z, data->data, data->len, out, room));
  memcpy(made->data, out, (size_t)made->len);
  free(z);
  free(out);
  return made;
}

// Where the bytes start after the head of gzip, or -1.
static int64_t an_expand_head(const unsigned char *p, int64_t len) {
  if (len < 18 || p[0] != 0x1F || p[1] != 0x8B || p[2] != 8 || p[3] & 0xE0) return -1;
  int64_t at = 10;
  if (p[3] & 4) at += 2 + an_little16(p + 10);
  for (int text = 8; text <= 16; text *= 2) { // the name of the file, and a remark
    if (!(p[3] & text)) continue;
    while (at < len && p[at]) at++;
    at++;
  }
  if (p[3] & 2) at += 2;
  return at < len ? at : -1;
}

static an_str *an_expand_bytes(const an_str *data, const an_str *max, int line) {
  const unsigned char *p = (const unsigned char *)data->data;
  an_expand *z = an_get(sizeof *z);
  z->in = p, z->len = data->len, z->most = an_size_of_text(max, line);
  if (z->most > AN_EXPAND_MOST) z->most = AN_EXPAND_MOST;
  bool gzip = data->len > 1 && p[0] == 0x1F && p[1] == 0x8B, ok = false;
  do { // a file can have more parts, one after the other
    int64_t skip = an_expand_head(p + z->at, z->len - z->at);
    if (skip < 0) { ok = an_expand_bad(z, AN_EXPAND_BROKEN); break; }
    z->at += skip;
    ok = an_expand_run(z);
    if (!ok) break;
    int64_t n = z->made - z->first;
    ok = z->len - z->at >= 8 && an_little32(p + z->at) == an_crc32(z->out + z->first, n) && an_little32(p + z->at + 4) == (uint32_t)n;
    if (!ok) an_expand_bad(z, AN_EXPAND_BROKEN);
    z->at += 8;
  } while (ok && z->at < z->len);
  an_str *made = NULL;
  if (ok) {
    made = an_new_text(z->made);
    if (z->made) memcpy(made->data, z->out, (size_t)z->made);
  } else if (z->result == AN_EXPAND_MEMORY) an_no_memory();
  else if (z->result == AN_EXPAND_TOO_BIG) {
    char message[200];
    snprintf(message, sizeof message, "These bytes become bigger than %.*s. When you trust them, write a bigger size, like: data.expand(max: \"500 mb\")", (int)max->len, max->data);
    an_fail_as("badInput", an_from_c(message), line);
  } else an_fail_as("badInput", an_from_c(gzip ? "These compressed bytes are broken or not complete" : "These bytes are not compressed with gzip, so they cannot be expanded"), line);
  free(z->out);
  free(z);
  return made;
}

#pragma GCC diagnostic pop
#endif
