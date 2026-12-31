// Makes answers smaller with gzip (RFC 1951 and 1952). This part only knows bytes: http.h and pages.h choose what
// to compress. It uses no memory of a task, so it can run on another thread.
#ifndef AN_GZIP_H
#define AN_GZIP_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// gcc 13 for ARM made a program from this whose answers no browser could read, with -O1 and -O2: all codes were 0.
// Without optimizing it is right, only slower. Other compilers are fine.
// The test tests/http/gzip_test.c looks at both ways.
#if defined(__aarch64__) && defined(__GNUC__) && !defined(__clang__) && __GNUC__ < 14 && defined(__OPTIMIZE__) && !defined(AN_GZIP_AS_IT_IS)
#pragma GCC push_options
#pragma GCC optimize("O0")
#define AN_GZIP_CAREFUL
#endif

enum { AN_GZIP_WINDOW = 32768, AN_GZIP_TOKENS = 32768, AN_GZIP_CHAIN = 32, AN_GZIP_FAR = 32768 - 300 };
#define AN_GZIP_LEAST 1024
#define AN_GZIP_MOST (4 << 20)

typedef struct {
  const unsigned char *in;
  unsigned char *out;
  int64_t len, room, at;
  uint64_t bits;
  int bit_count, token_count;
  bool full; // `out` is too small
  uint32_t lit_freq[288], dist_freq[30];
  int32_t head[AN_GZIP_WINDOW], before[AN_GZIP_WINDOW]; // the last place of each hash, and the one before each place
  uint32_t tokens[AN_GZIP_TOKENS]; // a byte, or 1 << 31 | (length - 3) << 16 | (distance - 1)
  uint32_t crc[256];
} an_gzip;

typedef struct { uint8_t size[288]; uint16_t code[288]; } an_gzip_codes;

static void an_gzip_put(an_gzip *z, uint32_t value, int count) { // count <= 16
  z->bits |= (uint64_t)value << z->bit_count;
  for (z->bit_count += count; z->bit_count >= 8; z->bit_count -= 8, z->bits >>= 8) {
    if (z->at >= z->room) z->full = true;
    else z->out[z->at++] = (unsigned char)z->bits;
  }
}

static void an_gzip_align(an_gzip *z) { if (z->bit_count) an_gzip_put(z, 0, 8 - z->bit_count); }

// The codes that belong to these sizes. Deflate writes them with the first bit last.
#ifdef AN_GZIP_PLAIN_CODES // only for the test: is it enough to leave this one as it is?
__attribute__((noinline, optimize("O0")))
#endif
static void an_gzip_make_codes(an_gzip_codes *c, int count) {
  int many[17] = {0}, next[17] = {0};
  for (int i = 0; i < count; i++) many[c->size[i]]++;
  many[0] = 0;
  for (int i = 1; i < 17; i++) next[i] = (next[i - 1] + many[i - 1]) << 1;
  for (int i = 0; i < count; i++) {
    int code = c->size[i] ? next[c->size[i]]++ : 0, turned = 0;
    for (int k = 0; k < c->size[i]; k++) turned = turned << 1 | (code >> k & 1);
    c->code[i] = (uint16_t)turned;
  }
}

// Huffman: often used symbols get short codes, of at most `limit` bits.
static void an_gzip_choose(const uint32_t *freq, int count, int limit, an_gzip_codes *c) {
  uint32_t sorted[288], weight[576];
  int parent[576], depth[576], many[64] = {0}, n = 0;
  memset(c, 0, sizeof *c);
  for (int i = 0; i < count; i++) {
    if (!freq[i]) continue;
    uint32_t key = freq[i] << 9 | (uint32_t)i;
    int k = n++;
    for (; k && sorted[k - 1] > key; k--) sorted[k] = sorted[k - 1];
    sorted[k] = key;
  }
  if (n < 2) {
    if (n) c->size[sorted[0] & 511] = 1;
    an_gzip_make_codes(c, count);
    return;
  }
  for (int i = 0; i < n; i++) weight[i] = sorted[i] >> 9;
  int leaf = 0, node = n, end = 2 * n - 1;
  for (int made = n; made < end; made++) {
    weight[made] = 0;
    for (int k = 0; k < 2; k++) {
      int least = leaf < n && (node >= made || weight[leaf] <= weight[node]) ? leaf++ : node++;
      weight[made] += weight[least];
      parent[least] = made;
    }
  }
  depth[end - 1] = 0;
  for (int i = end - 2; i >= 0; i--) {
    depth[i] = depth[parent[i]] + 1;
    if (i < n) many[depth[i] < limit ? depth[i] : limit]++;
  }
  int64_t total = 0;
  for (int i = 1; i <= limit; i++) total += (int64_t)many[i] << (limit - i);
  for (; total > (int64_t)1 << limit; total--) { // too long codes were cut, so others must become longer
    many[limit]--;
    for (int i = limit - 1; i; i--)
      if (many[i]) { many[i]--; many[i + 1] += 2; break; }
  }
  for (int size = limit, i = 0; size; size--)
    for (int k = many[size]; k; k--) c->size[sorted[i++] & 511] = (uint8_t)size;
  an_gzip_make_codes(c, count);
}

static inline int an_gzip_length_code(int v, int *extra) { // v = length - 3
  if (v == 255) return *extra = 0, 285;
  *extra = v < 8 ? 0 : 29 - __builtin_clz((unsigned)v);
  return 257 + 4 * *extra + (v >> *extra);
}
static inline int an_gzip_distance_code(int v, int *extra) { // v = distance - 1
  *extra = v < 4 ? 0 : 30 - __builtin_clz((unsigned)v);
  return 2 * *extra + (v >> *extra);
}

static int64_t an_gzip_cost(const an_gzip *z, const an_gzip_codes *lit, const an_gzip_codes *dist) {
  int64_t bits = 0;
  for (int i = 0; i < 286; i++) bits += (int64_t)z->lit_freq[i] * (lit->size[i] + (i >= 265 && i < 285 ? (i - 261) / 4 : 0));
  for (int i = 0; i < 30; i++) bits += (int64_t)z->dist_freq[i] * (dist->size[i] + (i > 3 ? i / 2 - 1 : 0));
  return bits;
}

// Writes the collected tokens, which stand for the bytes from..to, in the shortest of the three forms.
static void an_gzip_block(an_gzip *z, int64_t from, int64_t to, bool last) {
  static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  an_gzip_codes lit, dist, small, fixed_lit = {0}, fixed_dist = {0};
  z->lit_freq[256] = 1;
  for (int i = 0; i < 288; i++) fixed_lit.size[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
  for (int i = 0; i < 30; i++) fixed_dist.size[i] = 5;
  int64_t fixed_cost = an_gzip_cost(z, &fixed_lit, &fixed_dist);
  int used = 0;
  for (int i = 0; i < 30; i++) used += z->dist_freq[i] > 0;
  for (int i = 0; used < 2; i++) if (!z->dist_freq[i]) z->dist_freq[i] = 1, used++; // some programs want two codes
  an_gzip_choose(z->lit_freq, 286, 15, &lit);
  an_gzip_choose(z->dist_freq, 30, 15, &dist);

  int lits = 286, dists = 30, count = 0;
  while (lits > 257 && !lit.size[lits - 1]) lits--;
  while (dists > 1 && !dist.size[dists - 1]) dists--;
  uint8_t sizes[316], runs[316], more[316];
  uint32_t freq[19] = {0};
  memcpy(sizes, lit.size, (size_t)lits);
  memcpy(sizes + lits, dist.size, (size_t)dists);
  for (int i = 0, n; i < lits + dists; i += n) { // 16: the last one again, 17 and 18: many zeros
    int left = lits + dists - i, same = 1, what = sizes[i];
    while (same < left && sizes[i + same] == what) same++;
    n = 1;
    more[count] = 0;
    if (!what && same >= 11) n = same < 138 ? same : 138, what = 18, more[count] = (uint8_t)(n - 11);
    else if (!what && same >= 3) n = same, what = 17, more[count] = (uint8_t)(n - 3);
    else if (what && i && sizes[i - 1] == what && same >= 3) n = same < 6 ? same : 6, what = 16, more[count] = (uint8_t)(n - 3);
    freq[runs[count++] = (uint8_t)what]++;
  }
  an_gzip_choose(freq, 19, 7, &small);
  int smalls = 19;
  while (smalls > 4 && !small.size[order[smalls - 1]]) smalls--;
  int64_t cost = 14 + 3 * smalls + an_gzip_cost(z, &lit, &dist);
  for (int i = 0; i < 19; i++) cost += (int64_t)freq[i] * (small.size[i] + (i == 16 ? 2 : i == 17 ? 3 : i == 18 ? 7 : 0));

  int64_t plain = 8 * (to - from) + 48 * ((to - from) / 65535 + 1);
  if (plain < cost && plain < fixed_cost) {
    do {
      int n = to - from > 65535 ? 65535 : (int)(to - from);
      an_gzip_put(z, last && from + n == to, 3);
      an_gzip_align(z);
      an_gzip_put(z, (uint32_t)n, 16);
      an_gzip_put(z, (uint32_t)n ^ 0xFFFF, 16);
      if (z->full || z->room - z->at < n) { z->full = true; return; }
      memcpy(z->out + z->at, z->in + from, (size_t)n);
      z->at += n;
      from += n;
    } while (from < to);
  } else {
    if (fixed_cost <= cost) {
      an_gzip_make_codes(&fixed_lit, 288);
      an_gzip_make_codes(&fixed_dist, 30);
      lit = fixed_lit, dist = fixed_dist;
      an_gzip_put(z, last | 1 << 1, 3);
    } else {
      an_gzip_put(z, last | 2 << 1, 3);
      an_gzip_put(z, (uint32_t)(lits - 257), 5);
      an_gzip_put(z, (uint32_t)(dists - 1), 5);
      an_gzip_put(z, (uint32_t)(smalls - 4), 4);
      for (int i = 0; i < smalls; i++) an_gzip_put(z, small.size[order[i]], 3);
      for (int i = 0; i < count; i++) {
        an_gzip_put(z, small.code[runs[i]], small.size[runs[i]]);
        if (runs[i] > 15) an_gzip_put(z, more[i], runs[i] == 16 ? 2 : runs[i] == 17 ? 3 : 7);
      }
    }
    for (int i = 0; i < z->token_count && !z->full; i++) {
      uint32_t t = z->tokens[i];
      if (t < 256) { an_gzip_put(z, lit.code[t], lit.size[t]); continue; }
      int extra, v = t >> 16 & 255, code = an_gzip_length_code(v, &extra);
      an_gzip_put(z, lit.code[code], lit.size[code]);
      an_gzip_put(z, (uint32_t)v & ((1u << extra) - 1), extra);
      v = t & 0x7FFF;
      code = an_gzip_distance_code(v, &extra);
      an_gzip_put(z, dist.code[code], dist.size[code]);
      an_gzip_put(z, (uint32_t)v & ((1u << extra) - 1), extra);
    }
    an_gzip_put(z, lit.code[256], lit.size[256]);
  }
  z->token_count = 0;
  memset(z->lit_freq, 0, sizeof z->lit_freq);
  memset(z->dist_freq, 0, sizeof z->dist_freq);
}

// Finds the longest earlier copy of the bytes at `at` (0: none), and remembers this place.
static int an_gzip_find(an_gzip *z, int64_t at, int *distance) {
  int64_t left = z->len - at;
  int most = left < 258 ? (int)left : 258, best = 2;
  if (most < 4) return 0;
  const unsigned char *s = z->in + at;
  uint32_t h = ((uint32_t)s[0] | (uint32_t)s[1] << 8 | (uint32_t)s[2] << 16) * 2654435761u >> 17;
  int32_t c = z->head[h];
  z->before[at & (AN_GZIP_WINDOW - 1)] = c;
  z->head[h] = (int32_t)at;
  if (!distance) return 0;
  for (int tries = AN_GZIP_CHAIN; c >= 0 && at - c <= AN_GZIP_FAR && tries; tries--) {
    const unsigned char *o = z->in + c;
    if (o[best] == s[best] && o[0] == s[0] && o[1] == s[1]) {
      int n = 0;
      while (n < most && s[n] == o[n]) n++;
      if (n > best) {
        best = n;
        *distance = (int)(at - c);
        if (n == most || n >= 128) break;
      }
    }
    c = z->before[c & (AN_GZIP_WINDOW - 1)];
  }
  return best < 3 || (best == 3 && *distance > 4096) ? 0 : best;
}

// Packs all of `in` behind the first `at` bytes of `out`. `last`: nothing comes after it.
static void an_gzip_pack(an_gzip *z, const void *in, int64_t len, void *out, int64_t room, int64_t at, bool last) {
  z->in = in, z->out = out, z->len = len, z->room = room;
  z->at = at, z->bits = 0, z->bit_count = z->token_count = 0, z->full = false;
  memset(z->head, 0xFF, sizeof z->head);
  memset(z->lit_freq, 0, sizeof z->lit_freq);
  memset(z->dist_freq, 0, sizeof z->dist_freq);
  int64_t from = 0, i = 0;
  int size = 0, distance = 0, next = 0, next_distance = 0, extra;
  bool found = false; // the search at `i` is done already
  while (i < len && !z->full) {
    if (!found) size = an_gzip_find(z, i, &distance);
    found = false;
    if (size && size < 32 && i + 1 < len) { // is it better to start one byte later?
      next = an_gzip_find(z, i + 1, &next_distance);
      found = true;
      if (next > size) size = 0;
    }
    if (!size) {
      z->tokens[z->token_count++] = z->in[i];
      z->lit_freq[z->in[i]]++;
      i++;
      if (found) size = next, distance = next_distance;
    } else {
      z->tokens[z->token_count++] = 1u << 31 | (uint32_t)(size - 3) << 16 | (uint32_t)(distance - 1);
      z->lit_freq[an_gzip_length_code(size - 3, &extra)]++;
      z->dist_freq[an_gzip_distance_code(distance - 1, &extra)]++;
      for (int k = found ? 2 : 1; k < size; k++) an_gzip_find(z, i + k, NULL);
      i += size;
      found = false;
    }
    if (z->token_count == AN_GZIP_TOKENS) an_gzip_block(z, from, i, last && i == len), from = i;
  }
  if (from < len || !len) an_gzip_block(z, from, len, last);
}

// One piece of something longer, for send_zip.h. Each piece ends at a whole byte.
__attribute__((unused)) static int64_t an_gzip_part(an_gzip *z, const void *in, int64_t len, void *out, int64_t room) {
  if (!len) return 0;
  an_gzip_pack(z, in, len, out, room, 0, false);
  an_gzip_put(z, 0, 3); // a block with nothing in it
  an_gzip_align(z);
  an_gzip_put(z, 0, 16), an_gzip_put(z, 0xFFFF, 16);
  return z->full ? 0 : z->at;
}

// The size of the result, or 0 when it does not fit in `room`. `len` is at most 1 GB.
static int64_t an_gzip_run(an_gzip *z, const void *in, int64_t len, void *out, int64_t room) {
  static const unsigned char start[10] = {0x1F, 0x8B, 8, 0, 0, 0, 0, 0, 0, 0xFF};
  if (room < 18) return 0;
  memcpy(out, start, 10);
  an_gzip_pack(z, in, len, out, room, 10, true);
  an_gzip_align(z);
  for (uint32_t k = 0; k < 256; k++) {
    uint32_t c = k;
    for (int b = 0; b < 8; b++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0);
    z->crc[k] = c;
  }
  uint32_t crc = ~0u;
  for (int64_t k = 0; k < len; k++) crc = crc >> 8 ^ z->crc[(crc ^ z->in[k]) & 255];
  crc = ~crc;
  an_gzip_put(z, crc & 0xFFFF, 16), an_gzip_put(z, crc >> 16, 16);
  an_gzip_put(z, (uint32_t)len & 0xFFFF, 16), an_gzip_put(z, (uint32_t)(len >> 16) & 0xFFFF, 16);
  return z->full ? 0 : z->at;
}
#ifdef AN_GZIP_CAREFUL
#pragma GCC pop_options
#endif

#endif
